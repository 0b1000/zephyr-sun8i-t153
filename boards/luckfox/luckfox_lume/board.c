/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/devicetree.h>
#include <zephyr/platform/hooks.h>

#include <soc_pio.h>

#define PIO_NODE DT_NODELABEL(pio)

void board_early_init_hook(void)
{
	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart3), okay) && DT_NODE_HAS_STATUS(PIO_NODE, okay)) {
		const mem_addr_t pio_base = DT_REG_ADDR(PIO_NODE);

		/* Select UART3 on PD14 and PD15, func 6, preserving the other pins. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_D, 14U, 6U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_D, 15U, 6U);
	}
}
