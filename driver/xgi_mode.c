// SPDX-License-Identifier: GPL-2.0-only

#include <linux/align.h>
#include <linux/array_size.h>
#include <linux/dma-direction.h>
#include <linux/err.h>
#include <linux/iosys-map.h>
#include <linux/math.h>
#include <linux/mutex.h>
#include <linux/slab.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_damage_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_edid.h>
#include <drm/drm_format_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_managed.h>
#include <drm/drm_modes.h>
#include <drm/drm_panic.h>
#include <drm/drm_panic_helper.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_rect.h>
#include <drm/drm_vblank.h>
#include <drm/drm_vblank_helper.h>

#include "xgi_drv.h"

/*
 * Primary plane
 */

static const u32 xgi_primary_plane_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_RGB565,
};

/* The part of the framebuffer that is on the screen, in whole pixels, rounded outwards */
static void xgi_primary_plane_get_visible_src(const struct drm_plane_state *plane_state,
					      struct drm_rect *rect)
{
	rect->x1 = plane_state->src.x1 >> 16;
	rect->y1 = plane_state->src.y1 >> 16;
	rect->x2 = DIV_ROUND_UP(plane_state->src.x2, BIT(16));
	rect->y2 = DIV_ROUND_UP(plane_state->src.y2, BIT(16));
}

static int xgi_primary_plane_helper_atomic_check(struct drm_plane *plane,
						 struct drm_atomic_commit *state)
{
	struct xgi_device *xgi = to_xgi_device(plane->dev);
	struct drm_plane_state *new_plane_state = drm_atomic_get_new_plane_state(state, plane);
	struct drm_plane_state *old_plane_state = drm_atomic_get_old_plane_state(state, plane);
	struct drm_crtc_state *new_crtc_state = NULL;
	struct drm_framebuffer *fb, *old_fb;
	struct drm_rect src_clip;
	int ret;

	if (new_plane_state->crtc)
		new_crtc_state = drm_atomic_get_new_crtc_state(state, new_plane_state->crtc);

	ret = drm_atomic_helper_check_plane_state(new_plane_state, new_crtc_state,
						  DRM_PLANE_NO_SCALING,
						  DRM_PLANE_NO_SCALING,
						  false, true);
	if (ret)
		return ret;

	/* The pitch goes to the chip for a plane on a disabled CRTC as well. */
	fb = new_plane_state->fb;
	if (fb && (!IS_ALIGNED(fb->pitches[0], XGI_PITCH_ALIGN) || fb->pitches[0] > XGI_PITCH_MAX))
		return -EINVAL;

	if (!new_plane_state->visible) {
		/* An enabled CRTC scans out the video memory, so its plane has to be visible. */
		if (new_crtc_state && new_crtc_state->enable)
			return -EINVAL;
		return 0;
	}

	/* In another format or pitch, all of the video memory has to be written again. */
	old_fb = old_plane_state->fb;
	if (old_fb && (fb->format != old_fb->format || fb->pitches[0] != old_fb->pitches[0]))
		new_plane_state->ignore_damage_clips = true;

	/* The video memory holds a copy of the visible part of the framebuffer. */
	xgi_primary_plane_get_visible_src(new_plane_state, &src_clip);
	if ((u64)fb->pitches[0] * drm_rect_height(&src_clip) > xgi->vram_size)
		return -EINVAL;

	return 0;
}

static void xgi_primary_plane_helper_atomic_update(struct drm_plane *plane,
						   struct drm_atomic_commit *state)
{
	struct xgi_device *xgi = to_xgi_device(plane->dev);
	struct drm_plane_state *plane_state = drm_atomic_get_new_plane_state(state, plane);
	struct drm_plane_state *old_plane_state = drm_atomic_get_old_plane_state(state, plane);
	struct drm_shadow_plane_state *shadow_plane_state = to_drm_shadow_plane_state(plane_state);
	struct drm_framebuffer *fb = plane_state->fb;
	struct drm_framebuffer *old_fb = old_plane_state->fb;
	struct drm_crtc_state *crtc_state = drm_atomic_get_new_crtc_state(state, plane_state->crtc);
	struct drm_atomic_helper_damage_iter iter;
	struct drm_rect damage, src_clip;
	int idx;

	/* The video memory is unmapped once the device is gone. */
	if (!drm_dev_enter(plane->dev, &idx))
		return;

	if (!old_fb || fb->format != old_fb->format || fb->pitches[0] != old_fb->pitches[0] ||
	    crtc_state->mode_changed)
		xgi_hw_set_format(xgi, fb->format, fb->pitches[0]);

	/* For a buffer that was imported from another device */
	if (drm_gem_fb_begin_cpu_access(fb, DMA_FROM_DEVICE))
		goto out_drm_dev_exit;

	xgi_primary_plane_get_visible_src(plane_state, &src_clip);

	drm_atomic_helper_damage_iter_init(&iter, old_plane_state, plane_state);
	drm_atomic_for_each_plane_damage(&iter, &damage) {
		struct iosys_map dst = IOSYS_MAP_INIT_VADDR_IOMEM(xgi->vram);
		struct drm_rect dst_clip;

		/* Damage comes for the whole source rectangle, also where it's off the screen. */
		if (!drm_rect_intersect(&damage, &src_clip))
			continue;

		/* The scan-out starts at the first byte of the video memory. */
		dst_clip = damage;
		drm_rect_translate(&dst_clip, -src_clip.x1, -src_clip.y1);
		iosys_map_incr(&dst, drm_fb_clip_offset(fb->pitches[0], fb->format, &dst_clip));
		drm_fb_memcpy(&dst, fb->pitches, shadow_plane_state->data, fb, &damage);
	}

	drm_gem_fb_end_cpu_access(fb, DMA_FROM_DEVICE);

out_drm_dev_exit:
	drm_dev_exit(idx);
}

static void xgi_primary_plane_helper_atomic_disable(struct drm_plane *plane,
						    struct drm_atomic_commit *state)
{
	/* Keep this empty function to avoid calling atomic_update when disabling the plane. */
}

static int xgi_primary_plane_helper_get_scanout_buffer(struct drm_plane *plane,
						       struct drm_scanout_buffer *sb)
{
	struct xgi_device *xgi = to_xgi_device(plane->dev);

	if (plane->state && plane->state->fb) {
		sb->format = plane->state->fb->format;
		sb->width = drm_rect_width(&plane->state->src) >> 16;
		sb->height = drm_rect_height(&plane->state->src) >> 16;
		sb->pitch[0] = plane->state->fb->pitches[0];
		iosys_map_set_vaddr_iomem(&sb->map[0], xgi->vram);
		return 0;
	}
	return -ENODEV;
}

static const struct drm_plane_helper_funcs xgi_primary_plane_helper_funcs = {
	DRM_GEM_SHADOW_PLANE_HELPER_FUNCS,
	.atomic_check = xgi_primary_plane_helper_atomic_check,
	.atomic_update = xgi_primary_plane_helper_atomic_update,
	.atomic_disable = xgi_primary_plane_helper_atomic_disable,
	.get_scanout_buffer = xgi_primary_plane_helper_get_scanout_buffer,
};

static const struct drm_plane_funcs xgi_primary_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	DRM_GEM_SHADOW_PLANE_FUNCS,
	DRM_PANIC_PLANE_FUNCS,
};

/*
 * CRTC
 */

/* The chip widens RGB565 components to 8 bits itself, so both formats use the LUT alike. */
static void xgi_crtc_set_lut(struct drm_crtc *crtc, unsigned int index,
			     u16 red, u16 green, u16 blue)
{
	struct xgi_device *xgi = to_xgi_device(crtc->dev);

	if (drm_WARN_ON_ONCE(crtc->dev, index >= XGI_LUT_SIZE))
		return; /* driver bug */

	xgi_hw_set_lut_entry(xgi, index, red >> 8, green >> 8, blue >> 8);
}

static void xgi_crtc_load_lut(struct drm_crtc *crtc, const struct drm_crtc_state *crtc_state)
{
	if (crtc_state->gamma_lut)
		drm_crtc_load_gamma_888(crtc, crtc_state->gamma_lut->data, xgi_crtc_set_lut);
	else
		drm_crtc_fill_gamma_888(crtc, xgi_crtc_set_lut);
}

/* Limits of the CRTC's counters. The end of a period is compared on fewer bits than its start. */
#define XGI_HTOTAL_MIN	(5 * XGI_CHAR_WIDTH)
#define XGI_HTOTAL_MAX	((BIT(10) + 4) * XGI_CHAR_WIDTH)
#define XGI_HBLANK_MAX	((BIT(8) - 1) * XGI_CHAR_WIDTH)
#define XGI_HSYNC_MAX	((BIT(6) - 1) * XGI_CHAR_WIDTH)
#define XGI_VTOTAL_MAX	(BIT(11) + 1)
#define XGI_VBLANK_MAX	(BIT(9) - 1)
#define XGI_VSYNC_MAX	(BIT(5) - 1)

/* The hsync registers take the positions plus 3 characters, which has to stay below the total. */
#define XGI_HSYNC_END_TO_HTOTAL_MIN	(4 * XGI_CHAR_WIDTH)

static unsigned int xgi_round_to_char(unsigned int pixels)
{
	return DIV_ROUND_CLOSEST(pixels, XGI_CHAR_WIDTH) * XGI_CHAR_WIDTH;
}

static enum drm_mode_status xgi_crtc_adjust_mode(struct drm_display_mode *mode,
						 struct xgi_pll *pll)
{
	unsigned int htotal = mode->htotal;

	if (mode->flags & DRM_MODE_FLAG_INTERLACE)
		return MODE_NO_INTERLACE;
	if (mode->flags & DRM_MODE_FLAG_DBLSCAN)
		return MODE_NO_DBLESCAN;
	if (mode->clock > XGI_MAX_PIXEL_CLOCK_KHZ)
		return MODE_CLOCK_HIGH;
	if (mode->hdisplay > XGI_MAX_HDISPLAY)
		return MODE_VIRTUAL_X;
	if (mode->vdisplay > XGI_MAX_VDISPLAY)
		return MODE_VIRTUAL_Y;
	if (!IS_ALIGNED(mode->hdisplay, XGI_CHAR_WIDTH))
		return MODE_H_ILLEGAL;

	/* The CRTC counts in characters. The visible width has to be exact, the rest is rounded. */
	mode->hsync_start = xgi_round_to_char(mode->hsync_start);
	mode->hsync_end = xgi_round_to_char(mode->hsync_end);
	mode->htotal = xgi_round_to_char(mode->htotal);

	if (mode->htotal < XGI_HTOTAL_MIN || mode->htotal > XGI_HTOTAL_MAX)
		return MODE_BAD_HVALUE;
	if (mode->htotal - mode->hdisplay > XGI_HBLANK_MAX)
		return MODE_HBLANK_WIDE;
	if (mode->hsync_end == mode->hsync_start)
		return MODE_HSYNC_NARROW;
	if (mode->hsync_end - mode->hsync_start > XGI_HSYNC_MAX)
		return MODE_HSYNC_WIDE;
	if (mode->htotal - mode->hsync_end < XGI_HSYNC_END_TO_HTOTAL_MIN)
		return MODE_H_ILLEGAL;
	if (mode->vtotal > XGI_VTOTAL_MAX)
		return MODE_BAD_VVALUE;
	if (mode->vtotal - mode->vdisplay > XGI_VBLANK_MAX)
		return MODE_VBLANK_WIDE;
	if (mode->vsync_end == mode->vsync_start)
		return MODE_VSYNC_NARROW;
	if (mode->vsync_end - mode->vsync_start > XGI_VSYNC_MAX)
		return MODE_VSYNC_WIDE;

	/* Scale the clock with the total, so that the mode keeps its line rate. */
	if (xgi_pll_compute(DIV_ROUND_CLOSEST(mode->clock * mode->htotal, htotal), pll))
		return MODE_NOCLOCK;
	mode->clock = pll->clock_khz;

	return MODE_OK;
}

static enum drm_mode_status
xgi_crtc_helper_mode_valid(struct drm_crtc *crtc, const struct drm_display_mode *mode)
{
	struct drm_display_mode adjusted_mode;
	struct xgi_pll pll;

	drm_mode_init(&adjusted_mode, mode);

	return xgi_crtc_adjust_mode(&adjusted_mode, &pll);
}

static void xgi_crtc_helper_mode_set_nofb(struct drm_crtc *crtc)
{
	struct xgi_device *xgi = to_xgi_device(crtc->dev);
	struct drm_crtc_state *crtc_state = crtc->state;
	struct xgi_crtc_state *xgi_crtc_state = to_xgi_crtc_state(crtc_state);
	int idx;

	if (!drm_dev_enter(crtc->dev, &idx))
		return;

	xgi_hw_set_mode(xgi, &crtc_state->adjusted_mode, &xgi_crtc_state->pll);

	drm_dev_exit(idx);
}

static int xgi_crtc_helper_atomic_check(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	struct drm_device *dev = crtc->dev;
	struct drm_crtc_state *crtc_state = drm_atomic_get_new_crtc_state(state, crtc);
	struct xgi_crtc_state *xgi_crtc_state = to_xgi_crtc_state(crtc_state);
	int ret;

	/* A table set on a disabled CRTC gets loaded when the CRTC is enabled. */
	if (crtc_state->gamma_lut &&
	    crtc_state->gamma_lut->length != XGI_LUT_SIZE * sizeof(struct drm_color_lut)) {
		drm_dbg(dev, "Wrong size for gamma_lut %zu\n", crtc_state->gamma_lut->length);
		return -EINVAL;
	}

	if (!crtc_state->enable)
		return 0;

	ret = drm_atomic_helper_check_crtc_primary_plane(crtc_state);
	if (ret)
		return ret;

	if (drm_atomic_crtc_needs_modeset(crtc_state)) {
		struct drm_display_mode *adjusted_mode = &crtc_state->adjusted_mode;

		drm_mode_copy(adjusted_mode, &crtc_state->mode);
		if (xgi_crtc_adjust_mode(adjusted_mode, &xgi_crtc_state->pll) != MODE_OK)
			return -EINVAL;
		drm_mode_set_crtcinfo(adjusted_mode, 0);
	}

	return 0;
}

static void xgi_crtc_helper_atomic_flush(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	struct drm_crtc_state *crtc_state = drm_atomic_get_new_crtc_state(state, crtc);
	int idx;

	if (crtc_state->enable && crtc_state->color_mgmt_changed &&
	    drm_dev_enter(crtc->dev, &idx)) {
		xgi_crtc_load_lut(crtc, crtc_state);
		drm_dev_exit(idx);
	}

	drm_crtc_vblank_atomic_flush(crtc, state);
}

static void xgi_crtc_helper_atomic_enable(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	struct xgi_device *xgi = to_xgi_device(crtc->dev);
	struct drm_crtc_state *crtc_state = drm_atomic_get_new_crtc_state(state, crtc);
	int idx;

	if (drm_dev_enter(crtc->dev, &idx)) {
		/* The chip loses the lookup table when it is initialized again. */
		xgi_crtc_load_lut(crtc, crtc_state);

		xgi_hw_enable_display(xgi, true);
		drm_dev_exit(idx);
	}

	drm_crtc_vblank_on(crtc);
}

static void xgi_crtc_helper_atomic_disable(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	struct xgi_device *xgi = to_xgi_device(crtc->dev);
	int idx;

	drm_crtc_vblank_off(crtc);

	if (drm_dev_enter(crtc->dev, &idx)) {
		xgi_hw_enable_display(xgi, false);
		drm_dev_exit(idx);
	}
}

static const struct drm_crtc_helper_funcs xgi_crtc_helper_funcs = {
	.mode_valid = xgi_crtc_helper_mode_valid,
	.mode_set_nofb = xgi_crtc_helper_mode_set_nofb,
	.atomic_check = xgi_crtc_helper_atomic_check,
	.atomic_flush = xgi_crtc_helper_atomic_flush,
	.atomic_enable = xgi_crtc_helper_atomic_enable,
	.atomic_disable = xgi_crtc_helper_atomic_disable,
};

static struct drm_crtc_state *xgi_crtc_create_state(struct drm_crtc *crtc)
{
	struct xgi_crtc_state *xgi_crtc_state;

	xgi_crtc_state = kzalloc_obj(*xgi_crtc_state);
	if (!xgi_crtc_state)
		return ERR_PTR(-ENOMEM);

	__drm_atomic_helper_crtc_state_init(&xgi_crtc_state->base, crtc);

	return &xgi_crtc_state->base;
}

static struct drm_crtc_state *xgi_crtc_atomic_duplicate_state(struct drm_crtc *crtc)
{
	struct xgi_crtc_state *new_xgi_crtc_state, *xgi_crtc_state;

	if (drm_WARN_ON(crtc->dev, !crtc->state))
		return NULL;

	new_xgi_crtc_state = kmalloc_obj(*new_xgi_crtc_state);
	if (!new_xgi_crtc_state)
		return NULL;
	__drm_atomic_helper_crtc_duplicate_state(crtc, &new_xgi_crtc_state->base);

	xgi_crtc_state = to_xgi_crtc_state(crtc->state);

	new_xgi_crtc_state->pll = xgi_crtc_state->pll;

	return &new_xgi_crtc_state->base;
}

static void xgi_crtc_atomic_destroy_state(struct drm_crtc *crtc, struct drm_crtc_state *state)
{
	struct xgi_crtc_state *xgi_crtc_state = to_xgi_crtc_state(state);

	__drm_atomic_helper_crtc_destroy_state(&xgi_crtc_state->base);
	kfree(xgi_crtc_state);
}

static const struct drm_crtc_funcs xgi_crtc_funcs = {
	.destroy = drm_crtc_cleanup,
	.set_config = drm_atomic_helper_set_config,
	.page_flip = drm_atomic_helper_page_flip,
	.atomic_create_state = xgi_crtc_create_state,
	.atomic_duplicate_state = xgi_crtc_atomic_duplicate_state,
	.atomic_destroy_state = xgi_crtc_atomic_destroy_state,
	DRM_CRTC_VBLANK_TIMER_FUNCS,
};

/*
 * Encoder
 */

/* The CRTC feeds the DAC and a TMDS transmitter at once. Both leave through one DVI-I connector. */
static const struct drm_encoder_funcs xgi_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};

/*
 * Connector
 */

/* DDC goes through the chip's registers, and those are unmapped after an unplug. */
static int xgi_connector_helper_get_modes(struct drm_connector *connector)
{
	struct xgi_device *xgi = to_xgi_device(connector->dev);
	int idx, count;

	if (!drm_dev_enter(connector->dev, &idx))
		return 0;

	if (xgi->physical_status == connector_status_connected) {
		count = drm_connector_helper_get_modes(connector);
	} else {
		drm_edid_connector_update(connector, NULL);

		/* No EDID. Offer the standard modes and prefer one that suits a BMC. */
		count = drm_add_modes_noedid(connector, XGI_MAX_HDISPLAY, XGI_MAX_VDISPLAY);
		if (count)
			drm_set_preferred_mode(connector, 1024, 768);
	}

	drm_dev_exit(idx);

	return count;
}

/* Always reports a display, as ast and mgag200 do: a board with a BMC has nothing on DDC. */
static int xgi_connector_helper_detect_ctx(struct drm_connector *connector,
					   struct drm_modeset_acquire_ctx *ctx, bool force)
{
	struct xgi_device *xgi = to_xgi_device(connector->dev);
	enum drm_connector_status status;
	int idx;

	if (!drm_dev_enter(connector->dev, &idx))
		return connector_status_disconnected;

	status = drm_connector_helper_detect_from_ddc(connector, ctx, force);

	drm_dev_exit(idx);

	/* The modes depend on what DDC found, so make user space probe again. */
	if (status != xgi->physical_status)
		++connector->epoch_counter;
	xgi->physical_status = status;

	return connector_status_connected;
}

static const struct drm_connector_helper_funcs xgi_connector_helper_funcs = {
	.get_modes = xgi_connector_helper_get_modes,
	.detect_ctx = xgi_connector_helper_detect_ctx,
};

static const struct drm_connector_funcs xgi_connector_funcs = {
	.fill_modes = drm_helper_probe_single_connector_modes,
	.destroy = drm_connector_cleanup,
	.atomic_create_state = drm_atomic_helper_connector_create_state,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
};

/*
 * Mode config
 */

static enum drm_mode_status xgi_mode_config_mode_valid(struct drm_device *dev,
						       const struct drm_display_mode *mode)
{
	const struct drm_format_info *info = drm_format_info(DRM_FORMAT_XRGB8888);
	struct xgi_device *xgi = to_xgi_device(dev);
	u64 pitch;

	if (drm_WARN_ON_ONCE(dev, !info))
		return MODE_ERROR; /* driver bug */

	pitch = drm_format_info_min_pitch(info, 0, mode->hdisplay);
	if (!pitch)
		return MODE_BAD_WIDTH;
	if (pitch > XGI_PITCH_MAX)
		return MODE_BAD_WIDTH; /* maximum programmable pitch */
	if (pitch * mode->vdisplay > xgi->vram_size)
		return MODE_MEM;

	return MODE_OK;
}

static void xgi_mode_config_helper_atomic_commit_tail(struct drm_atomic_commit *state)
{
	struct xgi_device *xgi = to_xgi_device(state->dev);

	/* A connector probe can run at the same time, and DDC uses the same index registers. */
	mutex_lock(&xgi->modeset_lock);
	drm_atomic_helper_commit_tail(state);
	mutex_unlock(&xgi->modeset_lock);
}

static const struct drm_mode_config_helper_funcs xgi_mode_config_helper_funcs = {
	.atomic_commit_tail = xgi_mode_config_helper_atomic_commit_tail,
};

static const struct drm_mode_config_funcs xgi_mode_config_funcs = {
	.fb_create = drm_gem_fb_create_with_dirty,
	.mode_valid = xgi_mode_config_mode_valid,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

int xgi_mode_config_init(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	struct drm_plane *primary_plane = &xgi->primary_plane;
	struct drm_crtc *crtc = &xgi->crtc;
	struct drm_encoder *encoder = &xgi->encoder;
	struct drm_connector *connector = &xgi->connector;
	struct i2c_adapter *ddc;
	int ret;

	ret = drmm_mutex_init(dev, &xgi->modeset_lock);
	if (ret)
		return ret;

	ret = drmm_mode_config_init(dev);
	if (ret)
		return ret;

	dev->mode_config.funcs = &xgi_mode_config_funcs;
	dev->mode_config.min_width = 0;
	dev->mode_config.min_height = 0;
	dev->mode_config.max_width = XGI_MAX_FB_WIDTH;
	dev->mode_config.max_height = DRM_SHADOW_PLANE_MAX_HEIGHT;
	dev->mode_config.preferred_depth = 24;
	dev->mode_config.helper_private = &xgi_mode_config_helper_funcs;

	ret = drm_universal_plane_init(dev, primary_plane, 0, &xgi_primary_plane_funcs,
				       xgi_primary_plane_formats,
				       ARRAY_SIZE(xgi_primary_plane_formats),
				       NULL, DRM_PLANE_TYPE_PRIMARY, NULL);
	if (ret)
		return ret;
	drm_plane_helper_add(primary_plane, &xgi_primary_plane_helper_funcs);
	drm_plane_enable_fb_damage_clips(primary_plane);

	ret = drm_crtc_init_with_planes(dev, crtc, primary_plane, NULL, &xgi_crtc_funcs, NULL);
	if (ret)
		return ret;
	drm_crtc_helper_add(crtc, &xgi_crtc_helper_funcs);

	ret = drm_mode_crtc_set_gamma_size(crtc, XGI_LUT_SIZE);
	if (ret)
		return ret;
	drm_crtc_enable_color_mgmt(crtc, 0, false, XGI_LUT_SIZE);

	ret = drm_encoder_init(dev, encoder, &xgi_encoder_funcs, DRM_MODE_ENCODER_TMDS, NULL);
	if (ret)
		return ret;
	encoder->possible_crtcs = drm_crtc_mask(crtc);

	ddc = xgi_ddc_create(xgi);
	if (IS_ERR(ddc))
		return PTR_ERR(ddc);

	ret = drm_connector_init_with_ddc(dev, connector, &xgi_connector_funcs,
					  DRM_MODE_CONNECTOR_DVII, ddc);
	if (ret)
		return ret;
	drm_connector_helper_add(connector, &xgi_connector_helper_funcs);

	connector->polled = DRM_CONNECTOR_POLL_CONNECT | DRM_CONNECTOR_POLL_DISCONNECT;

	xgi->physical_status = connector->status;

	ret = drm_connector_attach_encoder(connector, encoder);
	if (ret)
		return ret;

	ret = drm_vblank_init(dev, 1);
	if (ret)
		return ret;

	ret = drm_mode_config_create_initial_state(dev);
	if (ret)
		return ret;

	drmm_kms_helper_poll_init(dev);

	return 0;
}
