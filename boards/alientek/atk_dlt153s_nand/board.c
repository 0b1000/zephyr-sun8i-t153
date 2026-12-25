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
	if (!DT_NODE_HAS_STATUS(PIO_NODE, okay)) {
		return;
	}

	const mem_addr_t pio_base = DT_REG_ADDR(PIO_NODE);

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart2), okay)) {
		/* Select UART2 on PB0 (TX) and PB1 (RX), func 2, pull-up. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_B, 0U, 2U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_B, 1U, 2U);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_B, 0U, T153_PIO_PULL_UP);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_B, 1U, T153_PIO_PULL_UP);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c1), okay)) {
		/* Select TWI1 on PB4/PB5, func 2, pull-up. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_B, 4U, 2U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_B, 5U, 2U);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_B, 4U, T153_PIO_PULL_UP);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_B, 5U, T153_PIO_PULL_UP);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c4), okay)) {
		/* Select TWI4 on PD22/PD23, func 5, pull-up. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_D, 22U, 5U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_D, 23U, 5U);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_D, 22U, T153_PIO_PULL_UP);
		t153_pio_set_pull(pio_base, T153_PIO_BANK_D, 23U, T153_PIO_PULL_UP);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(spi2), okay)) {
		/* Select SPI2 on PE1 (CS0), PE2 (CLK), PE3 (MOSI), PE4 (MISO), func 6. */
		for (uint32_t pin = 1U; pin <= 4U; pin++) {
			t153_pio_set_mux(pio_base, T153_PIO_BANK_E, pin, 6U);
		}
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart7), okay)) {
		/* Select UART7 on PJ4/PJ5, func 7. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_J, 4U, 7U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_J, 5U, 7U);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(can1), okay)) {
		/* Select CAN1 on PJ14/PJ15, func 3. */
		t153_pio_set_mux(pio_base, T153_PIO_BANK_J, 14U, 3U);
		t153_pio_set_mux(pio_base, T153_PIO_BANK_J, 15U, 3U);
	}
}
