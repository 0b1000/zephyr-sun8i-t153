/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT allwinner_sun8i_t153_gpio

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_utils.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

/* Allwinner T153 V3-layout per-bank register offsets (bank stride 0x80) */
#define SUN8I_T153_GPIO_CFG_REG(pin)     ((uint32_t)((pin) >> 3) * 0x4U)
#define SUN8I_T153_GPIO_CFG_SHIFT(pin)   (((uint32_t)(pin) & 0x7U) << 2)
#define SUN8I_T153_GPIO_CFG_MASK(pin)    (0xFU << SUN8I_T153_GPIO_CFG_SHIFT(pin))

#define SUN8I_T153_GPIO_DATA_REG         0x10U

#define SUN8I_T153_GPIO_PULL_REG(pin)    (0x30U + ((uint32_t)((pin) >> 4) * 0x4U))
#define SUN8I_T153_GPIO_PULL_SHIFT(pin)  (((uint32_t)(pin) & 0xFU) << 1)
#define SUN8I_T153_GPIO_PULL_MASK(pin)   (0x3U << SUN8I_T153_GPIO_PULL_SHIFT(pin))

#define SUN8I_T153_GPIO_IRQ_CFG_REG(pin) (0x40U + ((uint32_t)((pin) >> 3) * 0x4U))
#define SUN8I_T153_GPIO_IRQ_CTL_REG      0x50U
#define SUN8I_T153_GPIO_IRQ_STA_REG      0x54U

#define SUN8I_T153_FUNC_INPUT            0x0U
#define SUN8I_T153_FUNC_OUTPUT           0x1U
#define SUN8I_T153_FUNC_EINT             0xEU
#define SUN8I_T153_FUNC_DISABLED         0xFU

#define SUN8I_T153_IRQ_RISING            0x0U
#define SUN8I_T153_IRQ_FALLING           0x1U
#define SUN8I_T153_IRQ_HIGH              0x2U
#define SUN8I_T153_IRQ_LOW               0x3U
#define SUN8I_T153_IRQ_BOTH              0x4U

struct gpio_sun8i_t153_config {
	struct gpio_driver_config common;
	mem_addr_t base;
	void (*irq_config_func)(const struct device *dev);
};

struct gpio_sun8i_t153_data {
	struct gpio_driver_data common;
	sys_slist_t callbacks;
	struct k_spinlock lock;
	uint32_t enabled_irqs;
};

static int gpio_sun8i_t153_pin_configure(const struct device *port, gpio_pin_t pin,
					 gpio_flags_t flags)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	uint32_t val;
	uint32_t pull = 0U;

	if ((flags & (GPIO_OUTPUT | GPIO_INPUT)) == (GPIO_OUTPUT | GPIO_INPUT)) {
		return -ENOTSUP;
	}

	if ((flags & GPIO_SINGLE_ENDED) != 0U) {
		return -ENOTSUP;
	}

	if ((flags & (GPIO_PULL_UP | GPIO_PULL_DOWN)) == (GPIO_PULL_UP | GPIO_PULL_DOWN)) {
		return -ENOTSUP;
	}

	if ((flags & GPIO_PULL_UP) != 0U) {
		pull = 1U;
	} else if ((flags & GPIO_PULL_DOWN) != 0U) {
		pull = 2U;
	}

	key = k_spin_lock(&data->lock);

	val = sys_read32(cfg->base + SUN8I_T153_GPIO_PULL_REG(pin));
	val = (val & ~SUN8I_T153_GPIO_PULL_MASK(pin)) | (pull << SUN8I_T153_GPIO_PULL_SHIFT(pin));
	sys_write32(val, cfg->base + SUN8I_T153_GPIO_PULL_REG(pin));

	if ((flags & GPIO_OUTPUT) != 0U) {
		if ((flags & (GPIO_OUTPUT_INIT_HIGH | GPIO_OUTPUT_INIT_LOW)) != 0U) {
			uint32_t dat = sys_read32(cfg->base + SUN8I_T153_GPIO_DATA_REG);

			WRITE_BIT(dat, pin, (flags & GPIO_OUTPUT_INIT_HIGH) != 0U);
			sys_write32(dat, cfg->base + SUN8I_T153_GPIO_DATA_REG);
		}

		val = sys_read32(cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
		val = (val & ~SUN8I_T153_GPIO_CFG_MASK(pin)) |
		      (SUN8I_T153_FUNC_OUTPUT << SUN8I_T153_GPIO_CFG_SHIFT(pin));
		sys_write32(val, cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
	} else if ((flags & GPIO_INPUT) != 0U) {
		val = sys_read32(cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
		val = (val & ~SUN8I_T153_GPIO_CFG_MASK(pin)) |
		      (SUN8I_T153_FUNC_INPUT << SUN8I_T153_GPIO_CFG_SHIFT(pin));
		sys_write32(val, cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
	} else if (flags == GPIO_DISCONNECTED) {
		/*
		 * GPIO_DISCONNECTED is 0; match strictly so pull-only calls
		 * do not inadvertently disconnect an active pin.
		 */
		val = sys_read32(cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
		val = (val & ~SUN8I_T153_GPIO_CFG_MASK(pin)) |
		      (SUN8I_T153_FUNC_DISABLED << SUN8I_T153_GPIO_CFG_SHIFT(pin));
		sys_write32(val, cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
	}

	k_spin_unlock(&data->lock, key);
	return 0;
}

static int gpio_sun8i_t153_port_get_raw(const struct device *port, gpio_port_value_t *value)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;

	*value = sys_read32(cfg->base + SUN8I_T153_GPIO_DATA_REG);
	return 0;
}

static int gpio_sun8i_t153_port_set_masked_raw(const struct device *port, gpio_port_pins_t mask,
					       gpio_port_value_t value)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	uint32_t dat;

	key = k_spin_lock(&data->lock);
	dat = sys_read32(cfg->base + SUN8I_T153_GPIO_DATA_REG);
	dat = (dat & ~mask) | (value & mask);
	sys_write32(dat, cfg->base + SUN8I_T153_GPIO_DATA_REG);
	k_spin_unlock(&data->lock, key);

	return 0;
}

static int gpio_sun8i_t153_port_set_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	return gpio_sun8i_t153_port_set_masked_raw(port, pins, pins);
}

static int gpio_sun8i_t153_port_clear_bits_raw(const struct device *port, gpio_port_pins_t pins)
{
	return gpio_sun8i_t153_port_set_masked_raw(port, pins, 0U);
}

static int gpio_sun8i_t153_port_toggle_bits(const struct device *port, gpio_port_pins_t pins)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	uint32_t dat;

	key = k_spin_lock(&data->lock);
	dat = sys_read32(cfg->base + SUN8I_T153_GPIO_DATA_REG);
	sys_write32(dat ^ pins, cfg->base + SUN8I_T153_GPIO_DATA_REG);
	k_spin_unlock(&data->lock, key);

	return 0;
}

static int gpio_sun8i_t153_pin_interrupt_configure(const struct device *port, gpio_pin_t pin,
						   enum gpio_int_mode mode, enum gpio_int_trig trig)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	uint32_t val;

	if (cfg->irq_config_func == NULL) {
		return -ENOTSUP;
	}

	key = k_spin_lock(&data->lock);

	if (mode == GPIO_INT_MODE_DISABLED) {
		val = sys_read32(cfg->base + SUN8I_T153_GPIO_IRQ_CTL_REG);
		sys_write32(val & ~BIT(pin), cfg->base + SUN8I_T153_GPIO_IRQ_CTL_REG);
		sys_write32(BIT(pin), cfg->base + SUN8I_T153_GPIO_IRQ_STA_REG);
		data->enabled_irqs &= ~BIT(pin);
		k_spin_unlock(&data->lock, key);
		return 0;
	}

	uint32_t irq_mode;

	if (mode == GPIO_INT_MODE_EDGE) {
		if (trig == GPIO_INT_TRIG_BOTH) {
			irq_mode = SUN8I_T153_IRQ_BOTH;
		} else if (trig == GPIO_INT_TRIG_HIGH) {
			irq_mode = SUN8I_T153_IRQ_RISING;
		} else if (trig == GPIO_INT_TRIG_LOW) {
			irq_mode = SUN8I_T153_IRQ_FALLING;
		} else {
			k_spin_unlock(&data->lock, key);
			return -ENOTSUP;
		}
	} else if (mode == GPIO_INT_MODE_LEVEL) {
		if (trig == GPIO_INT_TRIG_HIGH) {
			irq_mode = SUN8I_T153_IRQ_HIGH;
		} else if (trig == GPIO_INT_TRIG_LOW) {
			irq_mode = SUN8I_T153_IRQ_LOW;
		} else {
			k_spin_unlock(&data->lock, key);
			return -ENOTSUP;
		}
	} else {
		k_spin_unlock(&data->lock, key);
		return -ENOTSUP;
	}

	/* Select EINT mux function for the pin. */
	val = sys_read32(cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));
	val = (val & ~SUN8I_T153_GPIO_CFG_MASK(pin)) |
	      (SUN8I_T153_FUNC_EINT << SUN8I_T153_GPIO_CFG_SHIFT(pin));
	sys_write32(val, cfg->base + SUN8I_T153_GPIO_CFG_REG(pin));

	val = sys_read32(cfg->base + SUN8I_T153_GPIO_IRQ_CFG_REG(pin));
	val = (val & ~SUN8I_T153_GPIO_CFG_MASK(pin)) |
	      (irq_mode << SUN8I_T153_GPIO_CFG_SHIFT(pin));
	sys_write32(val, cfg->base + SUN8I_T153_GPIO_IRQ_CFG_REG(pin));

	sys_write32(BIT(pin), cfg->base + SUN8I_T153_GPIO_IRQ_STA_REG);
	val = sys_read32(cfg->base + SUN8I_T153_GPIO_IRQ_CTL_REG);
	sys_write32(val | BIT(pin), cfg->base + SUN8I_T153_GPIO_IRQ_CTL_REG);
	data->enabled_irqs |= BIT(pin);

	k_spin_unlock(&data->lock, key);
	return 0;
}

static int gpio_sun8i_t153_manage_callback(const struct device *port, struct gpio_callback *cb,
					   bool set)
{
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	int ret;

	key = k_spin_lock(&data->lock);
	ret = gpio_manage_callback(&data->callbacks, cb, set);
	k_spin_unlock(&data->lock, key);

	return ret;
}

static void gpio_sun8i_t153_isr(const struct device *port)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;
	struct gpio_sun8i_t153_data *data = port->data;
	k_spinlock_key_t key;
	uint32_t enabled;
	uint32_t status;

	/*
	 * Track Zephyr-owned EINT pins separately so we never clear pending
	 * bits belonging to the host OS on shared GPIO banks.
	 */
	key = k_spin_lock(&data->lock);
	enabled = data->enabled_irqs;
	k_spin_unlock(&data->lock, key);

	status = sys_read32(cfg->base + SUN8I_T153_GPIO_IRQ_STA_REG) & enabled;
	if (status != 0U) {
		sys_write32(status, cfg->base + SUN8I_T153_GPIO_IRQ_STA_REG);
		gpio_fire_callbacks(&data->callbacks, port, status);
	}
}

static int gpio_sun8i_t153_init(const struct device *port)
{
	const struct gpio_sun8i_t153_config *cfg = port->config;

	if (cfg->irq_config_func != NULL) {
		/*
		 * Do not clear bank-wide IRQ_CTL/IRQ_STA here because GPIO banks
		 * are shared with the host OS; configure only per-pin EINT bits.
		 */
		cfg->irq_config_func(port);
	}

	return 0;
}

static DEVICE_API(gpio, gpio_sun8i_t153_api) = {
	.pin_configure = gpio_sun8i_t153_pin_configure,
	.port_get_raw = gpio_sun8i_t153_port_get_raw,
	.port_set_masked_raw = gpio_sun8i_t153_port_set_masked_raw,
	.port_set_bits_raw = gpio_sun8i_t153_port_set_bits_raw,
	.port_clear_bits_raw = gpio_sun8i_t153_port_clear_bits_raw,
	.port_toggle_bits = gpio_sun8i_t153_port_toggle_bits,
	.pin_interrupt_configure = gpio_sun8i_t153_pin_interrupt_configure,
	.manage_callback = gpio_sun8i_t153_manage_callback,
};

#define GPIO_SUN8I_T153_IRQ_CFG(inst)                                                              \
	static void gpio_sun8i_t153_irq_config_##inst(const struct device *dev)                    \
	{                                                                                          \
		IRQ_CONNECT(DT_INST_IRQN(inst), DT_INST_IRQ(inst, priority), gpio_sun8i_t153_isr,  \
			    DEVICE_DT_INST_GET(inst), 0);                                          \
		irq_enable(DT_INST_IRQN(inst));                                                    \
	}

#define GPIO_SUN8I_T153_INIT(inst)                                                                 \
	IF_ENABLED(DT_INST_NODE_HAS_PROP(inst, interrupts), (GPIO_SUN8I_T153_IRQ_CFG(inst)))      \
                                                                                                   \
	static const struct gpio_sun8i_t153_config gpio_sun8i_t153_cfg_##inst = {                  \
		.common = GPIO_COMMON_CONFIG_FROM_DT_INST(inst),                                   \
		.base = DT_INST_REG_ADDR(inst),                                                    \
		.irq_config_func = COND_CODE_1(DT_INST_NODE_HAS_PROP(inst, interrupts),            \
					       (gpio_sun8i_t153_irq_config_##inst), (NULL)),       \
	};                                                                                         \
                                                                                                   \
	static struct gpio_sun8i_t153_data gpio_sun8i_t153_data_##inst;                            \
                                                                                                   \
	DEVICE_DT_INST_DEFINE(inst, gpio_sun8i_t153_init, NULL, &gpio_sun8i_t153_data_##inst,      \
			      &gpio_sun8i_t153_cfg_##inst, PRE_KERNEL_1,                           \
			      CONFIG_GPIO_INIT_PRIORITY, &gpio_sun8i_t153_api);

DT_INST_FOREACH_STATUS_OKAY(GPIO_SUN8I_T153_INIT)
