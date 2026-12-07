// SPDX-License-Identifier: GPL-2.0-only
/*
 * DRM driver for the XGI Volari Z11
 *
 * Copyright (C) 2026 Magnus Leatti <magnusleatti@kernelriot.com>
 */

#include <linux/aperture.h>
#include <linux/console.h>
#include <linux/dev_printk.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pci.h>
#include <linux/pm.h>

#include <video/vga.h>

#include <drm/clients/drm_client_setup.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_dumb_buffers.h>
#include <drm/drm_fbdev_shmem.h>
#include <drm/drm_gem_shmem_helper.h>
#include <drm/drm_modeset_helper.h>
#include <drm/drm_module.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>

#include "xgi_drv.h"

#define XGI_PCI_VENDOR_ID	0x18ca
#define XGI_PCI_DEVICE_ID_Z11	0x0027

DEFINE_DRM_GEM_FOPS(xgi_fops);

static int xgi_dumb_create(struct drm_file *file, struct drm_device *dev,
			   struct drm_mode_create_dumb *args)
{
	int ret;

	ret = drm_mode_size_dumb(dev, args, XGI_PITCH_ALIGN, 0);
	if (ret)
		return ret;

	return drm_gem_shmem_create_with_handle(file, dev, args->size, &args->handle);
}

static const struct drm_driver xgi_driver = {
	.driver_features = DRIVER_ATOMIC | DRIVER_GEM | DRIVER_MODESET,
	.fops = &xgi_fops,
	.name = "xgi",
	.desc = "XGI Volari Z11",
	.major = 1,
	.minor = 0,
	.gem_prime_import = drm_gem_shmem_prime_import_no_map,
	.dumb_create = xgi_dumb_create,
	DRM_FBDEV_SHMEM_DRIVER_OPS,
};

/* XGI's video BIOS keeps the type of the digital output in CR38, readable while locked. */
static bool xgi_firmware_uses_lvds(void __iomem *ioregs)
{
	/* No color mode means no firmware picture, and CR38 isn't at these ports then. */
	if (!(ioread8(ioregs + VGA_MIS_R - XGI_VGA_PORT_FIRST) & VGA_MIS_COLOR))
		return false;

	iowrite8(XGI_CR38, ioregs + VGA_CRT_IC - XGI_VGA_PORT_FIRST);

	return (ioread8(ioregs + VGA_CRT_DC - XGI_VGA_PORT_FIRST) & XGI_CR38_FP_MASK) ==
	       XGI_CR38_FP_LVDS;
}

static int xgi_hw_init(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	int ret;

	/* The driver addresses the CRT controller at its color ports. */
	xgi_io_write8(xgi, VGA_MIS_W, xgi_io_read8(xgi, VGA_MIS_R) | VGA_MIS_COLOR);

	xgi_hw_unlock(xgi);
	if (xgi_sr_read(xgi, XGI_SR05) != XGI_SR05_UNLOCKED) {
		drm_err(dev, "Chip does not respond\n");
		return -ENODEV;
	}

	if (xgi_post_is_needed(xgi)) {
		drm_info(dev, "Initializing the chip\n");
		ret = xgi_post(xgi);
		if (ret)
			return ret;
	} else {
		/* The probe can't see CR38 while the chip is in a monochrome mode. */
		if (xgi_firmware_uses_lvds(xgi->ioregs)) {
			drm_err(dev, "LVDS panels are not supported\n");
			return -ENODEV;
		}
		xgi_post_take_over(xgi);
	}

	/* After a resume the chip may have less memory configured than before. */
	xgi->vram_size = min(xgi_post_get_vram_size(xgi), xgi->vram_size);

	return 0;
}

/* The VGA ports in the MMIO BAR are undocumented, so check that SR05 answers there. */
static bool xgi_chip_responds(void __iomem *ioregs)
{
	u8 sr05;

	iowrite8(XGI_SR05, ioregs + VGA_SEQ_I - XGI_VGA_PORT_FIRST);
	sr05 = ioread8(ioregs + VGA_SEQ_D - XGI_VGA_PORT_FIRST);

	return sr05 == XGI_SR05_LOCKED || sr05 == XGI_SR05_UNLOCKED;
}

static int xgi_pci_probe(struct pci_dev *pdev, const struct pci_device_id *ent)
{
	void __iomem *regs, *ioregs, *vram;
	resource_size_t vram_len;
	struct xgi_device *xgi;
	struct drm_device *dev;
	bool responds, lvds;
	int ret;

	ret = pcim_enable_device(pdev);
	if (ret)
		return ret;

	if (!(pci_resource_flags(pdev, 0) & IORESOURCE_MEM) ||
	    !(pci_resource_flags(pdev, 1) & IORESOURCE_MEM) ||
	    pci_resource_len(pdev, 1) <= XGI_MMIO_VGA_PORTS + XGI_VGA_PORT_LAST)
		return dev_err_probe(&pdev->dev, -ENODEV, "Unexpected layout of the BARs\n");

	/* Map before allocating the DRM device, so that devres unmaps after releasing it. */
	regs = pcim_iomap_region(pdev, 1, xgi_driver.name);
	if (IS_ERR(regs))
		return PTR_ERR(regs);
	ioregs = regs + XGI_MMIO_VGA_PORTS + XGI_VGA_PORT_FIRST;

	/* Check before removing the firmware's framebuffer. vgacon may still use these ports. */
	console_lock();
	responds = xgi_chip_responds(ioregs);
	lvds = responds && xgi_firmware_uses_lvds(ioregs);
	console_unlock();
	if (!responds)
		return dev_err_probe(&pdev->dev, -ENODEV, "Chip does not respond\n");
	if (lvds) {
		dev_info(&pdev->dev, "LVDS panels are not supported\n");
		return -ENODEV;
	}

	ret = aperture_remove_conflicting_pci_devices(pdev, xgi_driver.name);
	if (ret)
		return ret;

	ret = pcim_request_region(pdev, 0, xgi_driver.name);
	if (ret)
		return ret;

	vram_len = min(pci_resource_len(pdev, 0), XGI_VRAM_SIZE_MAX);
	vram = devm_ioremap_wc(&pdev->dev, pci_resource_start(pdev, 0), vram_len);
	if (!vram)
		return -ENOMEM;

	/* An MTRR for x86 without PAT. Without it the driver works, but slower. */
	devm_arch_phys_wc_add(&pdev->dev, pci_resource_start(pdev, 0), vram_len);

	xgi = devm_drm_dev_alloc(&pdev->dev, &xgi_driver, struct xgi_device, dev);
	if (IS_ERR(xgi))
		return PTR_ERR(xgi);
	dev = &xgi->dev;
	xgi->ioregs = ioregs;
	xgi->vram = vram;
	xgi->vram_size = vram_len;

	pci_set_drvdata(pdev, dev);

	ret = xgi_hw_init(xgi);
	if (ret)
		return ret;

	drm_info(dev, "%llu MiB of video memory\n", (unsigned long long)xgi->vram_size >> 20);

	ret = xgi_mode_config_init(xgi);
	if (ret)
		return ret;

	ret = drm_dev_register(dev, 0);
	if (ret)
		return ret;

	drm_client_setup(dev, NULL);

	return 0;
}

static void xgi_pci_remove(struct pci_dev *pdev)
{
	struct drm_device *dev = pci_get_drvdata(pdev);
	struct xgi_device *xgi = to_xgi_device(dev);

	/* The poll worker must not find the device unplugged. */
	drm_kms_helper_poll_fini(dev);
	drm_dev_unplug(dev);
	drm_atomic_helper_shutdown(dev);

	/* The shutdown ran after the unplug and didn't reach the chip, so switch it off here. */
	mutex_lock(&xgi->modeset_lock);
	xgi_hw_enable_display(xgi, false);
	mutex_unlock(&xgi->modeset_lock);
}

static void xgi_pci_shutdown(struct pci_dev *pdev)
{
	drm_atomic_helper_shutdown(pci_get_drvdata(pdev));
}

static int xgi_pm_suspend(struct device *dev)
{
	return drm_mode_config_helper_suspend(dev_get_drvdata(dev));
}

static int xgi_pm_resume(struct device *dev)
{
	struct drm_device *drm = dev_get_drvdata(dev);
	struct xgi_device *xgi = to_xgi_device(drm);
	int hw_ret, ret;

	/* The chip lost its state if it was without power. */
	mutex_lock(&xgi->modeset_lock);
	hw_ret = xgi_hw_init(xgi);
	mutex_unlock(&xgi->modeset_lock);

	/* Resume even if xgi_hw_init() failed, or the clients and the polling stay suspended. */
	ret = drm_mode_config_helper_resume(drm);

	return hw_ret ? hw_ret : ret;
}

static DEFINE_SIMPLE_DEV_PM_OPS(xgi_pm_ops, xgi_pm_suspend, xgi_pm_resume);

static const struct pci_device_id xgi_pci_table[] = {
	{ PCI_DEVICE(XGI_PCI_VENDOR_ID, XGI_PCI_DEVICE_ID_Z11) },
	{ }
};
MODULE_DEVICE_TABLE(pci, xgi_pci_table);

static struct pci_driver xgi_pci_driver = {
	.name = "xgi",
	.id_table = xgi_pci_table,
	.probe = xgi_pci_probe,
	.remove = xgi_pci_remove,
	.shutdown = xgi_pci_shutdown,
	.driver.pm = pm_sleep_ptr(&xgi_pm_ops),
};

drm_module_pci_driver(xgi_pci_driver);

MODULE_AUTHOR("Magnus Leatti <magnusleatti@kernelriot.com>");
MODULE_DESCRIPTION("DRM driver for the XGI Volari Z11");
MODULE_LICENSE("GPL");
