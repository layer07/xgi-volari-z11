/* SPDX-License-Identifier: GPL-2.0-only */

#ifndef __XGI_DRV_H__
#define __XGI_DRV_H__

#include <linux/bits.h>
#include <linux/container_of.h>
#include <linux/io.h>
#include <linux/limits.h>
#include <linux/mutex.h>
#include <linux/sizes.h>
#include <linux/types.h>

#include <drm/drm_connector.h>
#include <drm/drm_crtc.h>
#include <drm/drm_device.h>
#include <drm/drm_encoder.h>
#include <drm/drm_plane.h>

#include <video/vga.h>

#include "xgi_reg.h"

struct drm_display_mode;
struct drm_format_info;
struct i2c_adapter;

#define XGI_LUT_SIZE		256

/* Single-link TMDS limit of the DVI transmitter behind the DVO port */
#define XGI_MAX_PIXEL_CLOCK_KHZ	165000

/* The largest display mode that has been tested on the chip */
#define XGI_MAX_HDISPLAY	1920
#define XGI_MAX_VDISPLAY	1200

/* The CRTC counts horizontal positions in characters of 8 pixels. */
#define XGI_CHAR_WIDTH		8

/* The pitch goes to the chip in units of 8 bytes and, as line width, of 64 bytes on 8 bits. */
#define XGI_PITCH_ALIGN		8
#define XGI_LINE_WIDTH_UNIT	64
#define XGI_PITCH_MAX		((U8_MAX - 1) * XGI_LINE_WIDTH_UNIT)

/* The widest XRGB8888 framebuffer with a pitch that the chip takes */
#define XGI_MAX_FB_WIDTH	(XGI_PITCH_MAX / 4)

/* The size of the memory BAR on the HP t5325. XGI's driver has geometries for more. */
#define XGI_VRAM_SIZE_MAX	SZ_64M

/* Settings of the synthesizer for a pixel clock, and the clock they produce */
struct xgi_pll {
	u8 sr2b;
	u8 sr2c;
	unsigned int clock_khz;
};

struct xgi_crtc_state {
	struct drm_crtc_state base;

	struct xgi_pll pll;
};

#define to_xgi_crtc_state(crtc_state) \
	container_of_const(crtc_state, struct xgi_crtc_state, base)

struct xgi_device {
	struct drm_device dev;

	void __iomem *ioregs;	/* VGA ports 0x3c0 to 0x3df in the MMIO BAR */
	void __iomem *vram;
	resource_size_t vram_size;	/* video memory within the mapping */

	/* Serializes access to the I/O registers */
	struct mutex modeset_lock;

	struct drm_plane primary_plane;
	struct drm_crtc crtc;
	struct drm_encoder encoder;
	struct drm_connector connector;

	/* What DDC found. The connector itself always reports a display. */
	enum drm_connector_status physical_status;
};

#define to_xgi_device(drm) \
	container_of_const(drm, struct xgi_device, dev)

/*
 * Register access
 */

static inline u8 xgi_io_read8(struct xgi_device *xgi, u16 port)
{
	return ioread8(xgi->ioregs + port - XGI_VGA_PORT_FIRST);
}

static inline void xgi_io_write8(struct xgi_device *xgi, u16 port, u8 val)
{
	iowrite8(val, xgi->ioregs + port - XGI_VGA_PORT_FIRST);
}

static inline u8 xgi_get_index_reg(struct xgi_device *xgi, u16 port, u8 index)
{
	xgi_io_write8(xgi, port, index);
	return xgi_io_read8(xgi, port + 1);
}

static inline void xgi_set_index_reg(struct xgi_device *xgi, u16 port, u8 index, u8 val)
{
	xgi_io_write8(xgi, port, index);
	xgi_io_write8(xgi, port + 1, val);
}

static inline void xgi_update_index_reg(struct xgi_device *xgi, u16 port, u8 index,
					u8 mask, u8 val)
{
	u8 tmp = xgi_get_index_reg(xgi, port, index);

	xgi_io_write8(xgi, port + 1, (tmp & ~mask) | (val & mask));
}

#define xgi_sr_read(xgi, index) \
	xgi_get_index_reg(xgi, VGA_SEQ_I, index)
#define xgi_sr_write(xgi, index, val) \
	xgi_set_index_reg(xgi, VGA_SEQ_I, index, val)
#define xgi_sr_update(xgi, index, mask, val) \
	xgi_update_index_reg(xgi, VGA_SEQ_I, index, mask, val)

#define xgi_cr_read(xgi, index) \
	xgi_get_index_reg(xgi, VGA_CRT_IC, index)
#define xgi_cr_write(xgi, index, val) \
	xgi_set_index_reg(xgi, VGA_CRT_IC, index, val)
#define xgi_cr_update(xgi, index, mask, val) \
	xgi_update_index_reg(xgi, VGA_CRT_IC, index, mask, val)

/* xgi_ddc.c */
struct i2c_adapter *xgi_ddc_create(struct xgi_device *xgi);

/* xgi_hw.c */
int xgi_pll_compute(unsigned int clock_khz, struct xgi_pll *pll);
void xgi_hw_unlock(struct xgi_device *xgi);
void xgi_hw_set_mode(struct xgi_device *xgi, const struct drm_display_mode *mode,
		     const struct xgi_pll *pll);
void xgi_hw_set_format(struct xgi_device *xgi, const struct drm_format_info *format,
		       unsigned int pitch);
void xgi_hw_enable_display(struct xgi_device *xgi, bool enable);
void xgi_hw_set_lut_entry(struct xgi_device *xgi, u8 index, u8 red, u8 green, u8 blue);

/* xgi_mode.c */
int xgi_mode_config_init(struct xgi_device *xgi);

/* xgi_post.c */
bool xgi_post_is_needed(struct xgi_device *xgi);
int xgi_post(struct xgi_device *xgi);
void xgi_post_take_over(struct xgi_device *xgi);
resource_size_t xgi_post_get_vram_size(struct xgi_device *xgi);

#endif
