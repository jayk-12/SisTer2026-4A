## 1. Context diagram
Satu proses: **Sistem Pengendali Cahaya**.

| Entitas eksternal | Masuk ke sistem | Keluar dari sistem |
|---|---|---|
| Pengguna / HMI PC | paket perintah (setpoint, Kp, Ki, mode, duty manual) | paket telemetri, paket ACK |
| Tombol 1 dan 2 | sinyal tombol (falling edge) | - |
| Sensor LDR | tegangan analog | - |
| Sensor BH1750 | data lux (I2C) | perintah power-on/mode (I2C) |
| LED (via transistor) | - | sinyal PWM |
| OLED SSD1306 | - | data tampilan (I2C) |

## 2. DFD level 1 (5 proses, 3 data store; seimbang dengan context)
| Proses | Nama di kode | Masuk | Keluar |
|---|---|---|---|
| P1 Akuisisi LDR | ADC+DMA+TIM2 | tegangan LDR | sampel ADC ke D3 |
| P2 Kontrol PI dan FSM | `TaskControl` | rata-rata ADC (D3), perintah (D2) | duty ke LED, status ke D1 |
| P3 Komunikasi | `TaskComm` | paket dari PC, status (D1) | perintah ke D2, telemetri/ACK ke PC |
| P4 Penanganan tombol | `TaskButton` | sinyal tombol | perintah ke D2 |
| P5 Tampilan dan lux | `TaskDisplay` | lux dari BH1750, status (D1) | lux ke D1, data ke OLED |

| Data store | Isi | Implementasi |
|---|---|---|
| D1 Status sistem | adc, setpoint, duty, lux, state, flag | struct `g_status` + mutex |
| D2 Antrean perintah | setpoint, Kp/Ki, mode, duty manual, event tombol | `ctrlQ` (queue) |
| D3 Buffer ADC | 16 sampel terakhir | `adc_buf` (DMA circular) |

Aturan: aliran tidak langsung dari entitas ke data store; label tiap aliran dengan isinya; nama proses = nama task.

## 3. Tabel pemetaan
| Proses/Store | Pin F103 | Peripheral | Panggilan HAL / API |
|---|---|---|---|
| P1 | PA0 | ADC1, DMA1 Ch1, TIM2 CC2 (200 Hz) | `HAL_ADCEx_Calibration_Start`, `HAL_ADC_Start_DMA`, `HAL_TIM_OC_Start` |
| P2 | PA6 | TIM3 PWM 1 kHz, IWDG (bonus) | `HAL_TIM_PWM_Start`, `__HAL_TIM_SET_COMPARE`, `HAL_IWDG_Refresh` |
| P3 | PA11, PA12 | USB CDC | `CDC_Receive_FS`, `CDC_Transmit_FS`, `xStreamBufferSendFromISR` |
| P4 | PB0, PB1 | GPIO EXTI | `HAL_GPIO_EXTI_Callback`, `xSemaphoreGiveFromISR` |
| P5 | PB6, PB7 | I2C1 400 kHz | `HAL_I2C_Master_Transmit/Receive`, `ssd1306_*` |
| Timer interrupt (W2) | PA1 (titik ukur) | TIM2 update 200 Hz | `HAL_TIM_Base_Start_IT`, `HAL_TIM_PeriodElapsedCallback` |
| D1 / D2 / D3 | - | RAM | `xSemaphoreTake/Give`, `xQueueSend/Receive`, DMA circular |

Hitungan: 72 MHz/((7199+1)(49+1)) = 200 Hz; 72 MHz/((71+1)(999+1)) = 1 kHz.
