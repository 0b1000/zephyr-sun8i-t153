.. SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
.. SPDX-License-Identifier: Apache-2.0

.. zephyr:board:: atk_dlt153s_nand

Overview
********

The Alientek ATK-DLT153S-NAND is a development board based on the Allwinner
T153 (``sun8i-t153``) SoC featuring a quad-core Cortex-A7 cluster and a
XuanTie E907 RISC-V coprocessor.

The ``atk_dlt153s_nand/t153/e907`` target runs Zephyr on the E907 core.
Mainline Linux (``sun8i-t153``) loads the firmware through ``remoteproc0``
(``1a00000.remoteproc``) and communicates over ``sun6i-msgbox`` and OpenAMP
RPMsg.

Hardware
********

Supported Features
==================

- XuanTie E907 core with I-cache, D-cache, and hardware F/D FPU
- 3308 KiB reserved DRAM at ``0x421c5000`` (matching Linux ``e907_dram``)
- ECLIC interrupt controller at ``0x30800000`` (256 sources, ``intctlbits=5``,
  configured with ``CONFIG_CLIC_PARAMETER_MNLBITS=2``)
- RISC-V machine timer at ``0x3000bff8`` / ``0x30004000`` (24 MHz)
- NS16550 console on ``UART2`` (``PB0`` TX / ``PB1`` RX, 115200 8N1)
- Multi-user message box mailbox controller (``msgbox_rv``: RX ``0x01a06000``,
  TX ``0x03003000``, CLIC IRQ ``182``)
- OpenAMP resource table (``.resource_table``) for Linux ``remoteproc``

Memory Map (shared with Linux)
==============================

.. list-table:: Reserved DRAM regions (``no-map``)
   :header-rows: 1

   * - Region
     - Address
     - Size
   * - ``vdev0buffer``
     - ``0x42100000``
     - ``0x40000`` (256 KiB)
   * - ``vdev0vring0``
     - ``0x42140000``
     - ``0x2000`` (8 KiB)
   * - ``vdev0vring1``
     - ``0x42142000``
     - ``0x2000`` (8 KiB)
   * - ``e907_shared``
     - ``0x42144000``
     - ``0x81000`` (516 KiB)
   * - ``e907_dram``
     - ``0x421c5000``
     - ``0x33b000`` (3308 KiB)

Connections and Serial Consoles
===============================

- ``UART0`` (``PB9`` / ``PB10``): Linux debug console (115200 8N1)
- ``UART2`` (``PB0`` / ``PB1``): Zephyr E907 console (115200 8N1)

When multiple USB-to-serial adapters are attached, ``/dev/ttyACM*`` numbering
may swap; use ``/dev/serial/by-id/`` paths to distinguish them reliably.

Building and Loading
********************

Build ``hello_world`` from the Zephyr repository (passing ``open-amp`` and
``libmetal`` via ``-DZEPHYR_MODULES`` when using an out-of-tree modules
directory):

.. code-block:: sh

   cmake -B build -S samples/hello_world -GNinja \
     -DBOARD=atk_dlt153s_nand/t153/e907
   cmake --build build

Copy ``build/zephyr/zephyr.elf`` (or a stripped copy) to
``/lib/firmware/amp_rv0.bin`` on Linux and start the E907 core:

.. code-block:: sh

   echo stop > /sys/class/remoteproc/remoteproc0/state 2>/dev/null || true
   echo amp_rv0.bin > /sys/class/remoteproc/remoteproc0/firmware
   echo start > /sys/class/remoteproc/remoteproc0/state

Expected output on ``UART2``:

.. code-block:: text

   *** Booting Zephyr OS build ... ***
   Hello World! atk_dlt153s_nand/t153/e907

RPMsg Echo Sample
=================

See ``samples/boards/alientek/atk_dlt153s_nand/rpmsg_echo`` for bidirectional
Linux ↔ E907 OpenAMP RPMsg echo verification using ``/dev/rpmsg0``.
