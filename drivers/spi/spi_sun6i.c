/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT allwinner_sun8i_t153_spi

#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(spi_sun6i, CONFIG_SPI_LOG_LEVEL);

#include "spi_context.h"

#define SUN6I_GBL_CTL_REG              0x04U
#define SUN6I_GBL_CTL_BUS_ENABLE       BIT(0)
#define SUN6I_GBL_CTL_MASTER           BIT(1)
#define SUN6I_GBL_CTL_TP               BIT(7)
#define SUN6I_GBL_CTL_RST              BIT(31)

#define SUN6I_TFR_CTL_REG              0x08U
#define SUN6I_TFR_CTL_CPHA             BIT(0)
#define SUN6I_TFR_CTL_CPOL             BIT(1)
#define SUN6I_TFR_CTL_SPOL             BIT(2)
#define SUN6I_TFR_CTL_CS_MASK          GENMASK(5, 4)
#define SUN6I_TFR_CTL_CS(cs)           FIELD_PREP(SUN6I_TFR_CTL_CS_MASK, (cs))
#define SUN6I_TFR_CTL_CS_MANUAL        BIT(6)
#define SUN6I_TFR_CTL_CS_LEVEL         BIT(7)
#define SUN6I_TFR_CTL_FBS              BIT(12)
#define SUN6I_TFR_CTL_SDM              BIT(13)
#define SUN6I_TFR_CTL_XCH              BIT(31)

#define SUN6I_INT_STA_REG              0x14U
#define SUN6I_INT_STA_TC               BIT(12)

#define SUN6I_FIFO_CTL_REG             0x18U
#define SUN6I_FIFO_CTL_RF_RST          BIT(15)
#define SUN6I_FIFO_CTL_TF_RST          BIT(31)

#define SUN6I_FIFO_STA_REG             0x1CU
#define SUN6I_FIFO_STA_RF_CNT_MASK     GENMASK(7, 0)
#define SUN6I_FIFO_STA_TF_CNT_MASK     GENMASK(23, 16)

#define SUN6I_CLK_CTL_REG              0x24U
#define SUN6I_CLK_CTL_CDR2(div)        ((div) & 0xFFU)
#define SUN6I_CLK_CTL_CDR1(div)        (((div) & 0xFU) << 8)
#define SUN6I_CLK_CTL_DRS              BIT(12)

#define SUN6I_BURST_CNT_REG            0x30U
#define SUN6I_XMIT_CNT_REG             0x34U
#define SUN6I_BURST_CTL_CNT_REG        0x38U

#define SUN6I_TXDATA_REG               0x200U
#define SUN6I_RXDATA_REG               0x300U

#define SUN6I_MAX_XFER_SIZE            0xFFFFFFU
#define SUN6I_RESET_TIMEOUT_US         10000U
#define SUN6I_XFER_TIMEOUT_US          100000U

struct spi_sun6i_config {
	mem_addr_t base;
	uint32_t clock_freq;
	uint32_t fifo_depth;
};

struct spi_sun6i_data {
	struct spi_context ctx;
};

static int spi_sun6i_configure(const struct device *dev, const struct spi_config *config)
{
	const struct spi_sun6i_config *cfg = dev->config;
	struct spi_sun6i_data *data = dev->data;
	uint32_t tfr;
	uint32_t clk_reg;
	uint32_t freq;
	uint32_t div;

	if (spi_context_configured(&data->ctx, config)) {
		return 0;
	}

	if (SPI_WORD_SIZE_GET(config->operation) != 8U) {
		return -ENOTSUP;
	}

	if (config->operation & SPI_OP_MODE_PERIPHERAL) {
		return -ENOTSUP;
	}

	if ((config->operation & (SPI_HALF_DUPLEX | SPI_LINES_DUAL | SPI_LINES_QUAD |
				  SPI_LINES_OCTAL | SPI_MODE_LOOP)) != 0U) {
		return -ENOTSUP;
	}

	if (!spi_cs_is_gpio(config) && (config->operation & SPI_CS_ACTIVE_HIGH) != 0U) {
		return -ENOTSUP;
	}

	if (config->peripheral > 3U) {
		return -EINVAL;
	}

	freq = config->frequency;
	if (freq == 0U || freq > cfg->clock_freq) {
		freq = cfg->clock_freq;
	}

	div = DIV_ROUND_UP(cfg->clock_freq, 2U * freq);
	if (div == 0U) {
		div = 1U;
	}
	if (div <= 256U) {
		clk_reg = SUN6I_CLK_CTL_DRS | SUN6I_CLK_CTL_CDR2(div - 1U);
	} else {
		uint32_t cdr1 = 0U;
		uint32_t tmp = DIV_ROUND_UP(cfg->clock_freq, freq);

		while ((1U << cdr1) < tmp && cdr1 < 15U) {
			cdr1++;
		}
		clk_reg = SUN6I_CLK_CTL_CDR1(cdr1);
	}

	tfr = SUN6I_TFR_CTL_CS_MANUAL | SUN6I_TFR_CTL_CS_LEVEL |
	      SUN6I_TFR_CTL_CS(config->peripheral) | SUN6I_TFR_CTL_SPOL | SUN6I_TFR_CTL_SDM;
	if ((config->operation & SPI_MODE_CPOL) != 0U) {
		tfr |= SUN6I_TFR_CTL_CPOL;
	}
	if ((config->operation & SPI_MODE_CPHA) != 0U) {
		tfr |= SUN6I_TFR_CTL_CPHA;
	}
	if ((config->operation & SPI_TRANSFER_LSB) != 0U) {
		tfr |= SUN6I_TFR_CTL_FBS;
	}

	sys_write32(clk_reg, cfg->base + SUN6I_CLK_CTL_REG);
	sys_write32(tfr, cfg->base + SUN6I_TFR_CTL_REG);
	data->ctx.config = config;

	return 0;
}

static void spi_sun6i_set_cs(const struct device *dev, bool active)
{
	const struct spi_sun6i_config *cfg = dev->config;
	struct spi_sun6i_data *data = dev->data;
	uint32_t tfr;

	if (data->ctx.config == NULL) {
		return;
	}

	if (spi_cs_is_gpio(data->ctx.config)) {
		spi_context_cs_control(&data->ctx, active);
		return;
	}

	tfr = sys_read32(cfg->base + SUN6I_TFR_CTL_REG);
	tfr |= SUN6I_TFR_CTL_CS_MANUAL;
	if (active) {
		tfr &= ~SUN6I_TFR_CTL_CS_LEVEL;
	} else {
		tfr |= SUN6I_TFR_CTL_CS_LEVEL;
	}
	sys_write32(tfr, cfg->base + SUN6I_TFR_CTL_REG);
}

static int spi_sun6i_reset_fifos(mem_addr_t base)
{
	uint32_t timeout = SUN6I_RESET_TIMEOUT_US;

	sys_write32(SUN6I_FIFO_CTL_TF_RST | SUN6I_FIFO_CTL_RF_RST,
		    base + SUN6I_FIFO_CTL_REG);
	while ((sys_read32(base + SUN6I_FIFO_CTL_REG) &
		(SUN6I_FIFO_CTL_TF_RST | SUN6I_FIFO_CTL_RF_RST)) != 0U) {
		if (timeout == 0U) {
			return -ETIMEDOUT;
		}
		k_busy_wait(1U);
		timeout--;
	}

	return 0;
}

static int spi_sun6i_xfer_chunk(const struct device *dev, size_t len)
{
	const struct spi_sun6i_config *cfg = dev->config;
	struct spi_sun6i_data *data = dev->data;
	size_t tx_rem = len;
	size_t rx_rem = len;
	uint32_t tfr;
	int64_t deadline;
	int ret;

	/* Reset TX/RX FIFOs and clear status. */
	ret = spi_sun6i_reset_fifos(cfg->base);
	if (ret != 0) {
		return ret;
	}
	sys_write32(UINT32_MAX, cfg->base + SUN6I_INT_STA_REG);

	sys_write32(len, cfg->base + SUN6I_BURST_CNT_REG);
	sys_write32(len, cfg->base + SUN6I_XMIT_CNT_REG);
	sys_write32(len, cfg->base + SUN6I_BURST_CTL_CNT_REG);

	/* Pre-fill TX FIFO. */
	while (tx_rem > 0U) {
		uint32_t tf_cnt = FIELD_GET(SUN6I_FIFO_STA_TF_CNT_MASK,
					    sys_read32(cfg->base + SUN6I_FIFO_STA_REG));
		if (tf_cnt >= cfg->fifo_depth) {
			break;
		}
		uint8_t b = 0U;

		if (spi_context_tx_buf_on(&data->ctx)) {
			b = *data->ctx.tx_buf;
		}
		sys_write8(b, cfg->base + SUN6I_TXDATA_REG);
		spi_context_update_tx(&data->ctx, 1, 1);
		tx_rem--;
	}

	tfr = sys_read32(cfg->base + SUN6I_TFR_CTL_REG);
	sys_write32(tfr | SUN6I_TFR_CTL_XCH, cfg->base + SUN6I_TFR_CTL_REG);

	uint32_t eff_freq = data->ctx.config->frequency;
	int64_t base_ms = SUN6I_XFER_TIMEOUT_US / 1000U;
	int64_t xfer_ms;

	if (eff_freq == 0U || eff_freq > cfg->clock_freq) {
		eff_freq = cfg->clock_freq;
	}
	xfer_ms = (int64_t)(((uint64_t)len * 8ULL * 1000ULL) / eff_freq);
	deadline = k_uptime_get() + base_ms + xfer_ms;
	while (tx_rem > 0U || rx_rem > 0U) {
		uint32_t fstat = sys_read32(cfg->base + SUN6I_FIFO_STA_REG);
		uint32_t rf_cnt = FIELD_GET(SUN6I_FIFO_STA_RF_CNT_MASK, fstat);
		uint32_t tf_cnt = FIELD_GET(SUN6I_FIFO_STA_TF_CNT_MASK, fstat);

		while (rx_rem > 0U && rf_cnt > 0U) {
			uint8_t b = sys_read8(cfg->base + SUN6I_RXDATA_REG);

			if (spi_context_rx_buf_on(&data->ctx)) {
				*data->ctx.rx_buf = b;
			}
			spi_context_update_rx(&data->ctx, 1, 1);
			rx_rem--;
			rf_cnt--;
		}

		while (tx_rem > 0U && tf_cnt < cfg->fifo_depth) {
			uint8_t b = 0U;

			if (spi_context_tx_buf_on(&data->ctx)) {
				b = *data->ctx.tx_buf;
			}
			sys_write8(b, cfg->base + SUN6I_TXDATA_REG);
			spi_context_update_tx(&data->ctx, 1, 1);
			tx_rem--;
			tf_cnt++;
		}

		if (k_uptime_get() > deadline) {
			(void)spi_sun6i_reset_fifos(cfg->base);
			return -ETIMEDOUT;
		}
	}

	while ((sys_read32(cfg->base + SUN6I_INT_STA_REG) & SUN6I_INT_STA_TC) == 0U) {
		if (k_uptime_get() > deadline) {
			(void)spi_sun6i_reset_fifos(cfg->base);
			return -ETIMEDOUT;
		}
	}
	sys_write32(SUN6I_INT_STA_TC, cfg->base + SUN6I_INT_STA_REG);

	return 0;
}

static int spi_sun6i_transceive(const struct device *dev, const struct spi_config *config,
				const struct spi_buf_set *tx_bufs,
				const struct spi_buf_set *rx_bufs)
{
	struct spi_sun6i_data *data = dev->data;
	int ret;

	spi_context_lock(&data->ctx, false, NULL, NULL, config);

	ret = spi_sun6i_configure(dev, config);
	if (ret != 0) {
		goto out;
	}

	spi_context_buffers_setup(&data->ctx, tx_bufs, rx_bufs, 1);
	spi_sun6i_set_cs(dev, true);

	while (spi_context_tx_on(&data->ctx) || spi_context_rx_on(&data->ctx)) {
		size_t chunk = spi_context_max_continuous_chunk(&data->ctx);

		if (chunk == 0U) {
			break;
		}
		chunk = MIN(chunk, SUN6I_MAX_XFER_SIZE);
		ret = spi_sun6i_xfer_chunk(dev, chunk);
		if (ret != 0) {
			break;
		}
	}

	if (ret != 0 || (config->operation & SPI_HOLD_ON_CS) == 0U) {
		spi_sun6i_set_cs(dev, false);
	}
out:
	spi_context_release(&data->ctx, ret);
	return ret;
}

static int spi_sun6i_release(const struct device *dev, const struct spi_config *config)
{
	struct spi_sun6i_data *data = dev->data;

	ARG_UNUSED(config);

	if (data->ctx.config != NULL && !spi_cs_is_gpio(data->ctx.config)) {
		spi_sun6i_set_cs(dev, false);
	}

	spi_context_unlock_unconditionally(&data->ctx);
	return 0;
}

static int spi_sun6i_init(const struct device *dev)
{
	const struct spi_sun6i_config *cfg = dev->config;
	struct spi_sun6i_data *data = dev->data;
	uint32_t timeout = SUN6I_RESET_TIMEOUT_US;
	int ret;

	if (cfg->clock_freq == 0U) {
		return -EINVAL;
	}

	sys_write32(SUN6I_GBL_CTL_RST | SUN6I_GBL_CTL_BUS_ENABLE | SUN6I_GBL_CTL_MASTER |
		    SUN6I_GBL_CTL_TP,
		    cfg->base + SUN6I_GBL_CTL_REG);
	while ((sys_read32(cfg->base + SUN6I_GBL_CTL_REG) & SUN6I_GBL_CTL_RST) != 0U) {
		if (timeout == 0U) {
			return -ETIMEDOUT;
		}
		k_busy_wait(1U);
		timeout--;
	}

	ret = spi_context_cs_configure_all(&data->ctx);
	if (ret < 0) {
		return ret;
	}

	spi_context_unlock_unconditionally(&data->ctx);
	return 0;
}

static DEVICE_API(spi, spi_sun6i_api) = {
	.transceive = spi_sun6i_transceive,
	.release = spi_sun6i_release,
};

#define SPI_SUN6I_INIT(inst)                                                                       \
	static const struct spi_sun6i_config spi_sun6i_cfg_##inst = {                              \
		.base = DT_INST_REG_ADDR(inst),                                                    \
		.clock_freq = DT_INST_PROP(inst, clock_frequency),                                 \
		.fifo_depth = DT_INST_PROP(inst, fifo_depth),                                      \
	};                                                                                         \
                                                                                                   \
	static struct spi_sun6i_data spi_sun6i_data_##inst = {                                     \
		SPI_CONTEXT_INIT_LOCK(spi_sun6i_data_##inst, ctx),                                 \
		SPI_CONTEXT_INIT_SYNC(spi_sun6i_data_##inst, ctx),                                 \
		SPI_CONTEXT_CS_GPIOS_INITIALIZE(DT_DRV_INST(inst), ctx)                            \
	};                                                                                         \
                                                                                                   \
	DEVICE_DT_INST_DEFINE(inst, spi_sun6i_init, NULL, &spi_sun6i_data_##inst,                  \
			      &spi_sun6i_cfg_##inst, POST_KERNEL, CONFIG_SPI_INIT_PRIORITY,        \
			      &spi_sun6i_api);

DT_INST_FOREACH_STATUS_OKAY(SPI_SUN6I_INIT)
