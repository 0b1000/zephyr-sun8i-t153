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
#define PB0_FUNC_MASK     GENMASK(3, 0)
#define PB1_FUNC_MASK     GENMASK(7, 4)
#define PB0_UART2_TX_FUNC 2U
#define PB1_UART2_RX_FUNC 2U
#define PB0_PULL_MASK     GENMASK(1, 0)
#define PB1_PULL_MASK     GENMASK(3, 2)
#define PB_PULL_UP        1U

void board_early_init_hook(void)
{
	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart2), okay) && DT_NODE_HAS_STATUS(PIO_NODE, okay)) {
		const mem_addr_t cfg_reg = DT_REG_ADDR(PIO_NODE) + PB_CFG0_OFFSET;
		const mem_addr_t pull_reg = DT_REG_ADDR(PIO_NODE) + PB_PULL0_OFFSET;
		uint32_t value;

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
}
