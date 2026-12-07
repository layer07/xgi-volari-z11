// SPDX-License-Identifier: GPL-2.0-only

#include <linux/array_size.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/bits.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/io.h>
#include <linux/log2.h>
#include <linux/sizes.h>
#include <linux/types.h>

#include <asm/barrier.h>

#include <drm/drm_fourcc.h>
#include <drm/drm_modes.h>
#include <drm/drm_print.h>

#include "xgi_drv.h"

/* A value for a sequencer or a CRT controller register */
struct xgi_reg_value {
	u16 port;
	u8 index;
	u8 val;
};

#define XGI_SR(index, val)	{ VGA_SEQ_I, index, val }
#define XGI_CR(index, val)	{ VGA_CRT_IC, index, val }

/* VESA DMT 640x480 @ 60 Hz. The DRAM only responds once a mode is set. */
static const struct drm_display_mode xgi_post_mode = {
	DRM_MODE("640x480", DRM_MODE_TYPE_DRIVER, 25175, 640, 656,
		 752, 800, 0, 480, 490, 492, 525, 0,
		 DRM_MODE_FLAG_NHSYNC | DRM_MODE_FLAG_NVSYNC)
};

/* Memory clock: 14.318 MHz * 26 / 3 = 124 MHz */
#define XGI_MCLK_NUMERATOR	26
#define XGI_MCLK_DENOMINATOR	3

/* DDR2 mode registers, from JEDEC JESD79-2. The bank address selects the register. */
#define XGI_DDR2_MRS			0
#define XGI_DDR2_EMRS1			1
#define XGI_DDR2_EMRS2			2
#define XGI_DDR2_EMRS3			3

#define XGI_DDR2_MRS_BURST_LENGTH_4	FIELD_PREP_CONST(GENMASK(2, 0), 2)
#define XGI_DDR2_MRS_CAS_LATENCY_4	FIELD_PREP_CONST(GENMASK(6, 4), 4)
#define XGI_DDR2_MRS_WRITE_RECOVERY(n)	FIELD_PREP_CONST(GENMASK(11, 9), (n) - 1)
#define XGI_DDR2_EMRS1_OCD(n)		FIELD_PREP_CONST(GENMASK(9, 7), n)
#define XGI_DDR2_EMRS1_DQS_N_DISABLE	BIT(10)

/* In XGI's driver, straps up to 2 mean LVDS, and a GPIO value up to 2 is the type itself. */
#define XGI_GPIO_STRAPS_LVDS_MAX	2
#define XGI_GPIO_FP_TYPE_MAX		2

/* The memory is 16 bits wide and has four banks. */
#define XGI_DRAM_BANK_BITS	2
#define XGI_DRAM_WORD_SHIFT	1

/* XGI's DRAM geometries up to XGI_VRAM_SIZE_MAX, largest first. The HP t5325 has 13 x 10. */
static const struct {
	u8 rows;
	u8 columns;
} xgi_dram_geometries[] = {
	{ 12, 11 },
	{ 13, 10 },
	{ 14,  9 },
	{ 11, 11 },
	{ 12, 10 },
	{ 13,  9 },
	{ 11, 10 },
	{ 12,  9 },
	{ 11,  9 },
};

/* XGI's values for the extended registers outside of the DRAM controller, in its order */
static const struct xgi_reg_value xgi_post_default_regs[] = {
	XGI_SR(XGI_SR07, XGI_SR07_DEFAULT),
	XGI_SR(XGI_SR40, 0x04),
	XGI_SR(XGI_SR41, 0x00),
	XGI_SR(XGI_SR11, 0x0f),
	XGI_SR(XGI_SR1F, 0x00),
	XGI_SR(XGI_SR20, XGI_SR20_LINEAR),
	XGI_SR(XGI_SR36, 0x30),
	XGI_SR(XGI_SR23, 0xf6),
	XGI_SR(XGI_SR24, 0x0d),
	XGI_SR(XGI_SR25, 0x00),
	XGI_SR(XGI_SR27, 0x1f),
	XGI_SR(XGI_SR31, 0xc0),
	XGI_SR(XGI_SR32, 0x11),
	XGI_SR(XGI_SR33, 0x00),
};

/* XGI's values for the DRAM controller with DDR2 memory at 124 MHz, in its order, in four runs */
static const struct xgi_reg_value xgi_post_dram_regs_1[] = {
	XGI_CR(XGI_CR6D, 0xff),
	XGI_CR(XGI_CR68, 0x90),
	XGI_CR(XGI_CR69, 0x67),
	XGI_CR(XGI_CR6A, 0x77),
};

static const struct xgi_reg_value xgi_post_dram_regs_2[] = {
	XGI_CR(XGI_CR80, 0x55),
	XGI_CR(XGI_CR81, 0x00),
};

static const struct xgi_reg_value xgi_post_dram_regs_3[] = {
	XGI_CR(XGI_CR45, 0x03),
	XGI_CR(XGI_CR99, 0x01),
	XGI_CR(XGI_CR41, 0x40),
	XGI_CR(XGI_CR8F, 0x0c),
	XGI_CR(XGI_CR90, 0x32),
	XGI_CR(XGI_CR91, 0x33),
	XGI_CR(XGI_CR92, 0x07),
	XGI_CR(XGI_CR93, 0x63),
	XGI_CR(XGI_CR94, 0x14),
	XGI_CR(XGI_CR95, 0x0b),
	XGI_CR(XGI_CR96, 0x22),
	XGI_CR(XGI_CRC3, 0xf0),
	XGI_CR(XGI_CRC4, 0x00),
	XGI_CR(XGI_CRC5, 0x00),
	XGI_CR(XGI_CR8A, 0x40),
	XGI_CR(XGI_CR8B, 0x40),
	XGI_CR(XGI_CR59, 0xf5),
	XGI_CR(XGI_CR83, 0x09),
	XGI_CR(XGI_CR87, 0x00),
	XGI_CR(XGI_CRCF, 0x13),
	XGI_SR(XGI_SR17, 0x02),	/* DDR2 */
	XGI_SR(XGI_SR1A, 0x87),
	XGI_CR(XGI_CRB0, XGI_CRB0_DDR2_DUAL_FREQUENCY),
};

static const struct xgi_reg_value xgi_post_dram_regs_4[] = {
	XGI_CR(XGI_CR82, 0xcc),
	XGI_CR(XGI_CR98, 0x01),
	XGI_CR(XGI_CR9A, 0x02),
};

/* The straps on SR3B tell DDR from DDR2 memory. */
static bool xgi_post_has_ddr2(struct xgi_device *xgi)
{
	u8 straps = xgi_sr_read(xgi, XGI_SR3B) & (XGI_SR3B_MAA15 | XGI_SR3B_MAA11);

	return straps != XGI_SR3B_MAA15 && straps != XGI_SR3B_MAA11;
}

/* Stores the interface type from the GPIO straps in CR37 and CR38, where XGI's software has it. */
static int xgi_post_sense_outputs(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	u8 cr4a, straps, gpio, fp;

	cr4a = xgi_cr_read(xgi, XGI_CR4A);
	xgi_cr_update(xgi, XGI_CR4A, XGI_GPIO_C | XGI_GPIO_B | XGI_GPIO_A,
		      XGI_GPIO_C | XGI_GPIO_B | XGI_GPIO_A);
	straps = xgi_cr_read(xgi, XGI_CR48) & (XGI_GPIO_C | XGI_GPIO_B | XGI_GPIO_A);
	xgi_cr_write(xgi, XGI_CR4A, cr4a);

	if (straps <= XGI_GPIO_STRAPS_LVDS_MAX) {
		drm_err(dev, "LVDS panels are not supported\n");
		return -ENODEV;
	}
	xgi_cr_update(xgi, XGI_CR38, XGI_CR38_FP_MASK, XGI_CR38_FP_TMDS);

	/* As in XGI's driver: only two pins become inputs, but the whole register is compared. */
	cr4a = xgi_cr_read(xgi, XGI_CR4A);
	xgi_cr_update(xgi, XGI_CR4A, XGI_GPIO_B | XGI_GPIO_A, XGI_GPIO_B | XGI_GPIO_A);
	gpio = xgi_cr_read(xgi, XGI_CR48);
	xgi_cr_write(xgi, XGI_CR4A, cr4a);

	if (gpio > XGI_GPIO_FP_TYPE_MAX)
		fp = (gpio & XGI_GPIO_C ? XGI_CR37_FP_SINGLE_24 : 0) |
		     (gpio & XGI_GPIO_A ? 0 : XGI_CR37_FP_18BIT);
	else
		fp = gpio;
	fp &= XGI_CR37_FP_MASK;
	xgi_cr_update(xgi, XGI_CR37, XGI_CR37_FP_MASK, fp);

	drm_dbg(dev, "GPIO straps 0x%02x, interface type %u\n", straps, fp);

	return 0;
}

static void xgi_post_write_regs(struct xgi_device *xgi, const struct xgi_reg_value *regs,
				unsigned int num_regs)
{
	unsigned int i;

	for (i = 0; i < num_regs; i++)
		xgi_set_index_reg(xgi, regs[i].port, regs[i].index, regs[i].val);
}

static void xgi_post_set_default_regs(struct xgi_device *xgi, bool keep_dram)
{
	unsigned int i;

	for (i = XGI_SR06; i <= XGI_SR1F; i++) {
		if (keep_dram && i >= XGI_SR13 && i <= XGI_SR1C)
			continue;
		/* A 0 in SR11 would pull both DDC lines low. */
		if (i == XGI_SR11)
			continue;
		xgi_sr_write(xgi, i, 0x00);
	}
	for (i = XGI_SR21; i <= XGI_SR27; i++)
		xgi_sr_write(xgi, i, 0x00);
	for (i = XGI_SR31; i <= XGI_SR3B; i++)
		xgi_sr_write(xgi, i, 0x00);

	if (!keep_dram) {
		for (i = XGI_CR79; i <= XGI_CR7C; i++)
			xgi_cr_write(xgi, i, 0x00);
		xgi_cr_write(xgi, XGI_CR97, XGI_CR97_DDR2);
	}

	xgi_post_write_regs(xgi, xgi_post_default_regs, ARRAY_SIZE(xgi_post_default_regs));
}

/* Sets @val for each signal group. XGI's driver reads back after each write. */
static void xgi_post_set_dram_groups(struct xgi_device *xgi, u8 index, u8 select_mask, u8 val)
{
	unsigned int i;

	for (i = 0; i <= select_mask >> __ffs(select_mask); i++) {
		xgi_cr_write(xgi, index, field_prep(select_mask, i) | val);
		xgi_cr_read(xgi, index);
	}
}

/* XGI's driver steps CR85 and CR86 to their values, with a read as "idle" in between. */
static void xgi_post_step_dram_reg(struct xgi_device *xgi, u8 index, u8 val)
{
	static const u8 steps[] = { 0x00, 0x88 };	/* as in XGI's driver */
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(steps); i++) {
		xgi_cr_write(xgi, index, steps[i]);
		xgi_cr_read(xgi, index);
	}
	xgi_cr_write(xgi, index, val);
}

/* Puts @val for the mode register @reg on the address lines of the memory */
static void xgi_post_set_ddr2_address(struct xgi_device *xgi, unsigned int reg, unsigned int val)
{
	xgi_sr_write(xgi, XGI_SR18, FIELD_GET(GENMASK(7, 0), val));
	xgi_sr_write(xgi, XGI_SR19, FIELD_PREP(XGI_SR19_BANK_MASK, reg) |
				    FIELD_PREP(XGI_SR19_ADDRESS_12_8,
					       FIELD_GET(GENMASK(12, 8), val)));
}

/* @sr16: the bits that XGI's driver sets in SR16 for the command, next to XGI_SR16_SEND */
static void xgi_post_load_ddr2_reg(struct xgi_device *xgi, unsigned int reg, unsigned int val,
				   u8 sr16)
{
	xgi_post_set_ddr2_address(xgi, reg, val);
	xgi_sr_write(xgi, XGI_SR16, sr16);
	fsleep(30);
	xgi_sr_write(xgi, XGI_SR16, XGI_SR16_SEND | sr16);
	fsleep(15);
}

/* XGI's sequence, not the one of JESD79-2: no DLL reset, and an OCD code of its own. */
static void xgi_post_start_ddr2(struct xgi_device *xgi)
{
	const unsigned int mrs = XGI_DDR2_MRS_BURST_LENGTH_4 | XGI_DDR2_MRS_CAS_LATENCY_4;

	xgi_sr_write(xgi, XGI_SR28, FIELD_PREP_CONST(XGI_CLK1_NUMERATOR_MASK,
						     XGI_MCLK_NUMERATOR - 1));
	xgi_sr_write(xgi, XGI_SR29, FIELD_PREP_CONST(XGI_CLK2_DENOMINATOR_MASK,
						     XGI_MCLK_DENOMINATOR - 1) |
				    XGI_CLK2_POST_SCALER(1));
	xgi_sr_write(xgi, XGI_SR2A, XGI_CLK3_DEFAULT);

	xgi_cr_write(xgi, XGI_CR97, XGI_CR97_DDR2);
	fsleep(200);

	xgi_post_load_ddr2_reg(xgi, XGI_DDR2_EMRS2, 0, XGI_SR16_WITH_EMRS);
	xgi_post_load_ddr2_reg(xgi, XGI_DDR2_EMRS3, 0, XGI_SR16_WITH_EMRS);
	xgi_post_load_ddr2_reg(xgi, XGI_DDR2_EMRS1, 0, XGI_SR16_WITH_EMRS);

	/* XGI's driver sends this command with its own timing and writes the 0 twice. */
	xgi_post_set_ddr2_address(xgi, XGI_DDR2_MRS, mrs | XGI_DDR2_MRS_WRITE_RECOVERY(6));
	xgi_sr_write(xgi, XGI_SR16, 0x00);
	fsleep(30);
	xgi_sr_write(xgi, XGI_SR16, 0x00);
	xgi_sr_write(xgi, XGI_SR16, XGI_SR16_SEND);

	xgi_sr_write(xgi, XGI_SR1B, XGI_SR1B_START);
	fsleep(60);
	xgi_sr_write(xgi, XGI_SR1B, XGI_SR1B_OFF);

	xgi_post_set_ddr2_address(xgi, XGI_DDR2_MRS, mrs | XGI_DDR2_MRS_WRITE_RECOVERY(5));
	xgi_sr_write(xgi, XGI_SR16, 0x00);
	fsleep(30);
	xgi_sr_write(xgi, XGI_SR16, XGI_SR16_SEND | XGI_SR16_WITH_MRS_2);
	fsleep(15);

	xgi_post_load_ddr2_reg(xgi, XGI_DDR2_EMRS1,
			       XGI_DDR2_EMRS1_DQS_N_DISABLE | XGI_DDR2_EMRS1_OCD(5),
			       XGI_SR16_WITH_EMRS);
	xgi_post_load_ddr2_reg(xgi, XGI_DDR2_EMRS1, 0, XGI_SR16_WITH_EMRS);

	xgi_sr_write(xgi, XGI_SR1B, XGI_SR1B_START);
	fsleep(200);
}

static void xgi_post_set_dram_regs(struct xgi_device *xgi)
{
	unsigned int i;

	xgi_post_write_regs(xgi, xgi_post_dram_regs_1, ARRAY_SIZE(xgi_post_dram_regs_1));

	/* XGI's code writes all groups. xgifb wrote four of each since its commit 0141bb2ed95d. */
	xgi_post_set_dram_groups(xgi, XGI_CR6B, XGI_CR6B_SELECT_MASK,
				 FIELD_PREP_CONST(XGI_CR6B_DELAY_MASK, 2));
	xgi_post_set_dram_groups(xgi, XGI_CR6E, XGI_CR6E_SELECT_MASK, 0);
	for (i = 0; i < 4; i++) {
		xgi_cr_update(xgi, XGI_CR6E, XGI_CR6E_CHANNEL_MASK, i);
		xgi_post_set_dram_groups(xgi, XGI_CR6F, XGI_CR6F_SELECT_MASK, 0);
	}

	xgi_post_write_regs(xgi, xgi_post_dram_regs_2, ARRAY_SIZE(xgi_post_dram_regs_2));

	/* XGI's code leaves 0xc0 here. xgifb wrote 0x80 since its commit 0141bb2ed95d. */
	xgi_post_set_dram_groups(xgi, XGI_CR89, XGI_CR89_SELECT_MASK, XGI_CR89_BIT7);
	xgi_cr_write(xgi, XGI_CR89, XGI_CR89_DEFAULT);

	xgi_post_write_regs(xgi, xgi_post_dram_regs_3, ARRAY_SIZE(xgi_post_dram_regs_3));

	xgi_cr_write(xgi, XGI_CR82, XGI_CR82_STEPPING);
	xgi_post_step_dram_reg(xgi, XGI_CR86, XGI_CR86_DEFAULT);
	xgi_cr_write(xgi, XGI_CR82, XGI_CR82_STEPPING);
	xgi_post_step_dram_reg(xgi, XGI_CR85, XGI_CR85_DEFAULT);

	xgi_post_write_regs(xgi, xgi_post_dram_regs_4, ARRAY_SIZE(xgi_post_dram_regs_4));

	xgi_post_start_ddr2(xgi);

	xgi_sr_write(xgi, XGI_SR1B, XGI_SR1B_RUN);
}

/* Memory smaller than @size mirrors the markers at the upper offsets onto the lower ones. */
static bool xgi_post_test_dram(void __iomem *vram, resource_size_t size)
{
	unsigned int i, last = ilog2(size) - 1;

	writel(0, vram);
	for (i = 5; i <= last; i++)
		writel(BIT(i), vram + BIT(i));

	/* The mapping is write-combining, so the writes may still be in the CPU. */
	wmb();
	fsleep(500);

	if (readl(vram))
		return false;
	for (i = 5; i <= last; i++) {
		if (readl(vram + BIT(i)) != BIT(i))
			return false;
	}

	return true;
}

static int xgi_post_size_dram(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	unsigned int i;

	xgi_sr_write(xgi, XGI_SR15, 0x00);	/* "noninterleaving" */
	xgi_sr_write(xgi, XGI_SR1C, 0x00);	/* "nontiling" */

	/* The size is only a start value, the loop sets it for each geometry. */
	xgi_sr_write(xgi, XGI_SR14, FIELD_PREP_CONST(XGI_SR14_SIZE_MASK, ilog2(32)) |
				    XGI_SR14_BUS_16BIT);

	for (i = 0; i < ARRAY_SIZE(xgi_dram_geometries); i++) {
		unsigned int rows = xgi_dram_geometries[i].rows;
		unsigned int columns = xgi_dram_geometries[i].columns;
		resource_size_t size = BIT(rows + columns + XGI_DRAM_BANK_BITS +
					   XGI_DRAM_WORD_SHIFT);

		if (size > xgi->vram_size)
			continue;

		xgi_sr_update(xgi, XGI_SR13, XGI_SR13_GEOMETRY_MASK,
			      FIELD_PREP(XGI_SR13_COLUMNS_MASK, columns - 6) |
			      FIELD_PREP(XGI_SR13_ROWS_MASK, rows - 11) | XGI_SR13_BIT0);
		fsleep(50);
		xgi_sr_update(xgi, XGI_SR14, XGI_SR14_SIZE_MASK,
			      FIELD_PREP(XGI_SR14_SIZE_MASK, ilog2(size >> 20)));
		fsleep(15);

		if (xgi_post_test_dram(xgi->vram, size)) {
			drm_dbg(dev, "DRAM with %u row and %u column address bits, %u MiB\n",
				rows, columns, (unsigned int)(size >> 20));
			return 0;
		}
	}

	/* Leave no size behind, so that xgi_post_is_needed() still sees a chip without memory. */
	xgi_sr_write(xgi, XGI_SR14, 0x00);

	return -ENODEV;
}

/* A chip in reset has no memory size and no refresh. Firmware sets both. */
bool xgi_post_is_needed(struct xgi_device *xgi)
{
	return !(xgi_sr_read(xgi, XGI_SR14) & XGI_SR14_SIZE_MASK) ||
	       !(xgi_sr_read(xgi, XGI_SR1B) & XGI_SR1B_REFRESH_MASK);
}

resource_size_t xgi_post_get_vram_size(struct xgi_device *xgi)
{
	unsigned int shift = FIELD_GET(XGI_SR14_SIZE_MASK, xgi_sr_read(xgi, XGI_SR14));

	/* The driver uses no more, and a larger shift doesn't fit 32 bits. */
	if (shift > ilog2(XGI_VRAM_SIZE_MAX / SZ_1M))
		return XGI_VRAM_SIZE_MAX;

	return (resource_size_t)SZ_1M << shift;
}

/* The sequence and its values come from XGIInitNew() in the former staging driver xgifb. */
int xgi_post(struct xgi_device *xgi)
{
	struct drm_device *dev = &xgi->dev;
	struct xgi_pll pll;
	int ret;

	xgi_io_write8(xgi, VGA_MIS_W, VGA_MIS_COLOR | VGA_MIS_ENB_MEM_ACCESS |
				      VGA_MIS_DCLK_28322_720 | VGA_MIS_SEL_HIGH_PAGE |
				      XGI_MISC_HSYNC_NEG);
	xgi_hw_unlock(xgi);

	if (!xgi_post_has_ddr2(xgi)) {
		drm_err(dev, "DDR video memory is not supported\n");
		return -ENODEV;
	}

	ret = xgi_post_sense_outputs(xgi);
	if (ret)
		return ret;

	xgi_post_set_default_regs(xgi, false);
	xgi_post_set_dram_regs(xgi);

	/* The memory doesn't respond until the chip displays a mode. */
	ret = xgi_pll_compute(xgi_post_mode.clock, &pll);
	if (ret)
		return ret;
	xgi_hw_set_mode(xgi, &xgi_post_mode, &pll);
	xgi_hw_set_format(xgi, drm_format_info(DRM_FORMAT_XRGB8888),
			  xgi_post_mode.hdisplay * 4);

	xgi_sr_update(xgi, XGI_SR21, XGI_SR21_READ_CACHE, 0);
	ret = xgi_post_size_dram(xgi);
	xgi_sr_update(xgi, XGI_SR21, XGI_SR21_READ_CACHE, XGI_SR21_READ_CACHE);
	if (ret) {
		drm_err(dev, "Video memory does not respond\n");
		return ret;
	}

	xgi_sr_write(xgi, XGI_SR22, XGI_SR22_DEFAULT);
	xgi_sr_write(xgi, XGI_SR21, XGI_SR21_DEFAULT);
	xgi_cr_write(xgi, XGI_CR8C, XGI_CR8C_DEFAULT);

	/* The mode was for the memory. Nobody has asked for a picture yet. */
	xgi_hw_enable_display(xgi, false);

	return 0;
}

/* Firmware set the memory up, so keep that. The rest gets the values of xgi_post(). */
void xgi_post_take_over(struct xgi_device *xgi)
{
	xgi_post_set_default_regs(xgi, true);

	xgi_sr_write(xgi, XGI_SR22, XGI_SR22_DEFAULT);
	xgi_sr_write(xgi, XGI_SR21, XGI_SR21_DEFAULT);

	xgi_hw_enable_display(xgi, false);
}
