#ifndef __LV_STM_HAL_H__
#define __LV_STM_HAL_H__

#ifdef __cplusplus
extern "C" {
#endif

void tft_init();
int tft_reset_buffers(void);
int tft_present(void);
int tft_healthy(void);
void touchpad_init();

#ifdef __cplusplus
}
#endif

#endif //__LV_STM_HAL_H__
