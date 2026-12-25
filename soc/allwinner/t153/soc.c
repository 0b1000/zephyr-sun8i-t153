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

struct t153_ccu_bus_gate {
	uint32_t offset;
	bool enabled;
};

static const struct t153_ccu_bus_gate t153_bus_gates[] = {
	{ MSGBOX_RV_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(msgbox_rv), okay) },
	{ UART2_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(uart2), okay) },
	{ UART3_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(uart3), okay) },
	{ UART7_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(uart7), okay) },
	{ TWI1_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(i2c1), okay) },
	{ TWI4_BUS_CTRL_OFFSET, DT_NODE_HAS_STATUS(DT_NODELABEL(i2c4), okay) },
};

void soc_early_init_hook(void)
{
	if (!DT_NODE_HAS_STATUS(CCU_NODE, okay)) {
		return;
	}

	const mem_addr_t ccu_base = DT_REG_ADDR(CCU_NODE);

	for (size_t i = 0U; i < ARRAY_SIZE(t153_bus_gates); i++) {
		if (t153_bus_gates[i].enabled) {
			sys_set_bits(ccu_base + t153_bus_gates[i].offset,
				     BUS_RESET_DEASSERT | BUS_CLK_GATE);
		}
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(spi2), okay)) {
		/* Source SPI2 module clock from osc24M (mux=0, div=1) and enable gate. */
		sys_write32(MOD_CLK_GATE, ccu_base + SPI2_CLK_OFFSET);
		sys_set_bits(ccu_base + SPI2_BUS_CTRL_OFFSET,
			     BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}

	if (DT_NODE_HAS_STATUS(DT_NODELABEL(can1), okay)) {
		/* Enable both associated can-mbus-gate bits (SDK ccu-sun8iw22.c:285-289). */
		sys_set_bits(ccu_base + CAN_MBUS_GATE_OFFSET, CAN_MBUS_GATE_BIT);
		sys_set_bits(ccu_base + CAN_MBUS_GATE_ASSOC_OFFSET, CAN_MBUS_GATE_ASSOC_BIT);
		sys_set_bits(ccu_base + CAN_SYS_RST_OFFSET, BUS_RESET_DEASSERT);
		/* Set CAN1 module clock to 40 MHz (PLL_PERI0_400M / 10) and enable gate. */
		sys_write32((sys_read32(ccu_base + CAN1_CLK_OFFSET) & ~CAN1_CLK_M_MASK) |
			    CAN1_CLK_40M_DIV | MOD_CLK_GATE, ccu_base + CAN1_CLK_OFFSET);
		sys_set_bits(ccu_base + CAN1_BUS_CTRL_OFFSET,
			     BUS_RESET_DEASSERT | BUS_CLK_GATE);
	}
}
