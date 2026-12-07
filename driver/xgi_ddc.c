// SPDX-License-Identifier: GPL-2.0-only

#include <linux/device/devres.h>
#include <linux/err.h>
#include <linux/gfp_types.h>
#include <linux/i2c.h>
#include <linux/i2c-algo-bit.h>
#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/sprintf.h>

#include <drm/drm_managed.h>
#include <drm/drm_print.h>

#include "xgi_drv.h"

#define XGI_SR11_DDC_MASK	(XGI_SR11_DDC_CLOCK | XGI_SR11_DDC_DATA)

#define XGI_DDC_HALF_CYCLE_US	20	/* a clock of 25 kHz */
#define XGI_DDC_TIMEOUT_US	2200	/* for a monitor that holds the clock low */

struct xgi_ddc {
	struct xgi_device *xgi;

	u8 lines;	/* last written to SR11, which reads back the levels on the wires */

	struct i2c_algo_bit_data bit;
	struct i2c_adapter adapter;
};

static void xgi_ddc_set_line(struct xgi_ddc *ddc, u8 line, int state)
{
	if (state)
		ddc->lines |= line;
	else
		ddc->lines &= ~line;

	xgi_sr_update(ddc->xgi, XGI_SR11, XGI_SR11_DDC_MASK, ddc->lines);
}

static void xgi_ddc_algo_bit_data_setsda(void *data, int state)
{
	xgi_ddc_set_line(data, XGI_SR11_DDC_DATA, state);
}

static void xgi_ddc_algo_bit_data_setscl(void *data, int state)
{
	xgi_ddc_set_line(data, XGI_SR11_DDC_CLOCK, state);
}

static int xgi_ddc_algo_bit_data_getsda(void *data)
{
	struct xgi_ddc *ddc = data;

	return !!(xgi_sr_read(ddc->xgi, XGI_SR11) & XGI_SR11_DDC_DATA);
}

static int xgi_ddc_algo_bit_data_getscl(void *data)
{
	struct xgi_ddc *ddc = data;

	return !!(xgi_sr_read(ddc->xgi, XGI_SR11) & XGI_SR11_DDC_CLOCK);
}

static int xgi_ddc_algo_bit_data_pre_xfer(struct i2c_adapter *adapter)
{
	struct xgi_ddc *ddc = i2c_get_adapdata(adapter);

	/* A modeset uses the same index registers. */
	mutex_lock(&ddc->xgi->modeset_lock);

	return 0;
}

static void xgi_ddc_algo_bit_data_post_xfer(struct i2c_adapter *adapter)
{
	struct xgi_ddc *ddc = i2c_get_adapdata(adapter);

	mutex_unlock(&ddc->xgi->modeset_lock);
}

static void xgi_ddc_release(void *res)
{
	struct xgi_ddc *ddc = res;

	i2c_del_adapter(&ddc->adapter);
}

struct i2c_adapter *xgi_ddc_create(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	struct xgi_ddc *ddc;
	struct i2c_adapter *adapter;
	struct i2c_algo_bit_data *bit;
	int ret;

	ddc = drmm_kzalloc(dev, sizeof(*ddc), GFP_KERNEL);
	if (!ddc)
		return ERR_PTR(-ENOMEM);
	ddc->xgi = xgi;
	ddc->lines = XGI_SR11_DDC_MASK;	/* both lines released */

	bit = &ddc->bit;
	bit->data = ddc;
	bit->setsda = xgi_ddc_algo_bit_data_setsda;
	bit->setscl = xgi_ddc_algo_bit_data_setscl;
	bit->getsda = xgi_ddc_algo_bit_data_getsda;
	bit->getscl = xgi_ddc_algo_bit_data_getscl;
	bit->pre_xfer = xgi_ddc_algo_bit_data_pre_xfer;
	bit->post_xfer = xgi_ddc_algo_bit_data_post_xfer;
	bit->udelay = XGI_DDC_HALF_CYCLE_US;
	bit->timeout = usecs_to_jiffies(XGI_DDC_TIMEOUT_US);

	adapter = &ddc->adapter;
	adapter->owner = THIS_MODULE;
	adapter->algo_data = bit;
	adapter->dev.parent = dev->dev;
	snprintf(adapter->name, sizeof(adapter->name), "XGI DDC bus");
	i2c_set_adapdata(adapter, ddc);

	/* Firmware or an interrupted transfer may have left a line low. */
	xgi_sr_update(xgi, XGI_SR11, XGI_SR11_DDC_MASK, ddc->lines);

	ret = i2c_bit_add_bus(adapter);
	if (ret) {
		drm_err(dev, "Failed to register the DDC bus: %d\n", ret);
		return ERR_PTR(ret);
	}

	/* Unbind unmaps the registers, so the bus goes then. drmm would wait for the last fd. */
	ret = devm_add_action_or_reset(dev->dev, xgi_ddc_release, ddc);
	if (ret)
		return ERR_PTR(ret);

	return &ddc->adapter;
}
