.. SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
.. SPDX-License-Identifier: Apache-2.0

ATK-DLT153S-NAND E907 RPMsg Echo
################################

Demonstrates bidirectional OpenAMP RPMsg communication between mainline Linux
(``CONFIG_RPMSG_VIRTIO``, ``CONFIG_RPMSG_CHAR``, ``CONFIG_RPMSG_CTRL``) and
Zephyr running on the Allwinner T153 XuanTie E907 coprocessor over
``allwinner,sun8i-t153-msgbox``.

Building
********

.. code-block:: sh

   cmake -B build -S samples/boards/alientek/atk_dlt153s_nand/rpmsg_echo -GNinja \
     -DBOARD=atk_dlt153s_nand/t153/e907
   cmake --build build

Testing on Linux
****************

Load ``build/zephyr/zephyr.elf`` as ``/lib/firmware/amp_rv0.bin`` and start
``remoteproc0``:

.. code-block:: sh

   echo amp_rv0.bin > /sys/class/remoteproc/remoteproc0/firmware
   echo start > /sys/class/remoteproc/remoteproc0/state

Bind the announced ``rpmsg-echo`` channel to ``rpmsg_chrdev`` and echo a
message:

.. code-block:: sh

   echo rpmsg_chrdev > /sys/bus/rpmsg/devices/virtio0.rpmsg-echo.-1.1024/driver_override
   echo virtio0.rpmsg-echo.-1.1024 > /sys/bus/rpmsg/drivers/rpmsg_chrdev/bind
   exec 3<>/dev/rpmsg0
   printf '%s' 'hello-e907' >&3
   dd bs=128 count=1 <&3 2>/dev/null
   exec 3>&-
