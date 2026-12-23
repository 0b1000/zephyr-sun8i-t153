/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdint.h>
#include <string.h>

#include <zephyr/cache.h>
#include <zephyr/device.h>
#include <zephyr/drivers/mbox.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <metal/io.h>
#include <metal/sys.h>
#include <openamp/open_amp.h>
#include <resource_table.h>

/* Reserved shared memory matching Linux sun8i-t153-atk-dlt153s-nand.dts */
#define SHM_START_ADDR 0x42100000UL
#define SHM_SIZE       0x00044000UL /* vdev0buffer + vring0 + vring1 */

#define MBOX_RX_CH 0U /* Linux -> E907 (local 0x01a06000 ch0) */
#define MBOX_TX_CH 2U /* E907 -> Linux (remote 0x03003000 ch2) */

#define RPMSG_SERVICE_NAME "rpmsg-echo"

static const struct device *const mbox_dev = DEVICE_DT_GET(DT_NODELABEL(msgbox_rv));

static metal_phys_addr_t shm_physmap = SHM_START_ADDR;
static metal_phys_addr_t rsc_physmap;
static struct metal_io_region shm_io;
static struct metal_io_region rsc_io;
static struct rpmsg_virtio_device rvdev;
static struct rpmsg_virtio_shm_pool shpool;
static struct rpmsg_endpoint echo_ept;
static K_SEM_DEFINE(notify_sem, 0, 1);
static volatile uint32_t rx_irq_cnt;

static inline void cache_invd_aligned(void *addr, size_t len)
{
	uintptr_t start = ROUND_DOWN((uintptr_t)addr, CONFIG_DCACHE_LINE_SIZE);
	uintptr_t end = ROUND_UP((uintptr_t)addr + len, CONFIG_DCACHE_LINE_SIZE);

	sys_cache_data_invd_range((void *)start, end - start);
}

static inline void cache_flush_aligned(void *addr, size_t len)
{
	uintptr_t start = ROUND_DOWN((uintptr_t)addr, CONFIG_DCACHE_LINE_SIZE);
	uintptr_t end = ROUND_UP((uintptr_t)addr + len, CONFIG_DCACHE_LINE_SIZE);

	sys_cache_data_flush_range((void *)start, end - start);
}

static void mbox_rx_cb(const struct device *dev, mbox_channel_id_t channel_id,
		       void *user_data, struct mbox_msg *data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(channel_id);
	ARG_UNUSED(user_data);
	ARG_UNUSED(data);

	rx_irq_cnt++;
	k_sem_give(&notify_sem);
}

static int mailbox_notify(void *priv, uint32_t id)
{
	struct mbox_msg msg = {
		.data = &id,
		.size = sizeof(id),
	};

	ARG_UNUSED(priv);

	/* Ensure descriptor and buffer writes reach DRAM before kicking Linux. */
	cache_flush_aligned((void *)SHM_START_ADDR, SHM_SIZE);
	return mbox_send(mbox_dev, MBOX_TX_CH, &msg);
}

static int echo_ept_cb(struct rpmsg_endpoint *ept, void *data, size_t len,
		       uint32_t src, void *priv)
{
	int ret;

	ARG_UNUSED(priv);

	printk("RPMSG RX src=%u len=%u: %.*s\n", src, (unsigned int)len,
	       (int)len, (const char *)data);
	ret = rpmsg_send(ept, data, len);
	if (ret < 0) {
		printk("RPMSG echo send failed: %d\n", ret);
	}
	return RPMSG_SUCCESS;
}

static void rpmsg_service_unbind(struct rpmsg_endpoint *ept)
{
	rpmsg_destroy_ept(ept);
}

static int init_metal(void **rsc_tab_out, int *rsc_len_out)
{
	struct metal_init_params params = METAL_INIT_DEFAULTS;
	void *rsc_tab = NULL;
	int rsc_len = 0;

	if (metal_init(&params) != 0) {
		return -EIO;
	}

	metal_io_init(&shm_io, (void *)SHM_START_ADDR, &shm_physmap, SHM_SIZE,
		      -1, 0, NULL);

	rsc_table_get(&rsc_tab, &rsc_len);
	rsc_physmap = (metal_phys_addr_t)(uintptr_t)rsc_tab;
	metal_io_init(&rsc_io, rsc_tab, &rsc_physmap, rsc_len, -1, 0, NULL);

	*rsc_tab_out = rsc_tab;
	*rsc_len_out = rsc_len;
	return 0;
}

int main(void)
{
	void *rsc_tab = NULL;
	int rsc_len = 0;
	struct fw_rsc_vdev *rsc_vdev;
	struct fw_rsc_vdev_vring *vring0_rsc;
	struct fw_rsc_vdev_vring *vring1_rsc;
	struct virtio_device *vdev;
	struct rpmsg_device *rdev;
	uint32_t seen_irqs = 0U;
	int ret;

	printk("T153 E907 RPMsg echo starting...\n");

	if (!device_is_ready(mbox_dev)) {
		printk("ERROR: msgbox_rv not ready\n");
		return -ENODEV;
	}

	ret = mbox_register_callback(mbox_dev, MBOX_RX_CH, mbox_rx_cb, NULL);
	if (ret != 0) {
		printk("ERROR: mbox_register_callback failed: %d\n", ret);
		return ret;
	}

	ret = mbox_set_enabled(mbox_dev, MBOX_RX_CH, true);
	if (ret != 0) {
		printk("ERROR: mbox_set_enabled failed: %d\n", ret);
		return ret;
	}

	ret = init_metal(&rsc_tab, &rsc_len);
	if (ret != 0) {
		printk("ERROR: metal_init failed: %d\n", ret);
		return ret;
	}

	rsc_vdev = rsc_table_to_vdev(rsc_tab);
	vring0_rsc = rsc_table_get_vring0(rsc_tab);
	vring1_rsc = rsc_table_get_vring1(rsc_tab);

	/* Linux updates .resource_table in DRAM after loading; invalidate before polling. */
	while (true) {
		cache_invd_aligned(rsc_tab, rsc_len);
		if ((rsc_vdev->status & VIRTIO_CONFIG_STATUS_DRIVER_OK) != 0U) {
			break;
		}
		k_msleep(20);
	}

	printk("Linux virtio ready: status=0x%x vring0=(0x%x,%u) vring1=(0x%x,%u)\n",
	       rsc_vdev->status, vring0_rsc->da, vring0_rsc->num,
	       vring1_rsc->da, vring1_rsc->num);

	cache_invd_aligned((void *)SHM_START_ADDR, SHM_SIZE);

	vdev = rproc_virtio_create_vdev(VIRTIO_DEV_DEVICE, VDEV_ID, rsc_vdev,
					&rsc_io, NULL, mailbox_notify, NULL);
	if (vdev == NULL) {
		printk("ERROR: rproc_virtio_create_vdev failed\n");
		return -ENOMEM;
	}

	ret = rproc_virtio_init_vring(vdev, 0, vring0_rsc->notifyid,
				      (void *)(uintptr_t)vring0_rsc->da, &shm_io,
				      vring0_rsc->num, vring0_rsc->align);
	if (ret != 0) {
		printk("ERROR: rproc_virtio_init_vring(0) failed: %d\n", ret);
		return ret;
	}

	ret = rproc_virtio_init_vring(vdev, 1, vring1_rsc->notifyid,
				      (void *)(uintptr_t)vring1_rsc->da, &shm_io,
				      vring1_rsc->num, vring1_rsc->align);
	if (ret != 0) {
		printk("ERROR: rproc_virtio_init_vring(1) failed: %d\n", ret);
		return ret;
	}

	ret = rpmsg_init_vdev(&rvdev, vdev, NULL, &shm_io, &shpool);
	if (ret != 0) {
		printk("ERROR: rpmsg_init_vdev failed: %d\n", ret);
		return ret;
	}

	rdev = rpmsg_virtio_get_rpmsg_device(&rvdev);
	if (rdev == NULL) {
		printk("ERROR: rpmsg_virtio_get_rpmsg_device failed\n");
		return -ENODEV;
	}
	ret = rpmsg_create_ept(&echo_ept, rdev, RPMSG_SERVICE_NAME,
			       RPMSG_ADDR_ANY, RPMSG_ADDR_ANY,
			       echo_ept_cb, rpmsg_service_unbind);
	if (ret != 0) {
		printk("ERROR: rpmsg_create_ept failed: %d\n", ret);
		return ret;
	}

	printk("RPMsg endpoint '%s' ready\n", RPMSG_SERVICE_NAME);

	while (true) {
		k_sem_take(&notify_sem, K_FOREVER);
		while (seen_irqs != rx_irq_cnt) {
			seen_irqs = rx_irq_cnt;
			cache_invd_aligned((void *)SHM_START_ADDR, SHM_SIZE);
			rproc_virtio_notified(vdev, VRING0_ID);
			rproc_virtio_notified(vdev, VRING1_ID);
		}
	}

	return 0;
}
