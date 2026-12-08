# CHECKLIST W1-W8 (isi kolom Video dan Laporan sebelum 9 Des)

| Butir | Lokasi di kode | Video (menit) | Laporan (bagian) |
|---|---|---|---|
| W1 EXTI + debounce | `app.c`: `HAL_GPIO_EXTI_Callback`, `TaskButton` (debounce 50 ms) | ... | ... |
| W2 Timer | TIM2 200 Hz (`app_tim_period_elapsed`, OC toggle PA1), TIM3 PWM 1 kHz (`pwm_set`) | ... | ... |
| W3 ADC + DMA, dipicu timer | `app.c`: `app_init` (`HAL_ADC_Start_DMA`, `adc_buf`); trigger TIM2 CC2 di `.ioc` | ... | ... |
| W4 I2C | `bh1750.c`, OLED SSD1306 di `TaskDisplay`; lux tampil di HMI | ... | ... |
| W5 UART/CDC + paket | `protocol.c`, `TaskComm`/`handle_cmd`, `app_cdc_rx_isr` (konfirmasi dosen soal CDC: ...) | ... | ... |
| W6 HMI | `hmi/hmi.py` | ... | ... |
| W7 FreeRTOS | `app.c`: `app_init` (4 task prio 4/3/2/1, `ctrlQ`, `btnSem`, `statusMutex`, `rxStream`) | ... | ... |
| W8 Desain | `docs/`: DFD 0-1, FSM, Sequence (sumber diagram) | ... | ... |
