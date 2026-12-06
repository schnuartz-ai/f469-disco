#include "lv_stm_hal.h"
#include "lv_conf.h"
#include "lvgl/src/lv_hal/lv_hal.h"
#include "stm32469i_discovery_lcd.h"
#include "stm32469i_discovery_ts.h"

static lv_disp_drv_t disp_drv;
static lv_disp_t * disp;

/* Layout shared with the SDRAM block device and the Liquid workspace. */
#include "sdram_layout.h"
#include "dirty_regions.h"
#define FRAME_A F469_SDRAM_FRAME_A
#define FRAME_B F469_SDRAM_FRAME_B
#if LV_COLOR_DEPTH != 32 || LV_HOR_RES_MAX != F469_LCD_WIDTH || LV_VER_RES_MAX != F469_LCD_HEIGHT
#error "The F469 double buffer requires a 480x800 ARGB8888 display"
#endif
typedef char f469_pixel_size_check[(sizeof(lv_color_t) == F469_LCD_PIXEL_BYTES) ? 1 : -1];
extern LTDC_HandleTypeDef hltdc_eval;
static uint32_t front_fb = FRAME_A;
static uint32_t back_fb = FRAME_B;
static f469_dirty_regions_t dirty;
static int display_fault;

/* Synchronize the spare buffer after each flip. LVGL v6 draws partial
 * rectangles, so both buffers must contain the same complete frame before
 * the next refresh. DMA2D runs synchronously and never writes to scanout. */
static int copy_front_to_back(void) {
    for (uint8_t i = 0; i < dirty.count; ++i) {
        f469_dirty_rect_t rect = dirty.rects[i];
        if (BSP_LCD_CopyFramebufferRect(front_fb, back_fb, rect.x1, rect.y1,
                rect.x2 - rect.x1 + 1, rect.y2 - rect.y1 + 1) != LCD_OK) {
            return 0;
        }
    }
    f469_dirty_reset(&dirty);
    return 1;
}

int tft_reset_buffers(void) {
    front_fb = FRAME_A;
    back_fb = FRAME_B;
    f469_dirty_full(&dirty);
    display_fault = !copy_front_to_back();
    return !display_fault;
}

int tft_healthy(void) { return !display_fault; }

int tft_present(void) {
    if(display_fault) return 0;
    if(!dirty.count) return 1;

    /* Program the shadow address, then request the hardware reload at the
     * next vertical blank. Poll the reload bit rather than enabling a new
     * IRQ; until it clears the old front buffer remains owned by LTDC. */
    if(HAL_LTDC_SetAddress_NoReload(&hltdc_eval, back_fb,
                                    LTDC_ACTIVE_LAYER_BACKGROUND) != HAL_OK) {
        display_fault = 1;
        return 0;
    }
    __DSB();
    hltdc_eval.Instance->SRCR = LTDC_SRCR_VBR;
    uint32_t started = HAL_GetTick();
    while(hltdc_eval.Instance->SRCR & LTDC_SRCR_VBR) {
        if((uint32_t)(HAL_GetTick() - started) >= 100) {
            /* Ownership is unknown after a timeout. Never write either buffer
             * again until the display is reinitialized. */
            display_fault = 1;
            return 0;
        }
    }
    uint32_t old_front = front_fb;
    front_fb = back_fb;
    back_fb = old_front;
    if(!copy_front_to_back()) display_fault = 1;
    return !display_fault;
}

/*These 3 functions are needed by LittlevGL*/
static void tft_flush(lv_disp_drv_t * drv, const lv_area_t * area, lv_color_t * color_p);
static void gpu_mem_blend(lv_disp_drv_t * drv, lv_color_t * dest, const lv_color_t * src, uint32_t length, lv_opa_t opa);
static void gpu_mem_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
        const lv_area_t * fill_area, lv_color_t color);

void tft_init(){
    BSP_LCD_Init();
    BSP_LCD_LayerDefaultInit(LTDC_ACTIVE_LAYER_BACKGROUND, LCD_FB_START_ADDRESS);
    BSP_LCD_SelectLayer(LTDC_ACTIVE_LAYER_BACKGROUND);
    BSP_LCD_Clear(0xFFFFFFFF);
    BSP_LCD_SetBackColor(0xFFFFFFFF);
    tft_reset_buffers();

    // Keep the LVGL draw buffer outside the MicroPython SRAM heap.
    static lv_color_t * const disp_buf1 = (lv_color_t *)F469_SDRAM_DRAW_START;
	static lv_disp_buf_t buf;
	lv_disp_buf_init(&buf, disp_buf1, NULL, F469_LCD_WIDTH * F469_LCD_DRAW_ROWS);
	lv_disp_drv_init(&disp_drv);


	disp_drv.buffer = &buf;
	disp_drv.flush_cb = tft_flush;
// #if TFT_USE_GPU != 0
  // DMA2D_Config();
  // disp_drv.gpu_blend_cb = gpu_mem_blend;
  // disp_drv.gpu_fill_cb = gpu_mem_fill;
// #endif
	disp = lv_disp_drv_register(&disp_drv);

}

static void tft_flush(lv_disp_drv_t * drv, const lv_area_t * area, lv_color_t * color_p){
#if LV_COLOR_DEPTH == 32
    if(display_fault || !area || !color_p ||
       !f469_dirty_valid(area->x1, area->y1, area->x2, area->y2)) {
        display_fault = 1;
        lv_disp_flush_ready(drv);
        return;
    }
    if(BSP_LCD_DrawBitmapRawTo(back_fb, area->x1, area->y1,
        area->x2 - area->x1 + 1, area->y2 - area->y1 + 1,
        LV_COLOR_DEPTH, color_p) != LCD_OK) {
        display_fault = 1;
    } else if (!f469_dirty_add(&dirty, area->x1, area->y1, area->x2, area->y2)) {
        display_fault = 1;
    }
#else
    /*The most simple case (but also the slowest) to put all pixels to the screen one-by-one*/
    uint16_t x, y;
    for(y = area->y1; y <= area->y2; y++) {
        for(x = area->x1; x <= area->x2; x++) {
        	uint32_t color = lv_color_to32(color_p[0]);
            BSP_LCD_DrawPixel(x, y, color);
            color_p++;
        }
    }
#endif    

    /* IMPORTANT!!!
     * Inform the graphics library that you are ready with the flushing*/
    lv_disp_flush_ready(drv);
}

static void gpu_mem_blend(lv_disp_drv_t * drv, lv_color_t * dest, const lv_color_t * src, uint32_t length, lv_opa_t opa){

}

static void gpu_mem_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
        const lv_area_t * fill_area, lv_color_t color){

}


/**************** touchpad ****************/

static bool touchpad_read(lv_indev_drv_t * drv, lv_indev_data_t *data);
static TS_StateTypeDef  TS_State;

void touchpad_init(){
  BSP_TS_Init(LV_HOR_RES_MAX, LV_VER_RES_MAX);

  lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.read_cb = touchpad_read;
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  lv_indev_drv_register(&indev_drv);
}

static bool touchpad_read(lv_indev_drv_t * drv, lv_indev_data_t *data)
{
	static int16_t last_x = 0;
	static int16_t last_y = 0;

	BSP_TS_GetState(&TS_State);
	if(TS_State.touchDetected != 0) {
		data->point.x = TS_State.touchX[0];
		data->point.y = TS_State.touchY[0];
		last_x = data->point.x;
		last_y = data->point.y;
		data->state = LV_INDEV_STATE_PR;
	} else {
		data->point.x = last_x;
		data->point.y = last_y;
		data->state = LV_INDEV_STATE_REL;
	}

	return false;
}
