#ifndef SPECTER_F469_SDRAM_LAYOUT_H
#define SPECTER_F469_SDRAM_LAYOUT_H

/* Keep these regions shared between the display, Liquid proof workspace and
 * the RAM block device. Addresses are fixed to preserve the existing layout. */
#define F469_LCD_WIDTH          480u
#define F469_LCD_HEIGHT         800u
#define F469_LCD_PIXEL_BYTES    4u
#define F469_LCD_DRAW_ROWS      30u
#define F469_LCD_FRAME_BYTES    (F469_LCD_WIDTH * F469_LCD_HEIGHT * F469_LCD_PIXEL_BYTES)
#define F469_LCD_DRAW_BYTES     (F469_LCD_WIDTH * F469_LCD_DRAW_ROWS * F469_LCD_PIXEL_BYTES)

#define F469_SDRAM_BASE         0xC0000000u
#define F469_SDRAM_END          0xC1000000u
#define F469_SDRAM_FRAME_A      F469_SDRAM_BASE
#define F469_SDRAM_FRAME_B      (F469_SDRAM_FRAME_A + F469_LCD_FRAME_BYTES)
#define F469_SDRAM_PROOF_START  (F469_SDRAM_FRAME_B + F469_LCD_FRAME_BYTES)
#define F469_SDRAM_PROOF_SIZE   0x100000u
#define F469_SDRAM_DRAW_START   (F469_SDRAM_PROOF_START + F469_SDRAM_PROOF_SIZE)
#define F469_SDRAM_RAMDISK_START 0xC03FC800u

#if F469_SDRAM_DRAW_START + F469_LCD_DRAW_BYTES > F469_SDRAM_RAMDISK_START
#error "F469 draw buffer overlaps the SDRAM ramdisk"
#endif
#if F469_SDRAM_RAMDISK_START >= F469_SDRAM_END || F469_SDRAM_RAMDISK_START % 512u != 0
#error "Invalid F469 SDRAM ramdisk bounds"
#endif
#if F469_SDRAM_FRAME_A % 4u || F469_SDRAM_FRAME_B % 4u || F469_SDRAM_DRAW_START % 4u
#error "F469 DMA2D buffers must be word aligned"
#endif

#endif
