/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT allwinner_sun6i_a31_i2c

#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "i2c-priv.h"

/* sun6i-a31 / sun8i-t153 TWI register offsets */
#define TWI_ADDR_REG             0x00U
#define TWI_EXT_ADDR_REG         0x04U
#define TWI_DATA_REG             0x08U
#define TWI_CNTR_REG             0x0CU
#define TWI_STAT_REG             0x10U
#define TWI_CCR_REG              0x14U
#define TWI_SRST_REG             0x18U

#define TWI_CNTR_ACK             BIT(2)
#define TWI_CNTR_IFLG            BIT(3)
#define TWI_CNTR_STOP            BIT(4)
#define TWI_CNTR_START           BIT(5)
#define TWI_CNTR_TWSIEN          BIT(6)

#define TWI_STAT_START_TX        0x08U
#define TWI_STAT_RSTART_TX       0x10U
#define TWI_STAT_ADDR_WR_ACK     0x18U
#define TWI_STAT_ADDR_WR_NACK    0x20U
#define TWI_STAT_DATA_WR_ACK     0x28U
#define TWI_STAT_DATA_WR_NACK    0x30U
#define TWI_STAT_ARB_LOST        0x38U
#define TWI_STAT_ADDR_RD_ACK     0x40U
#define TWI_STAT_ADDR_RD_NACK    0x48U
#define TWI_STAT_DATA_RD_ACK     0x50U
#define TWI_STAT_DATA_RD_NACK    0x58U

#define TWI_TIMEOUT_MS           100
#define TWI_RESET_TIMEOUT_US     10000U
#define TWI_STOP_TIMEOUT_US      1000U

struct i2c_sun6i_config {
	mem_addr_t base;
	uint32_t input_clk;
	uint32_t bitrate;
};

struct i2c_sun6i_data {
	struct k_mutex lock;
};

static int i2c_sun6i_set_baud(mem_addr_t base, uint32_t input_clk, uint32_t bitrate)
{
	uint32_t best_m = 0U;
	uint32_t best_n = 0U;
	uint32_t best_freq = 0U;

	for (uint32_t n = 0U; n <= 7U; n++) {
		for (uint32_t m = 0U; m <= 15U; m++) {
			uint32_t freq = input_clk / (10U * (m + 1U) * (1U << n));

			if (freq <= bitrate && freq > best_freq) {
				best_freq = freq;
				best_m = m;
				best_n = n;
			}
		}
	}

	if (best_freq == 0U) {
		best_m = 15U;
		best_n = 7U;
	}

	sys_write32((best_m << 3) | best_n, base + TWI_CCR_REG);
	return 0;
}

static int i2c_sun6i_wait_iflg(mem_addr_t base, uint32_t *status)
{
	int64_t deadline = k_uptime_get() + TWI_TIMEOUT_MS;

	while ((sys_read32(base + TWI_CNTR_REG) & TWI_CNTR_IFLG) == 0U) {
		if (k_uptime_get() > deadline) {
			return -ETIMEDOUT;
		}
	}

	*status = sys_read32(base + TWI_STAT_REG) & 0xFFU;
	if (*status == TWI_STAT_ARB_LOST) {
		return -EIO;
	}
	return 0;
}

static int i2c_sun6i_send_stop(mem_addr_t base)
{
	uint32_t timeout = TWI_STOP_TIMEOUT_US;

	/* Write 1 to IFLG on sun6i to clear the interrupt flag along with STOP. */
	sys_write32(TWI_CNTR_TWSIEN | TWI_CNTR_STOP | TWI_CNTR_IFLG, base + TWI_CNTR_REG);
	while ((sys_read32(base + TWI_CNTR_REG) & TWI_CNTR_STOP) != 0U) {
		if (timeout == 0U) {
			return -ETIMEDOUT;
		}
		k_busy_wait(1U);
		timeout--;
	}

	return 0;
}

static int i2c_sun6i_configure(const struct device *dev, uint32_t dev_config)
{
	const struct i2c_sun6i_config *cfg = dev->config;
	struct i2c_sun6i_data *data = dev->data;
	uint32_t bitrate;

	if ((dev_config & I2C_MODE_CONTROLLER) == 0U) {
		return -ENOTSUP;
	}

	if ((dev_config & I2C_ADDR_10_BITS) != 0U) {
		return -ENOTSUP;
	}

	switch (I2C_SPEED_GET(dev_config)) {
	case I2C_SPEED_STANDARD:
		bitrate = I2C_BITRATE_STANDARD;
		break;
	case I2C_SPEED_FAST:
		bitrate = I2C_BITRATE_FAST;
		break;
	default:
		return -ENOTSUP;
	}

	k_mutex_lock(&data->lock, K_FOREVER);
	i2c_sun6i_set_baud(cfg->base, cfg->input_clk, bitrate);
	k_mutex_unlock(&data->lock);
	return 0;
}

static int i2c_sun6i_transfer(const struct device *dev, struct i2c_msg *msgs, uint8_t num_msgs,
			      uint16_t addr)
{
	const struct i2c_sun6i_config *cfg = dev->config;
	struct i2c_sun6i_data *data = dev->data;
	uint32_t status;
	int ret = 0;

	if (num_msgs == 0U) {
		return 0;
	}

	if (msgs == NULL) {
		return -EINVAL;
	}

	for (uint8_t i = 0U; i < num_msgs; i++) {
		if (msgs[i].len > 0U && msgs[i].buf == NULL) {
			return -EINVAL;
		}
	}

	k_mutex_lock(&data->lock, K_FOREVER);

	for (uint8_t i = 0U; i < num_msgs; i++) {
		struct i2c_msg *msg = &msgs[i];
		bool is_read = (msg->flags & I2C_MSG_READ) != 0U;
		bool prev_stopped = (i > 0U) && ((msgs[i - 1U].flags & I2C_MSG_STOP) != 0U);
		bool send_start = (i == 0U) || ((msg->flags & I2C_MSG_RESTART) != 0U) ||
				  prev_stopped;
		bool send_stop = (msg->flags & I2C_MSG_STOP) != 0U;
		bool read_continues = is_read && !send_stop && (i + 1U < num_msgs) &&
				      ((msgs[i + 1U].flags & I2C_MSG_RESTART) == 0U) &&
				      ((msgs[i + 1U].flags & I2C_MSG_READ) != 0U) &&
				      (msgs[i + 1U].len > 0U);

		if ((msg->flags & I2C_MSG_ADDR_10_BITS) != 0U) {
			ret = -ENOTSUP;
			break;
		}

		if (send_start) {
			uint32_t cntr = TWI_CNTR_TWSIEN | TWI_CNTR_START;

			if (i > 0U && !prev_stopped) {
				cntr |= TWI_CNTR_IFLG;
			}
			sys_write32(cntr, cfg->base + TWI_CNTR_REG);
			ret = i2c_sun6i_wait_iflg(cfg->base, &status);
			if (ret != 0) {
				break;
			}
			if (status != TWI_STAT_START_TX && status != TWI_STAT_RSTART_TX) {
				ret = -EIO;
				break;
			}

			sys_write32(((uint32_t)addr << 1) | (is_read ? 1U : 0U),
				    cfg->base + TWI_DATA_REG);
			sys_write32(TWI_CNTR_TWSIEN | TWI_CNTR_IFLG, cfg->base + TWI_CNTR_REG);
			ret = i2c_sun6i_wait_iflg(cfg->base, &status);
			if (ret != 0) {
				break;
			}

			if (is_read) {
				if (status == TWI_STAT_ADDR_RD_NACK) {
					ret = -ENXIO;
					break;
				}
				if (status != TWI_STAT_ADDR_RD_ACK) {
					ret = -EIO;
					break;
				}
			} else {
				if (status == TWI_STAT_ADDR_WR_NACK) {
					ret = -ENXIO;
					break;
				}
				if (status != TWI_STAT_ADDR_WR_ACK) {
					ret = -EIO;
					break;
				}
			}
		}

		for (uint32_t j = 0U; j < msg->len; j++) {
			if (is_read) {
				bool last = ((j + 1U) == msg->len) && !read_continues;
				uint32_t expected = last ? TWI_STAT_DATA_RD_NACK :
							   TWI_STAT_DATA_RD_ACK;
				uint32_t cntr = TWI_CNTR_TWSIEN | TWI_CNTR_IFLG |
						(last ? 0U : TWI_CNTR_ACK);

				sys_write32(cntr, cfg->base + TWI_CNTR_REG);
				ret = i2c_sun6i_wait_iflg(cfg->base, &status);
				if (ret != 0) {
					break;
				}
				if (status != expected) {
					ret = -EIO;
					break;
				}
				msg->buf[j] = (uint8_t)sys_read32(cfg->base + TWI_DATA_REG);
			} else {
				sys_write32(msg->buf[j], cfg->base + TWI_DATA_REG);
				sys_write32(TWI_CNTR_TWSIEN | TWI_CNTR_IFLG,
					    cfg->base + TWI_CNTR_REG);
				ret = i2c_sun6i_wait_iflg(cfg->base, &status);
				if (ret != 0) {
					break;
				}
				if (status == TWI_STAT_DATA_WR_NACK) {
					ret = -EIO;
					break;
				}
				if (status != TWI_STAT_DATA_WR_ACK) {
					ret = -EIO;
					break;
				}
			}
		}

		if (ret != 0) {
			break;
		}

		if (send_stop) {
			ret = i2c_sun6i_send_stop(cfg->base);
			if (ret != 0) {
				goto unlock;
			}
		}
	}

	if (ret != 0) {
		(void)i2c_sun6i_send_stop(cfg->base);
	}

unlock:
	k_mutex_unlock(&data->lock);
	return ret;
}

static int i2c_sun6i_init(const struct device *dev)
{
	const struct i2c_sun6i_config *cfg = dev->config;
	struct i2c_sun6i_data *data = dev->data;
	uint32_t timeout = TWI_RESET_TIMEOUT_US;

	k_mutex_init(&data->lock);

	sys_write32(1U, cfg->base + TWI_SRST_REG);
	while (sys_read32(cfg->base + TWI_SRST_REG) != 0U) {
		if (timeout == 0U) {
			return -ETIMEDOUT;
		}
		k_busy_wait(1U);
		timeout--;
	}

	i2c_sun6i_set_baud(cfg->base, cfg->input_clk, cfg->bitrate);
	sys_write32(TWI_CNTR_TWSIEN, cfg->base + TWI_CNTR_REG);

	return 0;
}

static DEVICE_API(i2c, i2c_sun6i_api) = {
	.configure = i2c_sun6i_configure,
	.transfer = i2c_sun6i_transfer,
};

#define I2C_SUN6I_INIT(inst)                                                                       \
	static const struct i2c_sun6i_config i2c_sun6i_cfg_##inst = {                              \
		.base = DT_INST_REG_ADDR(inst),                                                    \
		.input_clk = DT_INST_PROP(inst, input_clock_frequency),                            \
		.bitrate = DT_INST_PROP_OR(inst, clock_frequency, I2C_BITRATE_STANDARD),           \
	};                                                                                         \
                                                                                                   \
	static struct i2c_sun6i_data i2c_sun6i_data_##inst;                                        \
                                                                                                   \
	I2C_DEVICE_DT_INST_DEFINE(inst, i2c_sun6i_init, NULL, &i2c_sun6i_data_##inst,              \
				  &i2c_sun6i_cfg_##inst, POST_KERNEL, CONFIG_I2C_INIT_PRIORITY,    \
				  &i2c_sun6i_api);

DT_INST_FOREACH_STATUS_OKAY(I2C_SUN6I_INIT)
