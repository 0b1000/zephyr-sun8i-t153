/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdint.h>

#include <zephyr/arch/cpu.h>
#include <zephyr/devicetree.h>
#include <zephyr/platform/hooks.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#define PIO_NODE          DT_NODELABEL(pio)
#define PB_CFG0_OFFSET    0x100U
#define PB_PULL0_OFFSET   0x130U
#define PD_CFG2_OFFSET    0x208U
#define PD_PULL1_OFFSET   0x234U
#define PE_CFG0_OFFSET    0x280U
#define PJ_CFG0_OFFSET    0x500U
#define PJ_CFG1_OFFSET    0x504U

#define PB0_FUNC_MASK     GENMASK(3, 0)
#define PB1_FUNC_MASK     GENMASK(7, 4)
#define PB0_UART2_TX_FUNC 2U
#define PB1_UART2_RX_FUNC 2U
#define PB0_PULL_MASK     GENMASK(1, 0)
#define PB1_PULL_MASK     GENMASK(3, 2)
#define PB_PULL_UP        1U

#define PB4_FUNC_MASK     GENMASK(19, 16)
#define PB5_FUNC_MASK     GENMASK(23, 20)
#define PB4_PULL_MASK     GENMASK(9, 8)
#define PB5_PULL_MASK     GENMASK(11, 10)
#define PB_TWI1_FUNC      2U

#define PD22_FUNC_MASK    GENMASK(27, 24)
#define PD23_FUNC_MASK    GENMASK(31, 28)
#define PD22_PULL_MASK    GENMASK(13, 12)
#define PD23_PULL_MASK    GENMASK(15, 14)
#define PD_PULL_UP        1U
#define PD_TWI4_FUNC      5U

#define PE1_4_FUNC_MASK   GENMASK(19, 4)
#define PE_SPI2_FUNC      6U

#define PJ4_FUNC_MASK     GENMASK(19, 16)
#define PJ5_FUNC_MASK     GENMASK(23, 20)
#define PJ_UART7_FUNC     7U

#define PJ14_FUNC_MASK    GENMASK(27, 24)
#define PJ15_FUNC_MASK    GENMASK(31, 28)
#define PJ_CAN1_FUNC      3U

void board_early_init_hook(void)
{
	if (!DT_NODE_HAS_STATUS(PIO_NODE, okay)) {
		return;
	}

	const mem_addr_t pio_base = DT_REG_ADDR(PIO_NODE);
	uint32_t value;

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart2), okay)) {
		const mem_addr_t cfg_reg = pio_base + PB_CFG0_OFFSET;
		const mem_addr_t pull_reg = pio_base + PB_PULL0_OFFSET;

		/* Select UART2 on PB0 (TX) and PB1 (RX), preserving the other pins. */
		value = sys_read32(cfg_reg);
		value = (value & ~(PB0_FUNC_MASK | PB1_FUNC_MASK)) |
			FIELD_PREP(PB0_FUNC_MASK, PB0_UART2_TX_FUNC) |
			FIELD_PREP(PB1_FUNC_MASK, PB1_UART2_RX_FUNC);
		sys_write32(value, cfg_reg);

		/* Enable pull-up on PB0 and PB1. */
		value = sys_read32(pull_reg);
		value = (value & ~(PB0_PULL_MASK | PB1_PULL_MASK)) |
			FIELD_PREP(PB0_PULL_MASK, PB_PULL_UP) |
			FIELD_PREP(PB1_PULL_MASK, PB_PULL_UP);
		sys_write32(value, pull_reg);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c1), okay)) {
		const mem_addr_t cfg_reg = pio_base + PB_CFG0_OFFSET;
		const mem_addr_t pull_reg = pio_base + PB_PULL0_OFFSET;

		value = sys_read32(cfg_reg);
		value = (value & ~(PB4_FUNC_MASK | PB5_FUNC_MASK)) |
			FIELD_PREP(PB4_FUNC_MASK, PB_TWI1_FUNC) |
			FIELD_PREP(PB5_FUNC_MASK, PB_TWI1_FUNC);
		sys_write32(value, cfg_reg);

		value = sys_read32(pull_reg);
		value = (value & ~(PB4_PULL_MASK | PB5_PULL_MASK)) |
			FIELD_PREP(PB4_PULL_MASK, PB_PULL_UP) |
			FIELD_PREP(PB5_PULL_MASK, PB_PULL_UP);
		sys_write32(value, pull_reg);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c4), okay)) {
		const mem_addr_t cfg_reg = pio_base + PD_CFG2_OFFSET;
		const mem_addr_t pull_reg = pio_base + PD_PULL1_OFFSET;

		value = sys_read32(cfg_reg);
		value = (value & ~(PD22_FUNC_MASK | PD23_FUNC_MASK)) |
			FIELD_PREP(PD22_FUNC_MASK, PD_TWI4_FUNC) |
			FIELD_PREP(PD23_FUNC_MASK, PD_TWI4_FUNC);
		sys_write32(value, cfg_reg);

		value = sys_read32(pull_reg);
		value = (value & ~(PD22_PULL_MASK | PD23_PULL_MASK)) |
			FIELD_PREP(PD22_PULL_MASK, PD_PULL_UP) |
			FIELD_PREP(PD23_PULL_MASK, PD_PULL_UP);
		sys_write32(value, pull_reg);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(spi2), okay)) {
		const mem_addr_t cfg_reg = pio_base + PE_CFG0_OFFSET;

		/* Select SPI2 on PE1 (CS0), PE2 (CLK), PE3 (MOSI), PE4 (MISO). */
		value = sys_read32(cfg_reg);
		value = (value & ~PE1_4_FUNC_MASK) |
			(PE_SPI2_FUNC << 4) | (PE_SPI2_FUNC << 8) |
			(PE_SPI2_FUNC << 12) | (PE_SPI2_FUNC << 16);
		sys_write32(value, cfg_reg);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart7), okay)) {
		const mem_addr_t cfg_reg = pio_base + PJ_CFG0_OFFSET;

		value = sys_read32(cfg_reg);
		value = (value & ~(PJ4_FUNC_MASK | PJ5_FUNC_MASK)) |
			FIELD_PREP(PJ4_FUNC_MASK, PJ_UART7_FUNC) |
			FIELD_PREP(PJ5_FUNC_MASK, PJ_UART7_FUNC);
		sys_write32(value, cfg_reg);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(can1), okay)) {
		const mem_addr_t cfg_reg = pio_base + PJ_CFG1_OFFSET;

		value = sys_read32(cfg_reg);
		value = (value & ~(PJ14_FUNC_MASK | PJ15_FUNC_MASK)) |
			FIELD_PREP(PJ14_FUNC_MASK, PJ_CAN1_FUNC) |
			FIELD_PREP(PJ15_FUNC_MASK, PJ_CAN1_FUNC);
		sys_write32(value, cfg_reg);
	}
}
