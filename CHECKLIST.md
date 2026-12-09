# CHECKLIST W1-W8

| Butir | Lokasi di kode | Video (menit) | Laporan (bagian) |
|---|---|---|---|
| W1 EXTI + debounce | `app.c`: `HAL_GPIO_EXTI_Callback`, `TaskButton` (debounce 50 ms) | 2:00–3:00, lalu 3:00–5:30 | III-A |
| W2 Timer | TIM2 200 Hz (`app_tim_period_elapsed`, OC toggle PA1), TIM3 PWM 1 kHz (`pwm_set`) | 2:00–3:00 | III-B, V-B |
| W3 ADC + DMA, dipicu timer | `app.c`: `app_init` (`HAL_ADC_Start_DMA`, `adc_buf`); trigger TIM2 CC2 di `.ioc` | 2:00–3:00 | III-C |
| W4 I2C | `bh1750.c`, OLED SSD1306 di `TaskDisplay`; lux tampil di HMI | 1:15–2:00 dan 3:00–5:30 | III-D |
| W5 UART/CDC + paket | `protocol.c`, `TaskComm`/`handle_cmd`, `app_cdc_rx_isr` (konfirmasi dosen soal CDC: ...) | 3:00–5:30, sekitar menit 4:30 | IV-A |
| W6 HMI | `hmi/hmi.py` | 3:00–5:30 (seluruh demo) | IV-B |
| W7 FreeRTOS | `app.c`: `app_init` (4 task prio 4/3/2/1, `ctrlQ`, `btnSem`, `statusMutex`, `rxStream`) | 5:30–7:00 dan saat banjir paket di demo | II-E |
| W8 Desain | `docs/`: DFD 0-1, FSM, Sequence (sumber diagram) | 5:30–7:00 | II-B, II-C, II-D |
