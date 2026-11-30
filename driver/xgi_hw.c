// SPDX-License-Identifier: GPL-2.0-only

#include <linux/array_size.h>
#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/errno.h>
#include <linux/limits.h>
#include <linux/math.h>

#include <drm/drm_fourcc.h>
#include <drm/drm_modes.h>

#include "xgi_drv.h"

/* Returns the bits @msb:@lsb of @val, placed in the register field @field */
#define xgi_bits(field, val, msb, lsb) \
	FIELD_PREP(field, FIELD_GET(GENMASK(msb, lsb), val))

/*
 * Pixel clock
 */

/* From the Volari Z9M's databook: f = ref * numerator / denominator * divider / post scaler */
#define XGI_PLL_REF_HZ		14318180	/* the reference crystal */
#define XGI_PLL_REF_KHZ		(XGI_PLL_REF_HZ / 1000)
#define XGI_PLL_M_MIN		22		/* m and n as in XGI's clock table */
#define XGI_PLL_M_MAX		127
#define XGI_PLL_N_MIN		2
#define XGI_PLL_N_MAX		14
/* Measured on an HP t5325: the VCO locks from 25 to 500 MHz and runs away above that. */
#define XGI_PLL_VCO_MIN_KHZ	100000
#define XGI_PLL_VCO_MAX_KHZ	400000

static const struct {
	u8 post_scaler;
	u8 sr2c;
} xgi_pll_post_scalers[] = {
	{ 8, XGI_CLK2_POST_SCALER_X2 | XGI_CLK2_POST_SCALER(4) },
	{ 6, XGI_CLK2_POST_SCALER_X2 | XGI_CLK2_POST_SCALER(3) },
	{ 4, XGI_CLK2_POST_SCALER(4) },
	{ 3, XGI_CLK2_POST_SCALER(3) },
	{ 2, XGI_CLK2_POST_SCALER(2) },
	{ 1, XGI_CLK2_POST_SCALER(1) },
};

/* Fails if the PLL can't get within 0.5 % of the clock. */
int xgi_pll_compute(unsigned int clock_khz, struct xgi_pll *pll)
{
	unsigned int clock_hz = clock_khz * 1000;
	unsigned int best_diff = UINT_MAX;
	unsigned int divider, i, n, hz;

	if (!clock_khz || clock_khz > XGI_MAX_PIXEL_CLOCK_KHZ)
		return -EINVAL;

	for (divider = 1; divider <= 2; divider++) {
		for (i = 0; i < ARRAY_SIZE(xgi_pll_post_scalers); i++) {
			unsigned int post_scaler = xgi_pll_post_scalers[i].post_scaler;
			unsigned int vco_khz = clock_khz * post_scaler;

			if (vco_khz < XGI_PLL_VCO_MIN_KHZ || vco_khz > XGI_PLL_VCO_MAX_KHZ)
				continue;

			for (n = XGI_PLL_N_MIN; n <= XGI_PLL_N_MAX; n++) {
				unsigned int m = DIV_ROUND_CLOSEST(vco_khz * n,
								   XGI_PLL_REF_KHZ * divider);
				unsigned int diff;

				if (m < XGI_PLL_M_MIN || m > XGI_PLL_M_MAX)
					continue;

				/* The product fits 32 bits with any m and divider. */
				hz = XGI_PLL_REF_HZ * m * divider / (n * post_scaler);
				if (hz > XGI_MAX_PIXEL_CLOCK_KHZ * 1000)
					continue;

				/* On a tie the first stays: no divider, highest VCO, smallest n. */
				diff = abs_diff(hz, clock_hz);
				if (diff >= best_diff)
					continue;

				best_diff = diff;
				pll->clock_khz = DIV_ROUND_CLOSEST(hz, 1000);
				pll->sr2b = FIELD_PREP(XGI_CLK1_NUMERATOR_MASK, m - 1) |
					    (divider == 2 ? XGI_CLK1_DIVIDER_X2 : 0);
				pll->sr2c = xgi_pll_post_scalers[i].sr2c |
					    FIELD_PREP(XGI_CLK2_DENOMINATOR_MASK, n - 1);
			}
		}
	}

	if (best_diff > clock_hz / 200)
		return -EINVAL;

	return 0;
}

/*
 * Display modes
 */

void xgi_hw_unlock(struct xgi_device *xgi)
{
	xgi_sr_write(xgi, XGI_SR05, XGI_SR05_UNLOCK);
}

static void xgi_hw_set_std_regs(struct xgi_device *xgi)
{
	static const u8 gfx[] = {
		[VGA_GFX_SR_VALUE]	= 0x00,
		[VGA_GFX_SR_ENABLE]	= 0x00,
		[VGA_GFX_COMPARE_VALUE]	= 0x00,
		[VGA_GFX_DATA_ROTATE]	= 0x00,
		[VGA_GFX_PLANE_READ]	= 0x00,
		[VGA_GFX_MODE]		= 0x00,
		[VGA_GFX_MISC]		= VGA_GR06_GRAPHICS_MODE | XGI_GR06_MAP_A0000_64K,
		[VGA_GFX_COMPARE_MASK]	= XGI_GR07_ALL_PLANES,
		[VGA_GFX_BIT_MASK]	= 0xff,
	};
	unsigned int i;

	xgi_sr_write(xgi, VGA_SEQ_RESET, XGI_SR00_NO_RESET);
	xgi_sr_write(xgi, VGA_SEQ_CLOCK_MODE, VGA_SR01_SCREEN_OFF | VGA_SR01_CHAR_CLK_8DOTS);
	xgi_sr_write(xgi, VGA_SEQ_PLANE_WRITE, VGA_SR02_ALL_PLANES);
	xgi_sr_write(xgi, VGA_SEQ_CHARACTER_MAP, 0x00);
	xgi_sr_write(xgi, VGA_SEQ_MEMORY_MODE,
		     VGA_SR04_EXT_MEM | VGA_SR04_SEQ_MODE | VGA_SR04_CHN_4M);

	/* Attribute controller: identity palette, graphics mode */
	for (i = 0; i <= VGA_ATC_COLOR_PAGE; i++) {
		u8 val = 0x00;

		if (i <= VGA_ATC_PALETTEF)
			val = i;
		else if (i == VGA_ATC_MODE)
			val = XGI_AR10_GRAPHICS;

		xgi_io_read8(xgi, VGA_IS1_RC);
		xgi_io_write8(xgi, VGA_ATT_IW, i);
		xgi_io_write8(xgi, VGA_ATT_W, val);
	}
	xgi_io_read8(xgi, VGA_IS1_RC);
	xgi_io_write8(xgi, VGA_ATT_IW, VGA_AR_ENABLE_DISPLAY);

	for (i = 0; i < ARRAY_SIZE(gfx); i++)
		xgi_set_index_reg(xgi, VGA_GFX_I, i, gfx[i]);
}

/* The register layout is the one of SiS_CalcCRRegisters() in sisfb, as xgifb adjusted it. */
static void xgi_hw_set_timings(struct xgi_device *xgi, const struct drm_display_mode *mode)
{
	unsigned int ht = mode->htotal / XGI_CHAR_WIDTH - 5;
	unsigned int hde = mode->hdisplay / XGI_CHAR_WIDTH - 1;
	unsigned int hbs = mode->hdisplay / XGI_CHAR_WIDTH - 1;
	unsigned int hbe = mode->htotal / XGI_CHAR_WIDTH - 1;
	unsigned int hrs = mode->hsync_start / XGI_CHAR_WIDTH + 3;
	unsigned int hre = mode->hsync_end / XGI_CHAR_WIDTH + 3;
	unsigned int vt = mode->vtotal - 2;
	unsigned int vde = mode->vdisplay - 1;
	unsigned int vbs = mode->vdisplay - 1;
	unsigned int vbe = mode->vtotal - 1;
	unsigned int vrs = mode->vsync_start - 1;
	unsigned int vre = mode->vsync_end - 1;
	u8 misc;

	misc = VGA_MIS_COLOR | VGA_MIS_ENB_MEM_ACCESS | VGA_MIS_ENB_PLL_LOAD |
	       VGA_MIS_SEL_HIGH_PAGE;
	if (mode->flags & DRM_MODE_FLAG_NHSYNC)
		misc |= XGI_MISC_HSYNC_NEG;
	if (mode->flags & DRM_MODE_FLAG_NVSYNC)
		misc |= XGI_MISC_VSYNC_NEG;
	xgi_io_write8(xgi, VGA_MIS_W, misc);

	xgi_cr_update(xgi, VGA_CRTC_V_SYNC_END, VGA_CR11_LOCK_CR0_CR7, 0);

	/* This CRTC starts the hsync pulse one character later than the SiS 315's: hrs - 1. */
	xgi_cr_write(xgi, VGA_CRTC_H_TOTAL, ht);
	xgi_cr_write(xgi, VGA_CRTC_H_DISP, hde);
	xgi_cr_write(xgi, VGA_CRTC_H_BLANK_START, hbs);
	xgi_cr_write(xgi, VGA_CRTC_H_BLANK_END, XGI_CR03_VRETRACE_ACCESS |
						xgi_bits(XGI_CR03_HBE_4_0, hbe, 4, 0));
	xgi_cr_write(xgi, VGA_CRTC_H_SYNC_START, hrs - 1);
	xgi_cr_write(xgi, VGA_CRTC_H_SYNC_END, xgi_bits(XGI_CR05_HBE_5, hbe, 5, 5) |
					       xgi_bits(XGI_CR05_HRE_4_0, hre - 1, 4, 0));
	xgi_sr_write(xgi, XGI_SR0B, xgi_bits(XGI_SR0B_HT_9_8, ht, 9, 8) |
				    xgi_bits(XGI_SR0B_HDE_9_8, hde, 9, 8) |
				    xgi_bits(XGI_SR0B_HBS_9_8, hbs, 9, 8) |
				    xgi_bits(XGI_SR0B_HRS_9_8, hrs - 1, 9, 8));
	xgi_sr_write(xgi, XGI_SR0C, xgi_bits(XGI_SR0C_HBE_7_6, hbe, 7, 6) |
				    xgi_bits(XGI_SR0C_HRE_5, hre - 1, 5, 5));
	xgi_sr_update(xgi, XGI_SR0E, XGI_SR0E_SKEW_MASK,
		      FIELD_PREP(XGI_SR0E_SKEW_MASK, XGI_SR0E_SKEW_DEFAULT));

	/* The line compare gets all ten bits set, in CR18, CR07 and CR09, to keep it away. */
	xgi_cr_write(xgi, VGA_CRTC_V_TOTAL, vt);
	xgi_cr_write(xgi, VGA_CRTC_OVERFLOW, xgi_bits(XGI_CR07_VT_8, vt, 8, 8) |
					     xgi_bits(XGI_CR07_VDE_8, vde, 8, 8) |
					     xgi_bits(XGI_CR07_VRS_8, vrs, 8, 8) |
					     xgi_bits(XGI_CR07_VBS_8, vbs, 8, 8) |
					     XGI_CR07_LC_8 |
					     xgi_bits(XGI_CR07_VT_9, vt, 9, 9) |
					     xgi_bits(XGI_CR07_VDE_9, vde, 9, 9) |
					     xgi_bits(XGI_CR07_VRS_9, vrs, 9, 9));
	xgi_cr_write(xgi, VGA_CRTC_PRESET_ROW, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_MAX_SCAN, xgi_bits(XGI_CR09_VBS_9, vbs, 9, 9) |
					     XGI_CR09_LC_9);
	xgi_cr_write(xgi, VGA_CRTC_CURSOR_START, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_CURSOR_END, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_START_HI, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_START_LO, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_CURSOR_HI, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_CURSOR_LO, 0x00);
	xgi_cr_write(xgi, VGA_CRTC_V_SYNC_START, vrs);
	xgi_cr_write(xgi, VGA_CRTC_V_SYNC_END, xgi_bits(XGI_CR11_VRE_3_0, vre, 3, 0));
	xgi_cr_write(xgi, VGA_CRTC_V_DISP_END, vde);
	xgi_cr_write(xgi, VGA_CRTC_UNDERLINE, XGI_CR14_DOUBLEWORD);
	xgi_cr_write(xgi, VGA_CRTC_V_BLANK_START, vbs);
	xgi_cr_write(xgi, VGA_CRTC_V_BLANK_END, vbe);
	xgi_cr_write(xgi, VGA_CRTC_MODE, VGA_CR17_H_V_SIGNALS_ENABLED | XGI_CR17_ADDRESS_WRAP |
					 XGI_CR17_MAP14 | XGI_CR17_MAP13);
	xgi_cr_write(xgi, VGA_CRTC_LINE_COMPARE, 0xff);
	xgi_sr_write(xgi, XGI_SR0A, xgi_bits(XGI_SR0A_VT_10, vt, 10, 10) |
				    xgi_bits(XGI_SR0A_VDE_10, vde, 10, 10) |
				    xgi_bits(XGI_SR0A_VBS_10, vbs, 10, 10) |
				    xgi_bits(XGI_SR0A_VRS_10, vrs, 10, 10) |
				    xgi_bits(XGI_SR0A_VBE_8, vbe, 8, 8) |
				    xgi_bits(XGI_SR0A_VRE_4, vre, 4, 4));
	xgi_sr_write(xgi, XGI_SR0D, 0x00);

	/* The digital port has its own sync registers, which take the unadjusted positions. */
	xgi_sr_write(xgi, XGI_SR2E, hrs);
	xgi_sr_write(xgi, XGI_SR2F, xgi_bits(XGI_SR2F_HRS_9_8, hrs, 9, 8) |
				    xgi_bits(XGI_SR2F_HRE_5_0, hre, 5, 0));
	xgi_sr_update(xgi, XGI_SR30, XGI_SR30_BITS_4_2, 0);
	xgi_sr_write(xgi, XGI_SR34, vrs);
	xgi_sr_update(xgi, XGI_SR35, XGI_SR35_VRS_10_8, xgi_bits(XGI_SR35_VRS_10_8, vrs, 10, 8));
	xgi_sr_update(xgi, XGI_SR3F, XGI_SR3F_VRE_5_0, xgi_bits(XGI_SR3F_VRE_5_0, vre, 5, 0));

	xgi_sr_update(xgi, XGI_SR30, XGI_SR30_FP_HSYNC_NEG,
		      mode->flags & DRM_MODE_FLAG_NHSYNC ? XGI_SR30_FP_HSYNC_NEG : 0);
	xgi_sr_update(xgi, XGI_SR35, XGI_SR35_FP_VSYNC_NEG,
		      mode->flags & DRM_MODE_FLAG_NVSYNC ? XGI_SR35_FP_VSYNC_NEG : 0);
}

static void xgi_hw_set_fp_regs(struct xgi_device *xgi)
{
	u8 fp = xgi_cr_read(xgi, XGI_CR37) & XGI_CR37_FP_MASK;
	u8 delay = fp ? 0x00 : XGI_CR46_DUAL_12;

	xgi_cr_write(xgi, XGI_CR2E, 0x00);
	xgi_cr_write(xgi, XGI_CR2F, 0x00);
	xgi_cr_write(xgi, XGI_CR46, delay);
	xgi_cr_write(xgi, XGI_CR47, delay);

	/* No dithering, the transmitter takes all 24 bits. */
	xgi_sr_update(xgi, XGI_SR06, XGI_SR06_FP_SINGLE_24 | XGI_SR06_FP_DITHER,
		      fp & XGI_CR37_FP_SINGLE_24 ? XGI_SR06_FP_SINGLE_24 : 0);
	xgi_sr_update(xgi, XGI_SR09, XGI_SR09_FP_ENABLE | XGI_SR09_FP_18BIT,
		      XGI_SR09_FP_ENABLE | (fp & XGI_CR37_FP_18BIT ? XGI_SR09_FP_18BIT : 0));

	xgi_sr_update(xgi, XGI_SR1E, XGI_SR1E_FP_BLANK_NEG, XGI_SR1E_FP_BLANK_NEG);
}

/* Leaves the picture blanked. Format and pitch belong to xgi_hw_set_format(). */
void xgi_hw_set_mode(struct xgi_device *xgi, const struct drm_display_mode *mode,
		     const struct xgi_pll *pll)
{
	unsigned int i;

	xgi_hw_set_std_regs(xgi);

	for (i = XGI_SR0A; i <= XGI_SR0E; i++)
		xgi_sr_write(xgi, i, 0x00);

	xgi_hw_set_timings(xgi, mode);

	/* Pixel clock, from the synthesizer */
	xgi_sr_update(xgi, XGI_SR31, XGI_SR31_DCLK_SOURCE_MASK, 0);
	xgi_sr_write(xgi, XGI_SR2B, pll->sr2b);
	xgi_sr_write(xgi, XGI_SR2C, pll->sr2c);
	xgi_sr_write(xgi, XGI_SR2D, XGI_CLK3_DEFAULT);
	xgi_sr_update(xgi, XGI_SR32, XGI_SR32_DCLK_200MHZ | XGI_SR32_2_PIXEL_MODE, 0);

	xgi_hw_set_fp_regs(xgi);

	/* Thresholds of the scan-out FIFO */
	xgi_sr_update(xgi, XGI_SR3D, XGI_SR3D_AUTO_THRESHOLD, 0);
	xgi_sr_write(xgi, XGI_SR08, XGI_SR08_THRESHOLD_DEFAULT);
	xgi_sr_update(xgi, XGI_SR09, XGI_SR09_THRESHOLD_MASK, XGI_SR09_THRESHOLD_DEFAULT);
	xgi_sr_update(xgi, XGI_SR3D, XGI_SR3D_AUTO_THRESHOLD, XGI_SR3D_AUTO_THRESHOLD);

	xgi_cr_write(xgi, XGI_CR19, 0x00);

	/* The line compare has 10 bits. Without this, the scan-out restarts at line 1024. */
	xgi_sr_update(xgi, XGI_SR0F, XGI_SR0F_BIT6 | XGI_SR0F_LINE_COMPARE_OFF,
		      XGI_SR0F_LINE_COMPARE_OFF);

	xgi_sr_update(xgi, XGI_SR21, XGI_SR21_BIT7 | XGI_SR21_BIT6 | XGI_SR21_READ_CACHE,
		      XGI_SR21_BIT7 | XGI_SR21_READ_CACHE);
	xgi_cr_write(xgi, XGI_CR52, XGI_CR52_DEFAULT);
	xgi_cr_update(xgi, XGI_CR51, XGI_CR51_BIT4, XGI_CR51_BIT4);

	/* All pixel formats go through the 8-bit color lookup table. */
	xgi_sr_update(xgi, XGI_SR07, XGI_SR07_DAC_SPEED_MASK | XGI_SR07_GAMMA, XGI_SR07_GAMMA);
	xgi_sr_update(xgi, XGI_SR40, XGI_SR40_DAC_SPEED_MASK, 0);
	xgi_io_write8(xgi, VGA_PEL_MSK, 0xff);
}

void xgi_hw_set_format(struct xgi_device *xgi, const struct drm_format_info *format,
		       unsigned int pitch)
{
	unsigned int offset = pitch / XGI_PITCH_ALIGN;
	u8 depth;

	switch (format->format) {
	case DRM_FORMAT_RGB565:
		depth = XGI_SR06_DEPTH_16;
		break;
	case DRM_FORMAT_XRGB8888:
	default:
		depth = XGI_SR06_DEPTH_32;
		break;
	}

	xgi_sr_update(xgi, XGI_SR06,
		      XGI_SR06_INTERLACE | XGI_SR06_DEPTH_MASK | XGI_SR06_ENHANCED,
		      depth | XGI_SR06_ENHANCED);

	xgi_cr_write(xgi, VGA_CRTC_OFFSET, offset);
	xgi_sr_update(xgi, XGI_SR0E, XGI_SR0E_PITCH_11_8,
		      xgi_bits(XGI_SR0E_PITCH_11_8, offset, 11, 8));
	xgi_sr_write(xgi, XGI_SR10, DIV_ROUND_UP(pitch, XGI_LINE_WIDTH_UNIT) + 1);
}

/* Off also stops both sync signals, which is what sends an analog monitor to sleep. */
void xgi_hw_enable_display(struct xgi_device *xgi, bool enable)
{
	if (enable) {
		xgi_sr_update(xgi, XGI_SR07, XGI_SR07_DAC_POWER_SAVING, 0);
		xgi_sr_update(xgi, XGI_SR1F, XGI_SR1F_DPMS_OFF, 0);
		xgi_sr_update(xgi, VGA_SEQ_CLOCK_MODE, VGA_SR01_SCREEN_OFF, 0);
		xgi_cr_update(xgi, XGI_CRB4, XGI_CRB4_DVO_ENABLE, XGI_CRB4_DVO_ENABLE);
	} else {
		xgi_cr_update(xgi, XGI_CRB4, XGI_CRB4_DVO_ENABLE, 0);
		xgi_sr_update(xgi, VGA_SEQ_CLOCK_MODE, VGA_SR01_SCREEN_OFF, VGA_SR01_SCREEN_OFF);
		xgi_sr_update(xgi, XGI_SR1F, XGI_SR1F_DPMS_OFF, XGI_SR1F_DPMS_OFF);
		xgi_sr_update(xgi, XGI_SR07, XGI_SR07_DAC_POWER_SAVING,
			      XGI_SR07_DAC_POWER_SAVING);
	}
}

void xgi_hw_set_lut_entry(struct xgi_device *xgi, u8 index, u8 red, u8 green, u8 blue)
{
	xgi_io_write8(xgi, VGA_PEL_IW, index);
	xgi_io_write8(xgi, VGA_PEL_D, red);
	xgi_io_write8(xgi, VGA_PEL_D, green);
	xgi_io_write8(xgi, VGA_PEL_D, blue);
}
