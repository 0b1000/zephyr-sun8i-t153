/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT allwinner_sun8i_t153_msgbox

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/mbox.h>
#include <zephyr/irq.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(mbox_sun8i_t153_msgbox, CONFIG_MBOX_LOG_LEVEL);

#define SUN8I_T153_MSGBOX_NUM_CHANS  4U
#define SUN8I_T153_MSGBOX_FIFO_DEPTH 8U
#define SUN8I_T153_MSGBOX_MTU        sizeof(uint32_t)

#define MSGBOX_RD_IRQ_EN_REG     0x0020U
#define MSGBOX_RD_IRQ_STAT_REG   0x0024U
#define MSGBOX_MSG_STAT_REG(n)   (0x0060U + 0x4U * (n))
#define MSGBOX_MSG_STAT_MASK     GENMASK(3, 0)
#define MSGBOX_MSG_DATA_REG(n)   (0x0070U + 0x4U * (n))
#define MSGBOX_RX_IRQ(n)         BIT(2U * (n))
#define MSGBOX_RX_IRQ_MASK       0x0055U

struct sun8i_t153_msgbox_config {
	mem_addr_t local_base;
	mem_addr_t remote_base;
	void (*irq_config_func)(const struct device *dev);
};

struct sun8i_t153_msgbox_data {
	mbox_callback_t cb[SUN8I_T153_MSGBOX_NUM_CHANS];
	void *user_data[SUN8I_T153_MSGBOX_NUM_CHANS];
	struct k_spinlock lock;
};

static inline uint32_t msgbox_rx_count(mem_addr_t base, uint32_t ch)
{
	return sys_read32(base + MSGBOX_MSG_STAT_REG(ch)) & MSGBOX_MSG_STAT_MASK;
}

static void sun8i_t153_msgbox_isr(const struct device *dev)
{
	const struct sun8i_t153_msgbox_config *cfg = dev->config;
	struct sun8i_t153_msgbox_data *data = dev->data;
	uint32_t status;

	status = sys_read32(cfg->local_base + MSGBOX_RD_IRQ_EN_REG) &
		 sys_read32(cfg->local_base + MSGBOX_RD_IRQ_STAT_REG);
	if ((status & MSGBOX_RX_IRQ_MASK) == 0U) {
		return;
	}

	for (uint32_t ch = 0U; ch < SUN8I_T153_MSGBOX_NUM_CHANS; ch++) {
		if ((status & MSGBOX_RX_IRQ(ch)) == 0U) {
			continue;
		}

		while (msgbox_rx_count(cfg->local_base, ch) > 0U) {
			uint32_t val = sys_read32(cfg->local_base + MSGBOX_MSG_DATA_REG(ch));
			k_spinlock_key_t key;
			mbox_callback_t cb;
			void *user_data;

			key = k_spin_lock(&data->lock);
			cb = data->cb[ch];
			user_data = data->user_data[ch];
			k_spin_unlock(&data->lock, key);

			if (cb != NULL) {
				struct mbox_msg msg = {
					.data = &val,
					.size = sizeof(val),
				};

				cb(dev, ch, user_data, &msg);
			}
		}

		/* Clear interrupt status after draining the channel FIFO. */
		sys_write32(MSGBOX_RX_IRQ(ch), cfg->local_base + MSGBOX_RD_IRQ_STAT_REG);
	}
}

static int sun8i_t153_msgbox_send(const struct device *dev, mbox_channel_id_t channel_id,
				  const struct mbox_msg *msg)
{
	const struct sun8i_t153_msgbox_config *cfg = dev->config;
	struct sun8i_t153_msgbox_data *data = dev->data;
	k_spinlock_key_t key;
	uint32_t val;

	if (channel_id >= SUN8I_T153_MSGBOX_NUM_CHANS) {
		return -EINVAL;
	}

	if (msg == NULL || msg->data == NULL) {
		return -EINVAL;
	}

	if (msg->size != SUN8I_T153_MSGBOX_MTU) {
		return -EMSGSIZE;
	}

	memcpy(&val, msg->data, sizeof(val));

	key = k_spin_lock(&data->lock);
	if (msgbox_rx_count(cfg->remote_base, channel_id) >= SUN8I_T153_MSGBOX_FIFO_DEPTH) {
		k_spin_unlock(&data->lock, key);
		return -EBUSY;
	}

	sys_write32(val, cfg->remote_base + MSGBOX_MSG_DATA_REG(channel_id));
	k_spin_unlock(&data->lock, key);

	return 0;
}

static int sun8i_t153_msgbox_register_callback(const struct device *dev,
					       mbox_channel_id_t channel_id,
					       mbox_callback_t cb, void *user_data)
{
	struct sun8i_t153_msgbox_data *data = dev->data;
	k_spinlock_key_t key;

	if (channel_id >= SUN8I_T153_MSGBOX_NUM_CHANS) {
		return -EINVAL;
	}

	key = k_spin_lock(&data->lock);
	data->cb[channel_id] = cb;
	data->user_data[channel_id] = user_data;
	k_spin_unlock(&data->lock, key);

	return 0;
}

static int sun8i_t153_msgbox_mtu_get(const struct device *dev)
{
	ARG_UNUSED(dev);

	return (int)SUN8I_T153_MSGBOX_MTU;
}

static uint32_t sun8i_t153_msgbox_max_channels_get(const struct device *dev)
{
	ARG_UNUSED(dev);

	return SUN8I_T153_MSGBOX_NUM_CHANS;
}

static int sun8i_t153_msgbox_set_enabled(const struct device *dev, mbox_channel_id_t channel_id,
					 bool enabled)
{
	const struct sun8i_t153_msgbox_config *cfg = dev->config;
	struct sun8i_t153_msgbox_data *data = dev->data;
	k_spinlock_key_t key;
	uint32_t reg;

	if (channel_id >= SUN8I_T153_MSGBOX_NUM_CHANS) {
		return -EINVAL;
	}

	key = k_spin_lock(&data->lock);

	if (enabled) {
		while (msgbox_rx_count(cfg->local_base, channel_id) > 0U) {
			(void)sys_read32(cfg->local_base + MSGBOX_MSG_DATA_REG(channel_id));
		}
		sys_write32(MSGBOX_RX_IRQ(channel_id), cfg->local_base + MSGBOX_RD_IRQ_STAT_REG);

		reg = sys_read32(cfg->local_base + MSGBOX_RD_IRQ_EN_REG);
		sys_write32(reg | MSGBOX_RX_IRQ(channel_id),
			    cfg->local_base + MSGBOX_RD_IRQ_EN_REG);
	} else {
		reg = sys_read32(cfg->local_base + MSGBOX_RD_IRQ_EN_REG);
		sys_write32(reg & ~MSGBOX_RX_IRQ(channel_id),
			    cfg->local_base + MSGBOX_RD_IRQ_EN_REG);

		while (msgbox_rx_count(cfg->local_base, channel_id) > 0U) {
			(void)sys_read32(cfg->local_base + MSGBOX_MSG_DATA_REG(channel_id));
		}
		sys_write32(MSGBOX_RX_IRQ(channel_id), cfg->local_base + MSGBOX_RD_IRQ_STAT_REG);
	}

	k_spin_unlock(&data->lock, key);

	return 0;
}

static int sun8i_t153_msgbox_init(const struct device *dev)
{
	const struct sun8i_t153_msgbox_config *cfg = dev->config;

	/* Mask and clear all local RX interrupts before enabling the IRQ line. */
	sys_write32(0U, cfg->local_base + MSGBOX_RD_IRQ_EN_REG);
	sys_write32(MSGBOX_RX_IRQ_MASK, cfg->local_base + MSGBOX_RD_IRQ_STAT_REG);

	cfg->irq_config_func(dev);

	return 0;
}

static DEVICE_API(mbox, sun8i_t153_msgbox_driver_api) = {
	.send = sun8i_t153_msgbox_send,
	.register_callback = sun8i_t153_msgbox_register_callback,
	.mtu_get = sun8i_t153_msgbox_mtu_get,
	.max_channels_get = sun8i_t153_msgbox_max_channels_get,
	.set_enabled = sun8i_t153_msgbox_set_enabled,
};

#define SUN8I_T153_MSGBOX_INIT(inst)                                                               \
	static void sun8i_t153_msgbox_irq_config_##inst(const struct device *dev)                  \
	{                                                                                          \
		IRQ_CONNECT(DT_INST_IRQN(inst), DT_INST_IRQ(inst, priority),                       \
			    sun8i_t153_msgbox_isr, DEVICE_DT_INST_GET(inst), 0);                   \
		irq_enable(DT_INST_IRQN(inst));                                                    \
	}                                                                                          \
                                                                                                   \
	static const struct sun8i_t153_msgbox_config sun8i_t153_msgbox_cfg_##inst = {              \
		.local_base = DT_INST_REG_ADDR_BY_IDX(inst, 0),                                    \
		.remote_base = DT_INST_REG_ADDR_BY_IDX(inst, 1),                                   \
		.irq_config_func = sun8i_t153_msgbox_irq_config_##inst,                            \
	};                                                                                         \
                                                                                                   \
	static struct sun8i_t153_msgbox_data sun8i_t153_msgbox_data_##inst;                        \
                                                                                                   \
	DEVICE_DT_INST_DEFINE(inst, sun8i_t153_msgbox_init, NULL,                                  \
			      &sun8i_t153_msgbox_data_##inst, &sun8i_t153_msgbox_cfg_##inst,       \
			      POST_KERNEL, CONFIG_MBOX_INIT_PRIORITY,                              \
			      &sun8i_t153_msgbox_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SUN8I_T153_MSGBOX_INIT)
