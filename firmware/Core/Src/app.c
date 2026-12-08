/*
 * app.c - aplikasi pengendali cahaya (LDR + PWM LED) dengan FreeRTOS.
 *
 * Task      Prio  Periode        Fungsi
 * Control    4    100 ms (delay-until)  PI + FSM + PWM (+ IWDG)
 * Button     3    event (semaphore)     proses tombol dari ISR EXTI
 * Comm       2    event + 100 ms        parser paket CDC, telemetri
 * Display    1    200 ms                BH1750 (I2C) + OLED (I2C)
 *
 * IPC: binary semaphore (ISR->Button), queue (Button/Comm->Control),
 *      stream buffer (ISR CDC->Comm), mutex (status bersama).
 */
#include "app.h"
#include "app_config.h"
#include "protocol.h"
#include "bh1750.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "stream_buffer.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include <string.h>
#include <stdio.h>

extern USBD_HandleTypeDef hUsbDeviceFS;   /* didefinisikan di USB_DEVICE/App/usb_device.c */
extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim2;   /* ADC trigger (CC2) + interrupt update 200 Hz */
extern TIM_HandleTypeDef htim3;   /* PWM LED, CH1 = PA6 */
extern I2C_HandleTypeDef hi2c1;
#ifdef USE_IWDG_APP
extern IWDG_HandleTypeDef hiwdg;
#endif

/* ------------------------------------------------------------------ tipe */
typedef enum { M_SP, M_PI, M_MODE, M_DUTY, M_BTN_MODE, M_BTN_SP, M_HANG } msg_type_t;

typedef struct {
    msg_type_t type;
    uint16_t   u;
    float      kp, ki;
} ctrl_msg_t;

typedef struct {
    uint16_t adc, sp, duty, lux;
    uint8_t  state, flags;
    float    kp, ki;
} status_t;

/* ------------------------------------------------------------ objek RTOS */
static QueueHandle_t        ctrlQ;
static SemaphoreHandle_t    btnSem;
static SemaphoreHandle_t    statusMutex;
static StreamBufferHandle_t rxStream;

/* ------------------------------------------------------- data bersama */
static volatile uint16_t adc_buf[ADC_BUF_LEN];     /* ditulis DMA */
static volatile uint8_t  btn_flags;                /* ditulis ISR, dibaca Button task */
static volatile uint32_t tim2_ticks;               /* ditulis ISR TIM2 (bukti W2) */
static status_t          g_status;                 /* dilindungi statusMutex */

static void status_update(const status_t *s, bool only_ctrl_fields)
{
    if (xSemaphoreTake(statusMutex, pdMS_TO_TICKS(10)) != pdTRUE) return;
    if (only_ctrl_fields) {
        g_status.adc = s->adc; g_status.sp = s->sp; g_status.duty = s->duty;
        g_status.state = s->state; g_status.kp = s->kp; g_status.ki = s->ki;
        g_status.flags = (uint8_t)((g_status.flags & FLAG_BH1750_FAULT) |
                                   (s->flags & ~FLAG_BH1750_FAULT));
    } else {
        g_status.lux = s->lux;
        g_status.flags = (uint8_t)((g_status.flags & ~FLAG_BH1750_FAULT) |
                                   (s->flags & FLAG_BH1750_FAULT));
    }
    xSemaphoreGive(statusMutex);
}

static bool status_get(status_t *out)
{
    if (xSemaphoreTake(statusMutex, pdMS_TO_TICKS(10)) != pdTRUE) return false;
    *out = g_status;
    xSemaphoreGive(statusMutex);
    return true;
}

/* ------------------------------------------------------------ helper */
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint8_t *put16(uint8_t *p, uint16_t v) { *p++ = (uint8_t)v; *p++ = (uint8_t)(v >> 8); return p; }
static uint8_t *put32(uint8_t *p, uint32_t v) { p = put16(p, (uint16_t)v); return put16(p, (uint16_t)(v >> 16)); }

static uint16_t adc_avg(void)
{
    uint32_t s = 0;
    for (uint32_t i = 0; i < ADC_BUF_LEN; i++) s += adc_buf[i];
    return (uint16_t)(s / ADC_BUF_LEN);
}

static void pwm_set(uint16_t duty)
{
    if (duty > PWM_MAX) duty = PWM_MAX;
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, duty);
}

/* =================================================== ISR (singkat saja) */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    static TickType_t last[2];
    uint8_t idx;
    if      (pin == GPIO_PIN_0) idx = 0;
    else if (pin == GPIO_PIN_1) idx = 1;
    else return;

    TickType_t now = xTaskGetTickCountFromISR();
    if ((now - last[idx]) < pdMS_TO_TICKS(DEBOUNCE_MS)) return;   /* debounce */
    last[idx] = now;
    btn_flags |= (uint8_t)(1u << idx);

    BaseType_t hp = pdFALSE;
    xSemaphoreGiveFromISR(btnSem, &hp);
    portYIELD_FROM_ISR(hp);
}

void app_tim_period_elapsed(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) tim2_ticks++;   /* 200 Hz; juga toggle PA1 via OC untuk ukur */
}

void app_cdc_rx_isr(const uint8_t *buf, uint32_t len)
{
    if (!rxStream) return;
    BaseType_t hp = pdFALSE;
    xStreamBufferSendFromISR(rxStream, buf, len, &hp);
    portYIELD_FROM_ISR(hp);
}

/* ================================================================ Control */
static void TaskControl(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    fsm_state_t st = ST_IDLE;
    uint16_t sp = DEFAULT_SP, manual_duty = 0, duty = 0;
    float kp = DEFAULT_KP, ki = DEFAULT_KI, integ = 0.0f;
    bool want_manual = false;
    uint32_t in_state = 0, bad = 0, good = 0;

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(CONTROL_PERIOD_MS));
#ifdef USE_IWDG_APP
        HAL_IWDG_Refresh(&hiwdg);       /* hanya task ini yang me-refresh */
#endif
        /* --- perintah (non-blocking) --- */
        ctrl_msg_t m;
        while (xQueueReceive(ctrlQ, &m, 0) == pdTRUE) {
            switch (m.type) {
            case M_SP:       sp = m.u; break;
            case M_PI:       kp = m.kp; ki = m.ki; break;
            case M_MODE:     want_manual = (m.u != 0); break;
            case M_BTN_MODE: want_manual = !want_manual; break;
            case M_DUTY:     manual_duty = m.u; break;
            case M_BTN_SP:   sp = (uint16_t)((sp + SP_STEP > 3900u) ? SP_STEP : sp + SP_STEP); break;
            case M_HANG:     for (;;) { }          /* demo IWDG: task kontrol sengaja hang */
            }
        }

        uint16_t meas = adc_avg();

        /* --- deteksi gangguan sensor --- */
        if (meas <= ADC_FAULT_LOW || meas >= ADC_FAULT_HIGH) { bad++; good = 0; }
        else                                                 { good++; bad = 0; }

        fsm_state_t prev = st;
        if (st != ST_SENSOR_FAULT && st != ST_IDLE && bad >= FAULT_ENTER_TICKS) {
            st = ST_SENSOR_FAULT;
        } else {
            switch (st) {
            case ST_IDLE:
                if (in_state >= BOOT_TICKS) st = want_manual ? ST_MANUAL : ST_AUTO;
                break;
            case ST_AUTO:
                if (want_manual) { st = ST_MANUAL; }
                break;
            case ST_MANUAL:
                if (!want_manual) { st = ST_AUTO; integ = (float)manual_duty; }  /* bumpless */
                break;
            case ST_SENSOR_FAULT:
                if (good >= FAULT_EXIT_TICKS) st = ST_IDLE;
                break;
            }
        }
        in_state = (st == prev) ? in_state + 1u : 0u;
        if (st != prev && (st == ST_IDLE || st == ST_SENSOR_FAULT)) integ = 0.0f;

        /* --- aksi per state --- */
        switch (st) {
        case ST_AUTO: {
            float e = (float)sp - (float)meas;
            float i_new = integ + ki * e * CONTROL_DT_S;
            float u = kp * e + i_new;
            if (u > (float)PWM_MAX)      { u = (float)PWM_MAX; if (e < 0) integ = i_new; }  /* anti-windup */
            else if (u < 0.0f)           { u = 0.0f;           if (e > 0) integ = i_new; }
            else                         { integ = i_new; }
            duty = (uint16_t)u;
            break;
        }
        case ST_MANUAL: duty = manual_duty; break;
        case ST_IDLE:
        case ST_SENSOR_FAULT:
        default:        duty = 0; break;               /* nilai aman */
        }
        pwm_set(duty);

        status_t s = {0};
        s.adc = meas; s.sp = sp; s.duty = duty; s.state = (uint8_t)st; s.kp = kp; s.ki = ki;
        s.flags = (uint8_t)((want_manual ? FLAG_MANUAL_REQ : 0) |
                            (st == ST_SENSOR_FAULT ? FLAG_SENSOR_FAULT : 0));
        status_update(&s, true);
    }
}

/* ================================================================ Button */
static void TaskButton(void *arg)
{
    (void)arg;
    for (;;) {
        if (xSemaphoreTake(btnSem, pdMS_TO_TICKS(1000)) != pdTRUE) continue;
        taskENTER_CRITICAL();
        uint8_t f = btn_flags; btn_flags = 0;
        taskEXIT_CRITICAL();
        ctrl_msg_t m = {0};
        if (f & 0x01u) { m.type = M_BTN_MODE; xQueueSend(ctrlQ, &m, 0); }
        if (f & 0x02u) { m.type = M_BTN_SP;   xQueueSend(ctrlQ, &m, 0); }
    }
}

/* ================================================================== Comm */
static uint8_t tx_buf[PKT_MAX_LEN + 4];

static void usb_tx(const uint8_t *pkt, uint8_t n)
{
    USBD_CDC_HandleTypeDef *c = (USBD_CDC_HandleTypeDef *)hUsbDeviceFS.pClassData;
    if (c == NULL) return;                                    /* belum enumerasi */
    for (int i = 0; i < 10; i++) {                            /* tunggu bebas, tanpa busy-wait */
        if (c->TxState == 0) {
            memcpy(tx_buf, pkt, n);
            if (CDC_Transmit_FS(tx_buf, n) == USBD_OK) return;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }                                                         /* gagal: paket dibuang */
}

static void send_ack(uint8_t cmd, uint8_t status)
{
    uint8_t pl[2] = { cmd, status }, pkt[8];
    usb_tx(pkt, packet_build(pkt, TLM_ACK, pl, 2));
}

static void send_telemetry(const parser_t *p)
{
    status_t s;
    if (!status_get(&s)) return;
    uint8_t pl[22], pkt[PKT_MAX_LEN + 4], *q = pl;
    q = put32(q, xTaskGetTickCount());
    q = put16(q, s.adc);  q = put16(q, s.sp);  q = put16(q, s.duty); q = put16(q, s.lux);
    *q++ = s.state;       *q++ = s.flags;
    q = put16(q, p->ok);  q = put16(q, p->crc_err);
    q = put16(q, p->len_err); (void)put16(q, p->timeout_err);
    usb_tx(pkt, packet_build(pkt, TLM_DATA, pl, sizeof pl));
}

static void handle_cmd(const uint8_t *body, uint8_t len)   /* body[0]=CMD */
{
    uint8_t cmd = body[0], pl = (uint8_t)(len - 1u);
    const uint8_t *p = &body[1];
    ctrl_msg_t m = {0};
    uint8_t status = ACK_OK;

    switch (cmd) {
    case CMD_SET_SP:
        if (pl != 2) { status = ACK_BAD_LEN; break; }
        m.type = M_SP; m.u = rd16(p);
        if (m.u > ADC_MAX) status = ACK_BAD_ARG;
        break;
    case CMD_SET_PI:
        if (pl != 8) { status = ACK_BAD_LEN; break; }
        m.type = M_PI; memcpy(&m.kp, p, 4); memcpy(&m.ki, p + 4, 4);
        if (!(m.kp >= 0.0f && m.kp <= 100.0f && m.ki >= 0.0f && m.ki <= 1000.0f))
            status = ACK_BAD_ARG;                          /* juga menolak NaN */
        break;
    case CMD_SET_MODE:
        if (pl != 1) { status = ACK_BAD_LEN; break; }
        m.type = M_MODE; m.u = p[0];
        if (p[0] > 1) status = ACK_BAD_ARG;
        break;
    case CMD_SET_DUTY:
        if (pl != 2) { status = ACK_BAD_LEN; break; }
        m.type = M_DUTY; m.u = rd16(p);
        if (m.u > PWM_MAX) status = ACK_BAD_ARG;
        break;
#ifdef APP_DEMO_HANG
    case CMD_HANG: m.type = M_HANG; break;
#endif
    default: status = ACK_UNKNOWN; break;
    }
    if (status == ACK_OK && xQueueSend(ctrlQ, &m, 0) != pdTRUE) status = ACK_BUSY;
    send_ack(cmd, status);
}

static void TaskComm(void *arg)
{
    (void)arg;
    static parser_t parser;
    uint8_t tmp[32];
    TickType_t next_tlm = xTaskGetTickCount() + pdMS_TO_TICKS(100);
    parser_init(&parser);

    for (;;) {
        size_t n = xStreamBufferReceive(rxStream, tmp, sizeof tmp, pdMS_TO_TICKS(20));  /* ada timeout */
        uint32_t now = (uint32_t)xTaskGetTickCount();             /* tick = 1 ms */
        for (size_t i = 0; i < n; i++)
            if (parser_feed(&parser, tmp[i], now))
                handle_cmd(&parser.buf[1], parser.len);
        parser_check_timeout(&parser, now);                       /* tetap jalan walau n == 0 */

        if ((int32_t)(xTaskGetTickCount() - next_tlm) >= 0) {
            next_tlm += pdMS_TO_TICKS(100);
            send_telemetry(&parser);
        }
    }
}

/* =============================================================== Display */
static const char *state_name(uint8_t s)
{
    static const char *n[] = { "IDLE", "AUTO", "MANUAL", "FAULT" };
    return (s < 4) ? n[s] : "?";
}

static void TaskDisplay(void *arg)
{
    (void)arg;
    bool bh_ok = bh1750_init(&hi2c1);
    ssd1306_Init();
    /* SEMENTARA: scanner I2C tampil di OLED selama 4 detik */
    {
        char buf[12];
        uint8_t n = 0;
        ssd1306_Fill(Black);
        ssd1306_SetCursor(0, 0);
        ssd1306_WriteString("I2C scan:", Font_7x10, White);
        for (uint8_t a = 8; a < 120 && n < 12; a++) {
            if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(a << 1), 1, 5) == HAL_OK) {
                snprintf(buf, sizeof buf, "0x%02X", a);
                ssd1306_SetCursor((n % 3) * 45, 14 + (n / 3) * 12);
                ssd1306_WriteString(buf, Font_7x10, White);
                n++;
            }
        }
        ssd1306_UpdateScreen();
        vTaskDelay(pdMS_TO_TICKS(4000));
    }
    TickType_t wake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(200));

        uint16_t lux = 0;
        status_t s = {0};
        if (!bh_ok) bh_ok = bh1750_init(&hi2c1);                 /* coba pulih */
        if (bh_ok && !bh1750_read_lux(&hi2c1, &lux)) bh_ok = false;
        s.lux = lux;
        s.flags = bh_ok ? 0 : FLAG_BH1750_FAULT;
        status_update(&s, false);

        status_t v;
        if (!status_get(&v)) continue;
        char line[24];
        ssd1306_Fill(Black);
        snprintf(line, sizeof line, "%s %s", state_name(v.state), (v.flags & FLAG_MANUAL_REQ) ? "(man)" : "");
        ssd1306_SetCursor(0, 0);  ssd1306_WriteString(line, Font_7x10, White);
        snprintf(line, sizeof line, "SP:%4u ADC:%4u", v.sp, v.adc);
        ssd1306_SetCursor(0, 14); ssd1306_WriteString(line, Font_7x10, White);
        snprintf(line, sizeof line, "Duty:%3u%%", (unsigned)(v.duty / 10u));
        ssd1306_SetCursor(0, 28); ssd1306_WriteString(line, Font_7x10, White);
        if (v.flags & FLAG_BH1750_FAULT) snprintf(line, sizeof line, "Lux: ERR");
        else                             snprintf(line, sizeof line, "Lux:%5u", v.lux);
        ssd1306_SetCursor(0, 42); ssd1306_WriteString(line, Font_7x10, White);
        ssd1306_UpdateScreen();
    }
}

/* ================================================================== init */
void app_init(void)
{
    ctrlQ       = xQueueCreate(8, sizeof(ctrl_msg_t));
    btnSem      = xSemaphoreCreateBinary();
    statusMutex = xSemaphoreCreateMutex();
    rxStream    = xStreamBufferCreate(128, 1);
    configASSERT(ctrlQ && btnSem && statusMutex && rxStream);

    g_status.sp = DEFAULT_SP; g_status.kp = DEFAULT_KP; g_status.ki = DEFAULT_KI;

    xTaskCreate(TaskControl, "ctrl", STACK_CONTROL, NULL, PRIO_CONTROL, NULL);
    xTaskCreate(TaskButton,  "btn",  STACK_BUTTON,  NULL, PRIO_BUTTON,  NULL);
    xTaskCreate(TaskComm,    "comm", STACK_COMM,    NULL, PRIO_COMM,    NULL);
    xTaskCreate(TaskDisplay, "disp", STACK_DISPLAY, NULL, PRIO_DISPLAY, NULL);

    /* Periferal: PWM, ADC+DMA (dipicu TIM2 CC2), TIM2 interrupt */
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
    pwm_set(0);
    HAL_ADCEx_Calibration_Start(&hadc1);
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_BUF_LEN);
    HAL_TIM_OC_Start(&htim2, TIM_CHANNEL_2);       /* event CC2 -> trigger ADC */
    HAL_TIM_Base_Start_IT(&htim2);                 /* update 200 Hz */
}
