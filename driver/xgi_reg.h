/* SPDX-License-Identifier: GPL-2.0-only */

#ifndef __XGI_REG_H__
#define __XGI_REG_H__

#include <linux/bitfield.h>
#include <linux/bits.h>

/* The MMIO BAR has the VGA ports 0x3c0 to 0x3df as well, at this offset plus the port number. */
#define XGI_MMIO_VGA_PORTS	0xb000	/* where port 0 would be; not in the databook */
#define XGI_VGA_PORT_FIRST	0x3c0
#define XGI_VGA_PORT_LAST	0x3df

/* Fields of the standard VGA registers that <video/vga.h> has no names for */

#define XGI_MISC_HSYNC_NEG		BIT(6)
#define XGI_MISC_VSYNC_NEG		BIT(7)

#define XGI_SR00_NO_RESET		GENMASK(1, 0)

#define XGI_GR06_MAP_A0000_64K		FIELD_PREP_CONST(GENMASK(3, 2), 1)
#define XGI_GR07_ALL_PLANES		GENMASK(3, 0)

#define XGI_AR10_GRAPHICS		BIT(0)

#define XGI_CR03_HBE_4_0		GENMASK(4, 0)
#define XGI_CR03_VRETRACE_ACCESS	BIT(7)
#define XGI_CR05_HRE_4_0		GENMASK(4, 0)
#define XGI_CR05_HBE_5			BIT(7)
#define XGI_CR07_VT_8			BIT(0)
#define XGI_CR07_VDE_8			BIT(1)
#define XGI_CR07_VRS_8			BIT(2)
#define XGI_CR07_VBS_8			BIT(3)
#define XGI_CR07_LC_8			BIT(4)
#define XGI_CR07_VT_9			BIT(5)
#define XGI_CR07_VDE_9			BIT(6)
#define XGI_CR07_VRS_9			BIT(7)
#define XGI_CR09_VBS_9			BIT(5)
#define XGI_CR09_LC_9			BIT(6)
#define XGI_CR11_VRE_3_0		GENMASK(3, 0)
#define XGI_CR14_DOUBLEWORD		BIT(6)
#define XGI_CR17_MAP13			BIT(0)
#define XGI_CR17_MAP14			BIT(1)
#define XGI_CR17_ADDRESS_WRAP		BIT(5)

/* Sequencer registers. The names in the comments are from XGI's databook of the Volari Z9M. */
#define XGI_SR05			0x05	/* extended password/identification */
#define XGI_SR05_UNLOCK			0x86
#define XGI_SR05_LOCKED			0x21	/* read back while locked */
#define XGI_SR05_UNLOCKED		0xa1	/* read back while unlocked */

#define XGI_SR06			0x06	/* extended graphics mode */
#define XGI_SR06_ENHANCED		BIT(1)
#define XGI_SR06_DEPTH_MASK		GENMASK(4, 2)
#define XGI_SR06_DEPTH_16		FIELD_PREP_CONST(XGI_SR06_DEPTH_MASK, 2)
#define XGI_SR06_DEPTH_32		FIELD_PREP_CONST(XGI_SR06_DEPTH_MASK, 4)
#define XGI_SR06_INTERLACE		BIT(5)
#define XGI_SR06_FP_DITHER		BIT(6)
#define XGI_SR06_FP_SINGLE_24		BIT(7)	/* clear: 2x 12 bit, DDR */

#define XGI_SR07			0x07	/* RAMDAC control */
#define XGI_SR07_DAC_SPEED_MASK		GENMASK(1, 0)	/* 0: fastest, sharpest */
#define XGI_SR07_GAMMA			BIT(2)	/* pixels pass the 8-bit LUT */
#define XGI_SR07_DAC_POWER_SAVING	BIT(5)	/* no analog picture if set */
#define XGI_SR07_DEFAULT		0x18	/* value of XGI's drivers */

/* Scan-out FIFO thresholds. With automatic detection on, SR08 reads what the chip picked. */
#define XGI_SR08			0x08	/* CRT threshold I */
#define XGI_SR08_THRESHOLD_DEFAULT	0x34
#define XGI_SR09			0x09	/* CRT threshold II */
#define XGI_SR09_THRESHOLD_MASK		GENMASK(5, 0)
#define XGI_SR09_THRESHOLD_DEFAULT	0x30
#define XGI_SR09_FP_18BIT		BIT(6)
#define XGI_SR09_FP_ENABLE		BIT(7)

#define XGI_SR0A			0x0a	/* extended vertical overflow */
#define XGI_SR0A_VT_10			BIT(0)
#define XGI_SR0A_VDE_10			BIT(1)
#define XGI_SR0A_VBS_10			BIT(2)
#define XGI_SR0A_VRS_10			BIT(3)
#define XGI_SR0A_VBE_8			BIT(4)
#define XGI_SR0A_VRE_4			BIT(5)
#define XGI_SR0B			0x0b	/* extended horizontal overflow I */
#define XGI_SR0B_HT_9_8			GENMASK(1, 0)
#define XGI_SR0B_HDE_9_8		GENMASK(3, 2)
#define XGI_SR0B_HBS_9_8		GENMASK(5, 4)
#define XGI_SR0B_HRS_9_8		GENMASK(7, 6)
#define XGI_SR0C			0x0c	/* extended horizontal overflow II */
#define XGI_SR0C_HBE_7_6		GENMASK(1, 0)
#define XGI_SR0C_HRE_5			BIT(2)
#define XGI_SR0D			0x0d	/* extended CRT starting address */
#define XGI_SR0E			0x0e	/* extended CRT pitch */
#define XGI_SR0E_PITCH_11_8		GENMASK(3, 0)
#define XGI_SR0E_SKEW_MASK		GENMASK(7, 5)	/* shifts the analog picture */
#define XGI_SR0E_SKEW_DEFAULT		3	/* value of XGI's drivers */
#define XGI_SR0F			0x0f	/* CRT misc. control */
#define XGI_SR0F_LINE_COMPARE_OFF	BIT(3)
#define XGI_SR0F_BIT6			BIT(6)	/* XGI's drivers clear it */
#define XGI_SR10			0x10	/* display line width, in 64 bytes, plus one */
#define XGI_SR11			0x11	/* DDC */
#define XGI_SR11_DDC_CLOCK		BIT(0)
#define XGI_SR11_DDC_DATA		BIT(1)

/* SR13 as XGI's values fit it: row address bits in 3:2, column address bits in 6:4 */
#define XGI_SR13			0x13	/* DRAM configuration setting */
#define XGI_SR13_BIT0			BIT(0)	/* set in all of XGI's values */
#define XGI_SR13_ROWS_MASK		GENMASK(3, 2)	/* minus 11 */
#define XGI_SR13_COLUMNS_MASK		GENMASK(6, 4)	/* minus 6 */
#define XGI_SR13_DUAL_RANK		BIT(7)
#define XGI_SR13_GEOMETRY_MASK		GENMASK(6, 0)	/* all but the rank */
#define XGI_SR14			0x14	/* DRAM sizing */
#define XGI_SR14_BUS_16BIT		BIT(0)	/* one channel, 16 data lines */
#define XGI_SR14_SIZE_MASK		GENMASK(7, 4)	/* log2(megabytes) */
#define XGI_SR15			0x15	/* DRAM state machine control */

/* Mode-register commands: address in SR18 and SR19, sent when XGI_SR16_SEND goes from 0 to 1 */
#define XGI_SR16			0x16
#define XGI_SR16_SEND			BIT(7)
#define XGI_SR16_WITH_EMRS		0x20	/* XGI's bits for an EMRS command */
#define XGI_SR16_WITH_MRS_2		0x03	/* and for the second MRS command */
#define XGI_SR17			0x17	/* DRAM I/O pads setting I */
#define XGI_SR18			0x18	/* address lines A7 to A0 */
#define XGI_SR19			0x19
#define XGI_SR19_ADDRESS_12_8		GENMASK(4, 0)
#define XGI_SR19_BANK_MASK		GENMASK(7, 6)
#define XGI_SR1A			0x1a	/* DRAM clock delay compensation I */
#define XGI_SR1B			0x1b	/* DRAM refresh control */
#define XGI_SR1B_OFF			0x00
#define XGI_SR1B_RUN			0x03	/* value of XGI's drivers */
#define XGI_SR1B_START			0x04	/* during the start-up of the memory */
#define XGI_SR1B_REFRESH_MASK		GENMASK(2, 0)
#define XGI_SR1C			0x1c	/* DRAM I/O pads setting II */
#define XGI_SR1E			0x1e	/* module enable */
#define XGI_SR1E_FP_BLANK_NEG		BIT(0)
#define XGI_SR1F			0x1f	/* power management */
#define XGI_SR1F_DPMS_STANDBY		BIT(6)
#define XGI_SR1F_DPMS_SUSPEND		BIT(7)
#define XGI_SR1F_DPMS_OFF		(XGI_SR1F_DPMS_SUSPEND | XGI_SR1F_DPMS_STANDBY)

#define XGI_SR20			0x20	/* PCI address decoder setting */
#define XGI_SR20_LINEAR			(BIT(7) | BIT(5))	/* bit 7 opens the memory BAR */
#define XGI_SR21			0x21	/* PCI state machine setting */
#define XGI_SR21_READ_CACHE		BIT(5)
#define XGI_SR21_BIT6			BIT(6)	/* XGI's drivers clear it */
#define XGI_SR21_BIT7			BIT(7)	/* XGI's drivers set it */
#define XGI_SR21_DEFAULT		0xa3	/* value of XGI's drivers */
#define XGI_SR22			0x22	/* PCI controller timing */
#define XGI_SR22_DEFAULT		0xfa	/* value of XGI's drivers */
#define XGI_SR23			0x23	/* PCI timer I */
#define XGI_SR24			0x24	/* PCI timer II */
#define XGI_SR25			0x25
#define XGI_SR27			0x27	/* Turbo Queue control */

/* Synthesizers for the memory clock (SR28 to SR2A) and the pixel clock (SR2B to SR2D) */
#define XGI_SR28			0x28
#define XGI_SR29			0x29
#define XGI_SR2A			0x2a
#define XGI_SR2B			0x2b
#define XGI_SR2C			0x2c
#define XGI_SR2D			0x2d
#define XGI_CLK1_NUMERATOR_MASK		GENMASK(6, 0)	/* minus one */
#define XGI_CLK1_DIVIDER_X2		BIT(7)
#define XGI_CLK2_DENOMINATOR_MASK	GENMASK(4, 0)	/* minus one */
#define XGI_CLK2_POST_SCALER_MASK	GENMASK(6, 5)	/* minus one */
#define XGI_CLK2_POST_SCALER(n)		FIELD_PREP_CONST(XGI_CLK2_POST_SCALER_MASK, (n) - 1)
#define XGI_CLK2_POST_SCALER_X2		BIT(7)
#define XGI_CLK3_DEFAULT		0x01	/* reset value, kept by XGI's drivers */

/* Sync signals of the digital video port */
#define XGI_SR2E			0x2e	/* HRS, bits 7:0 */
#define XGI_SR2F			0x2f
#define XGI_SR2F_HRS_9_8		GENMASK(1, 0)
#define XGI_SR2F_HRE_5_0		GENMASK(7, 2)
#define XGI_SR30			0x30
#define XGI_SR30_BITS_4_2		GENMASK(4, 2)	/* XGI's drivers clear them */
#define XGI_SR30_FP_HSYNC_NEG		BIT(5)
#define XGI_SR31			0x31	/* extended clock generator misc. */
#define XGI_SR31_DCLK_SOURCE_MASK	GENMASK(5, 4)	/* 0: the synthesizer */
#define XGI_SR32			0x32	/* extended clock source selection */
#define XGI_SR32_2_PIXEL_MODE		BIT(2)	/* no picture if set */
#define XGI_SR32_DCLK_200MHZ		BIT(3)	/* pixel clocks from 200 MHz */
#define XGI_SR33			0x33
#define XGI_SR34			0x34	/* VRS, bits 7:0 */
#define XGI_SR35			0x35
#define XGI_SR35_VRS_10_8		GENMASK(2, 0)
#define XGI_SR35_FP_VSYNC_NEG		BIT(7)
#define XGI_SR36			0x36
#define XGI_SR3B			0x3b	/* bonding option read back */
#define XGI_SR3B_MAA11			BIT(3)	/* straps on two memory address pins: */
#define XGI_SR3B_MAA15			BIT(7)	/* exactly one set means DDR memory */
#define XGI_SR3D			0x3d	/* testing enabling */
#define XGI_SR3D_AUTO_THRESHOLD		BIT(0)
#define XGI_SR3F			0x3f
#define XGI_SR3F_VRE_5_0		GENMASK(7, 2)
#define XGI_SR40			0x40
#define XGI_SR40_DAC_SPEED_MASK		GENMASK(1, 0)	/* 0: fastest */
#define XGI_SR41			0x41

/* CRT controller registers. XGI's software keeps its state in the scratch ones from CR30 on. */
#define XGI_CR19			0x19	/* interlace: vsync of the second field */
#define XGI_CR2E			0x2e
#define XGI_CR2F			0x2f
#define XGI_CR37			0x37	/* scratch: flat-panel interface */
#define XGI_CR37_FP_MASK		GENMASK(1, 0)	/* 0: 2x 12 bit, DDR */
#define XGI_CR37_FP_18BIT		BIT(0)
#define XGI_CR37_FP_SINGLE_24		BIT(1)
#define XGI_CR38			0x38	/* scratch: flat-panel type */
#define XGI_CR38_FP_MASK		GENMASK(7, 5)
#define XGI_CR38_FP_TMDS		0xa0
#define XGI_CR38_FP_LVDS		0xc0
#define XGI_CR46			0x46	/* DVO clock delay */
#define XGI_CR46_DUAL_12		0x13
#define XGI_CR47			0x47
#define XGI_CR48			0x48	/* GPIO data */
#define XGI_CR4A			0x4a	/* GPIO direction: set bits are inputs */
#define XGI_GPIO_A			BIT(0)	/* in CR48 and CR4A */
#define XGI_GPIO_B			BIT(1)
#define XGI_GPIO_C			BIT(2)
#define XGI_CR51			0x51
#define XGI_CR51_BIT4			BIT(4)	/* XGI's drivers set it */
#define XGI_CR52			0x52
#define XGI_CR52_DEFAULT		0x2c	/* reset value, kept by XGI's X driver */

/* DRAM controller. Most of it is only known as an index with a value in XGI's tables. */
#define XGI_CR41			0x41
#define XGI_CR45			0x45
#define XGI_CR59			0x59
#define XGI_CR68			0x68
#define XGI_CR69			0x69
#define XGI_CR6A			0x6a
#define XGI_CR6B			0x6b	/* DQS fine delay */
#define XGI_CR6B_DELAY_MASK		GENMASK(3, 2)
#define XGI_CR6B_SELECT_MASK		GENMASK(5, 4)
#define XGI_CR6D			0x6d
#define XGI_CR6E			0x6e	/* DQM fine delay */
#define XGI_CR6E_CHANNEL_MASK		GENMASK(1, 0)	/* selects what CR6F addresses */
#define XGI_CR6E_SELECT_MASK		GENMASK(5, 4)
#define XGI_CR6F			0x6f
#define XGI_CR6F_SELECT_MASK		GENMASK(4, 3)
#define XGI_CR79			0x79
#define XGI_CR7C			0x7c
#define XGI_CR80			0x80
#define XGI_CR81			0x81
#define XGI_CR82			0x82
#define XGI_CR82_STEPPING		0x77	/* while CR85 and CR86 are set */
#define XGI_CR83			0x83
#define XGI_CR85			0x85
#define XGI_CR85_DEFAULT		0x88	/* value of XGI's drivers */
#define XGI_CR86			0x86
#define XGI_CR86_DEFAULT		0x88	/* value of XGI's drivers */
#define XGI_CR87			0x87
#define XGI_CR89			0x89	/* terminator type */
#define XGI_CR89_SELECT_MASK		GENMASK(5, 4)
#define XGI_CR89_BIT7			BIT(7)	/* XGI's drivers set it */
#define XGI_CR89_DEFAULT		0xc0	/* value of XGI's X driver */
#define XGI_CR8A			0x8a
#define XGI_CR8B			0x8b
#define XGI_CR8C			0x8c
#define XGI_CR8C_DEFAULT		0x87	/* value of XGI's drivers */
#define XGI_CR8F			0x8f
#define XGI_CR90			0x90
#define XGI_CR91			0x91
#define XGI_CR92			0x92
#define XGI_CR93			0x93
#define XGI_CR94			0x94
#define XGI_CR95			0x95
#define XGI_CR96			0x96
#define XGI_CR97			0x97	/* DRAM clocking */
#define XGI_CR97_DDR2			0xc1	/* "double frequency" */
#define XGI_CR98			0x98
#define XGI_CR99			0x99
#define XGI_CR9A			0x9a
#define XGI_CRB0			0xb0
#define XGI_CRB0_DDR2_DUAL_FREQUENCY	BIT(7)
#define XGI_CRC3			0xc3
#define XGI_CRC4			0xc4
#define XGI_CRC5			0xc5
#define XGI_CRCF			0xcf
#define XGI_CRB4			0xb4	/* digital output control */
#define XGI_CRB4_BIT1			BIT(1)	/* XGI sets it together with bit 2 */
#define XGI_CRB4_FP_POWER		BIT(2)	/* no picture on the digital port if clear */
#define XGI_CRB4_DVO_ENABLE		(XGI_CRB4_FP_POWER | XGI_CRB4_BIT1)

#endif
