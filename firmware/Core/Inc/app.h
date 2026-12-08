#ifndef APP_H
#define APP_H
#include <stdint.h>
#include "stm32f1xx_hal.h"

typedef enum { ST_IDLE = 0, ST_AUTO, ST_MANUAL, ST_SENSOR_FAULT } fsm_state_t;

#define FLAG_BH1750_FAULT  (1u << 0)
#define FLAG_MANUAL_REQ    (1u << 1)
#define FLAG_SENSOR_FAULT  (1u << 2)

void app_init(void);                                         /* panggil di main() sebelum osKernelStart */
void app_cdc_rx_isr(const uint8_t *buf, uint32_t len);       /* dari CDC_Receive_FS (konteks ISR) */
void app_tim_period_elapsed(TIM_HandleTypeDef *htim);        /* dari HAL_TIM_PeriodElapsedCallback */
#endif
