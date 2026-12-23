/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/arch/cpu.h>
#include <zephyr/arch/riscv/csr.h>
#include <zephyr/cache.h>
#include <zephyr/devicetree.h>
#include <zephyr/platform/hooks.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#define CCU_NODE                   DT_NODELABEL(ccu)
#define CAN_MBUS_GATE_OFFSET       0x5E0U
#define CAN_MBUS_GATE_BIT          BIT(17)
#define CAN_MBUS_GATE_ASSOC_OFFSET 0x5E4U
#define CAN_MBUS_GATE_ASSOC_BIT    BIT(19)
#define MSGBOX_RV_BUS_CTRL_OFFSET  0x76CU
#define UART2_BUS_CTRL_OFFSET      0xE08U
#define UART3_BUS_CTRL_OFFSET      0xE0CU
#define UART7_BUS_CTRL_OFFSET      0xE20U
#define TWI1_BUS_CTRL_OFFSET       0xE84U
#define TWI4_BUS_CTRL_OFFSET       0xE90U
#define SPI2_CLK_OFFSET            0xF10U
#define SPI2_BUS_CTRL_OFFSET       0xF14U
#define CAN1_CLK_OFFSET            0xF88U
#define CAN1_CLK_M_MASK            GENMASK(4, 0)
#define CAN1_CLK_40M_DIV           9U /* PLL_PERI0_400M / (9 + 1) = 40 MHz */
#define CAN1_BUS_CTRL_OFFSET       0xF8CU
#define CAN_SYS_RST_OFFSET         0xFBCU
#define MOD_CLK_GATE               BIT(31)
#define BUS_CLK_GATE               BIT(0)
#define BUS_RESET_DEASSERT         BIT(16)

#define THEAD_E907_MXSTATUS            0x7c0
#define THEAD_E907_MXSTATUS_THEADISAEE BIT(22)

void arch_cache_init(void)
{
	/* Enable XuanTie instructions for the cache helpers. */
	csr_set(THEAD_E907_MXSTATUS, THEAD_E907_MXSTATUS_THEADISAEE);

	/*
	 * The remoteproc boot path supplies cacheable private DRAM with caches
	 * disabled. Native LR/SC faults on that DRAM until D-cache is enabled.
	 */
	sys_cache_data_enable();
	sys_cache_instr_enable();
}

void soc_early_init_hook(void)
{
	if (!DT_NODE_HAS_STATUS(CCU_NODE, okay)) {
		return;
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(msgbox_rv), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + MSGBOX_RV_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart2), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + UART2_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart3), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + UART3_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(uart7), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + UART7_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c1), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + TWI1_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(i2c4), okay)) {
		const mem_addr_t reg = DT_REG_ADDR(CCU_NODE) + TWI4_BUS_CTRL_OFFSET;

		sys_set_bits(reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(spi2), okay)) {
		const mem_addr_t clk_reg = DT_REG_ADDR(CCU_NODE) + SPI2_CLK_OFFSET;
		const mem_addr_t bus_reg = DT_REG_ADDR(CCU_NODE) + SPI2_BUS_CTRL_OFFSET;

		/* Source SPI2 module clock from osc24M (mux=0, div=1) and enable gate. */
		sys_write32(MOD_CLK_GATE, clk_reg);
		sys_set_bits(bus_reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(can1), okay)) {
		const mem_addr_t mbus_reg = DT_REG_ADDR(CCU_NODE) + CAN_MBUS_GATE_OFFSET;
		const mem_addr_t mbus_assoc_reg = DT_REG_ADDR(CCU_NODE) +
						  CAN_MBUS_GATE_ASSOC_OFFSET;
		const mem_addr_t sys_reg = DT_REG_ADDR(CCU_NODE) + CAN_SYS_RST_OFFSET;
		const mem_addr_t clk_reg = DT_REG_ADDR(CCU_NODE) + CAN1_CLK_OFFSET;
		const mem_addr_t bus_reg = DT_REG_ADDR(CCU_NODE) + CAN1_BUS_CTRL_OFFSET;

		/* Enable both associated can-mbus-gate bits (SDK ccu-sun8iw22.c:285-289). */
		sys_set_bits(mbus_reg, CAN_MBUS_GATE_BIT);
		sys_set_bits(mbus_assoc_reg, CAN_MBUS_GATE_ASSOC_BIT);
		sys_set_bits(sys_reg, BUS_RESET_DEASSERT);
		/* Set CAN1 module clock to 40 MHz (PLL_PERI0_400M / 10) and enable gate. */
		sys_write32((sys_read32(clk_reg) & ~CAN1_CLK_M_MASK) | CAN1_CLK_40M_DIV |
			    MOD_CLK_GATE, clk_reg);
		sys_set_bits(bus_reg, BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}
}
