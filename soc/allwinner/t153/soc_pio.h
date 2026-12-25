/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_SOC_ALLWINNER_T153_SOC_PIO_H_
#define ZEPHYR_SOC_ALLWINNER_T153_SOC_PIO_H_

#include <stdint.h>

#include <zephyr/arch/cpu.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

/* Allwinner T153 V3-layout PIO bank indices (offset = 0x80 + bank * 0x80). */
#define T153_PIO_BANK_A      0U
#define T153_PIO_BANK_B      1U
#define T153_PIO_BANK_C      2U
#define T153_PIO_BANK_D      3U
#define T153_PIO_BANK_E      4U
#define T153_PIO_BANK_F      5U
#define T153_PIO_BANK_G      6U
#define T153_PIO_BANK_J      9U
#define T153_PIO_BANK_K      10U

#define T153_PIO_PULL_NONE   0U
#define T153_PIO_PULL_UP     1U
#define T153_PIO_PULL_DOWN   2U

#define T153_PIO_BANK_BASE(pio_base, bank) \
	((pio_base) + 0x80U + ((uint32_t)(bank) * 0x80U))

static inline void t153_pio_set_mux(mem_addr_t pio_base, uint32_t bank,
				    uint32_t pin, uint32_t func)
{
	const mem_addr_t reg = T153_PIO_BANK_BASE(pio_base, bank) +
			       ((pin >> 3) * 0x4U);
	const uint32_t shift = (pin & 0x7U) << 2;
	uint32_t val = sys_read32(reg);

	val = (val & ~(0xFU << shift)) | ((func & 0xFU) << shift);
	sys_write32(val, reg);
}

static inline void t153_pio_set_pull(mem_addr_t pio_base, uint32_t bank,
				     uint32_t pin, uint32_t pull)
{
	const mem_addr_t reg = T153_PIO_BANK_BASE(pio_base, bank) +
			       0x30U + ((pin >> 4) * 0x4U);
	const uint32_t shift = (pin & 0xFU) << 1;
	uint32_t val = sys_read32(reg);

	val = (val & ~(0x3U << shift)) | ((pull & 0x3U) << shift);
	sys_write32(val, reg);
}

#endif /* ZEPHYR_SOC_ALLWINNER_T153_SOC_PIO_H_ */
