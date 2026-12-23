/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT allwinner_sun8i_t153_can

#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/irq.h>

#include "can_mcan.h"

struct can_sun8i_t153_config {
	mm_reg_t base;
	mem_addr_t mram;
	uint32_t clock_freq;
	void (*irq_config_func)(const struct device *dev);
};

static int can_sun8i_t153_read_reg(const struct device *dev, uint16_t reg, uint32_t *val)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	return can_mcan_sys_read_reg(cfg->base, reg, val);
}

static int can_sun8i_t153_write_reg(const struct device *dev, uint16_t reg, uint32_t val)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	return can_mcan_sys_write_reg(cfg->base, reg, val);
}

static int can_sun8i_t153_read_mram(const struct device *dev, uint16_t offset, void *dst,
				    size_t len)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	return can_mcan_sys_read_mram(cfg->mram, offset, dst, len);
}

static int can_sun8i_t153_write_mram(const struct device *dev, uint16_t offset, const void *src,
				     size_t len)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	return can_mcan_sys_write_mram(cfg->mram, offset, src, len);
}

static int can_sun8i_t153_clear_mram(const struct device *dev, uint16_t offset, size_t len)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	return can_mcan_sys_clear_mram(cfg->mram, offset, len);
}

static int can_sun8i_t153_get_core_clock(const struct device *dev, uint32_t *rate)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;

	*rate = cfg->clock_freq;
	return 0;
}

static int can_sun8i_t153_init(const struct device *dev)
{
	const struct can_mcan_config *mcan_cfg = dev->config;
	const struct can_sun8i_t153_config *cfg = mcan_cfg->custom;
	int ret;

	ret = can_mcan_configure_mram(dev, cfg->mram, cfg->mram);
	if (ret != 0) {
		return ret;
	}

	ret = can_mcan_init(dev);
	if (ret != 0) {
		return ret;
	}

	cfg->irq_config_func(dev);
	return 0;
}

static DEVICE_API(can, can_sun8i_t153_driver_api) = {
	.get_capabilities = can_mcan_get_capabilities,
	.start = can_mcan_start,
	.stop = can_mcan_stop,
	.set_mode = can_mcan_set_mode,
	.set_timing = can_mcan_set_timing,
	.send = can_mcan_send,
	.add_rx_filter = can_mcan_add_rx_filter,
	.remove_rx_filter = can_mcan_remove_rx_filter,
#ifdef CONFIG_CAN_MANUAL_RECOVERY_MODE
	.recover = can_mcan_recover,
#endif
	.get_state = can_mcan_get_state,
	.get_core_clock = can_sun8i_t153_get_core_clock,
	.get_max_filters = can_mcan_get_max_filters,
	.timing_min = CAN_MCAN_TIMING_MIN_INITIALIZER,
	.timing_max = CAN_MCAN_TIMING_MAX_INITIALIZER,
#ifdef CONFIG_CAN_FD_MODE
	.set_timing_data = can_mcan_set_timing_data,
	.timing_data_min = CAN_MCAN_TIMING_DATA_MIN_INITIALIZER,
	.timing_data_max = CAN_MCAN_TIMING_DATA_MAX_INITIALIZER,
#endif
};

static const struct can_mcan_ops can_sun8i_t153_ops = {
	.read_reg = can_sun8i_t153_read_reg,
	.write_reg = can_sun8i_t153_write_reg,
	.read_mram = can_sun8i_t153_read_mram,
	.write_mram = can_sun8i_t153_write_mram,
	.clear_mram = can_sun8i_t153_clear_mram,
};

#define CAN_SUN8I_T153_INIT(n)                                                                     \
	CAN_MCAN_DT_INST_BUILD_ASSERT_MRAM_CFG(n);                                                 \
                                                                                                   \
	static void can_sun8i_t153_irq_config_##n(const struct device *dev);                       \
                                                                                                   \
	CAN_MCAN_DT_INST_CALLBACKS_DEFINE(n, can_sun8i_t153_cbs_##n);                              \
                                                                                                   \
	static const struct can_sun8i_t153_config can_sun8i_t153_cfg_##n = {                       \
		.base = CAN_MCAN_DT_INST_MCAN_ADDR(n),                                             \
		.mram = CAN_MCAN_DT_INST_MRAM_ADDR(n),                                             \
		.clock_freq = DT_INST_PROP(n, clock_frequency),                                    \
		.irq_config_func = can_sun8i_t153_irq_config_##n,                                  \
	};                                                                                         \
                                                                                                   \
	static const struct can_mcan_config can_mcan_cfg_##n = CAN_MCAN_DT_CONFIG_INST_GET(        \
		n, &can_sun8i_t153_cfg_##n, &can_sun8i_t153_ops, &can_sun8i_t153_cbs_##n);         \
                                                                                                   \
	CAN_MCAN_DATA_DEFINE(can_mcan_data_##n, NULL);                                             \
                                                                                                   \
	CAN_DEVICE_DT_INST_DEFINE(n, can_sun8i_t153_init, NULL, &can_mcan_data_##n,                \
				  &can_mcan_cfg_##n, POST_KERNEL, CONFIG_CAN_INIT_PRIORITY,        \
				  &can_sun8i_t153_driver_api);                                     \
                                                                                                   \
	static void can_sun8i_t153_irq_config_##n(const struct device *dev)                        \
	{                                                                                          \
		IRQ_CONNECT(DT_INST_IRQ_BY_NAME(n, int0, irq),                                     \
			    DT_INST_IRQ_BY_NAME(n, int0, priority), can_mcan_line_0_isr,           \
			    DEVICE_DT_INST_GET(n), 0);                                             \
		irq_enable(DT_INST_IRQ_BY_NAME(n, int0, irq));                                     \
                                                                                                   \
		IRQ_CONNECT(DT_INST_IRQ_BY_NAME(n, int1, irq),                                     \
			    DT_INST_IRQ_BY_NAME(n, int1, priority), can_mcan_line_1_isr,           \
			    DEVICE_DT_INST_GET(n), 0);                                             \
		irq_enable(DT_INST_IRQ_BY_NAME(n, int1, irq));                                     \
	}

DT_INST_FOREACH_STATUS_OKAY(CAN_SUN8I_T153_INIT)
