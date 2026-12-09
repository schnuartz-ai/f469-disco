#include "lv_stm_hal.h"
#include "lv_conf.h"
#include "lvgl/src/lv_hal/lv_hal.h"
#include "stm32469i_discovery_lcd.h"
#include "stm32469i_discovery_ts.h"

static lv_disp_drv_t disp_drv;
static lv_disp_t * disp;

/* Two 480x800 ARGB8888 frames end at 0xC02EE000, immediately before
 * the separate Liquid proof workspace. The LVGL draw buffer and ramdisk
 * begin at 0xC03EE000 and 0xC03FC800 respectively. */
#define FRAME_BYTES (480u * 800u * 4u)
#define DRAW_BUFFER_ADDR (0xC03EE000u)
#define DRAW_BUFFER_PIXELS (LV_HOR_RES_MAX * 30u)
#define DRAW_BUFFER_BYTES (DRAW_BUFFER_PIXELS * sizeof(lv_color_t))
#define FRAME_A LCD_FB_START_ADDRESS
#define FRAME_B (FRAME_A + FRAME_BYTES)
#if LV_COLOR_DEPTH != 32 || LV_HOR_RES_MAX != 480 || LV_VER_RES_MAX != 800
#error "The F469 double buffer requires a 480x800 ARGB8888 display"
#endif
extern LTDC_HandleTypeDef hltdc_eval;
static uint32_t front_fb = FRAME_A;
static uint32_t back_fb = FRAME_B;
static int frame_dirty;
static int display_fault;

/* Synchronize the spare buffer after each flip. LVGL v6 draws partial
 * rectangles, so both buffers must contain the same complete frame before
 * the next refresh. DMA2D runs synchronously and never writes to scanout. */
static int copy_front_to_back(void) {
    return BSP_LCD_DrawBitmapRawTo(back_fb, 0, 0, BSP_LCD_GetXSize(),
        BSP_LCD_GetYSize(), 32, (const void *)front_fb) == LCD_OK;
}

int tft_reset_buffers(void) {
    front_fb = FRAME_A;
    back_fb = FRAME_B;
    frame_dirty = 0;
    display_fault = !copy_front_to_back();
    return !display_fault;
}

int tft_healthy(void) { return !display_fault; }

int tft_present(void) {
    if(display_fault) return 0;
    if(!frame_dirty) return 1;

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
    frame_dirty = 0;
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

    // The draw buffer follows the separate Liquid proof workspace in SDRAM.
    static lv_disp_buf_t buf;
    lv_disp_buf_init(&buf, (lv_color_t *)DRAW_BUFFER_ADDR, NULL, DRAW_BUFFER_PIXELS);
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

static void tft_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    if (display_fault || area->x1 < 0 || area->y1 < 0 ||
        area->x2 < area->x1 || area->y2 < area->y1 ||
        area->x2 >= LV_HOR_RES_MAX || area->y2 >= LV_VER_RES_MAX) {
        display_fault = 1;
    } else {
        unsigned width = area->x2 - area->x1 + 1;
        unsigned height = area->y2 - area->y1 + 1;
        unsigned pixels = width * height; // both dimensions have been bounded
        uintptr_t src = (uintptr_t)color_p;
        if (pixels > DRAW_BUFFER_PIXELS || src < DRAW_BUFFER_ADDR ||
            src % sizeof(*color_p) != 0 ||
            src - DRAW_BUFFER_ADDR > DRAW_BUFFER_BYTES - pixels * sizeof(*color_p)) {
            display_fault = 1;
        } else if (BSP_LCD_DrawBitmapRawTo(back_fb, area->x1, area->y1, width,
                height, LV_COLOR_DEPTH, color_p) != LCD_OK) {
            display_fault = 1;
        } else {
            frame_dirty = 1;
        }
    }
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
