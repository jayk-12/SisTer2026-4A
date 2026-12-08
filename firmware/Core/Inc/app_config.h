#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---- Sampling / kontrol ---- */
#define ADC_BUF_LEN        16u      /* DMA circular, 16 sampel @200 Hz = jendela 80 ms */
#define ADC_MAX            4095u
#define ADC_FAULT_LOW      5u       /* LDR putus (node tertarik GND oleh 10k) */
#define ADC_FAULT_HIGH     4090u    /* LDR short */
#define PWM_MAX            1000u    /* TIM3: PSC=71, ARR=999 -> 1 kHz, CCR 0..1000 */
#define CONTROL_PERIOD_MS  100u
#define CONTROL_DT_S       0.1f

/* ---- FSM ---- */
#define BOOT_TICKS         5u       /* 5 x 100 ms di IDLE */
#define FAULT_ENTER_TICKS  10u      /* 1 s di luar rentang -> SENSOR_FAULT */
#define FAULT_EXIT_TICKS   20u      /* 2 s normal -> kembali IDLE */

/* ---- Default parameter ---- */
#define DEFAULT_SP         2000u
#define DEFAULT_KP         0.5f     /* satuan: duty/count */
#define DEFAULT_KI         2.0f     /* duty/(count.s) */
#define SP_STEP            300u

/* ---- Tombol ---- */
#define DEBOUNCE_MS        50u

/* ---- Task (stack dalam word) ---- */
#define PRIO_CONTROL       4
#define PRIO_BUTTON        3
#define PRIO_COMM          2
#define PRIO_DISPLAY       1
#define STACK_CONTROL      256
#define STACK_BUTTON       128
#define STACK_COMM         256
#define STACK_DISPLAY      384

/* Aktifkan sesuai kebutuhan (bonus) */
/* #define USE_IWDG_APP */
/* #define APP_DEMO_HANG */

#endif
