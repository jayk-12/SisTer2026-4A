# Setup CubeMX + CubeIDE (STM32F103C8T6)

## A. Proyek baru
File > New > STM32 Project > cari `STM32F103C8` > nama `firmware`, bahasa C, Executable, STM32Cube.

## B. Pinout & Configuration
**SYS**: Debug = Serial Wire; Timebase Source = **TIM4**. **RCC**: HSE = Crystal/Ceramic Resonator.

**TIM2**: Clock Internal; Channel2 = Output Compare CH2 (PA1); PSC **7199**, Period **49** (72 MHz/(7200x50) = 200 Hz); OC Mode **Toggle on match**, Pulse **25**; centang TIM2 global interrupt.
**TIM3**: Channel1 = PWM Generation CH1 (PA6); PSC **71**, Period **999** (1 kHz), Pulse 0.
**ADC1**: IN0; Scan Disabled; **Continuous Conversion Disabled**; Number of Conversion 1; **External Trigger = Timer 2 Capture Compare 2 event**; Sampling 55.5 cycles. Tab **DMA Settings**: Add ADC1, **Circular**, Peripheral to Memory, Half Word / Half Word, Increment hanya di Memory. (STM32F103 tidak punya opsi "DMA Continuous Requests".)
**I2C1**: I2C, Fast Mode 400000 Hz (PB6 SCL, PB7 SDA).
**USB**: Connectivity > USB > Device (FS). **USB_DEVICE**: Class = Communication Device Class (Virtual Port Com).
**GPIO**: PB0 = GPIO_EXTI0, PB1 = GPIO_EXTI1; mode External Interrupt Falling edge, **Pull-up**.

## C. FreeRTOS (Middleware > FREERTOS, CMSIS_V1)
- Config parameters: TICK_RATE_HZ **1000**; USE_MUTEXES Enabled; USE_COUNTING_SEMAPHORES Enabled; TOTAL_HEAP_SIZE **10240**; heap_4; CHECK_FOR_STACK_OVERFLOW **Option2**.
- Include parameters: **vTaskDelayUntil = Enabled**, vTaskDelay Enabled (opsional: uxTaskGetStackHighWaterMark).
- Advanced settings: USE_NEWLIB_REENTRANT Disabled (hanya TaskDisplay memakai snprintf), Use FW pack heap file Enabled.
- Tasks and Queues: hapus `defaultTask`; jika tidak bisa, ubah Priority ke **osPriorityIdle** dan isi `StartDefaultTask` dengan loop `osDelay(1000)`.
- `LIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` = 5 (Config parameters, Interrupt nesting).

## D. NVIC (semua yang memanggil API FromISR harus prioritas numerik >= 5)
EXTI line0, EXTI line1, TIM2, USB low priority or CAN RX0, DMA1 channel1 = **5**. TIM4 timebase, SysTick, PendSV = 15 (otomatis).

## E. Clock Configuration (tanpa kotak merah)
HSE 8 MHz > PLL Source HSE, PLLMul x9 > System Clock PLLCLK = **72 MHz**; APB1 /2 (36 MHz, timer 72 MHz); **USB Prescaler /1,5 = 48 MHz**; ADC Prescaler /6 = 12 MHz.

## F. Generate
Project Manager: Toolchain STM32CubeIDE > GENERATE CODE. Peringatan USE_NEWLIB_REENTRANT boleh diabaikan (Yes). Simpan `firmware.ioc` di repo.

## G. Masukkan kode
1. Salin `firmware/Core/Src/*.c` ke `Core/Src` dan `firmware/Core/Inc/*.h` ke `Core/Inc`.
2. Tambah pustaka SSD1306 (`ssd1306.c/.h`, `ssd1306_fonts.c/.h`, `ssd1306_conf.h`; `hi2c1`, 128x64; ganti `HAL_MAX_DELAY` dengan timeout terbatas, mis. 50 ms).
3. `main.c`, hanya di blok USER CODE:
```c
#include "app.h"                       /* USER CODE Includes */
app_init();                            /* USER CODE 2, sebelum MX_FREERTOS_Init / osKernelStart */
/* USER CODE 4 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {   /* sudah ada dari CubeMX, tambahkan baris terakhir */
    if (htim->Instance == TIM4) HAL_IncTick();
    app_tim_period_elapsed(htim);
}
```
4. `usbd_cdc_if.c`, tambahkan `#include "app.h"` dan di `CDC_Receive_FS` sebelum `USBD_CDC_SetRxBuffer`:
```c
app_cdc_rx_isr(Buf, *Len);
```
5. Pastikan `stream_buffer.c` ikut dikompilasi (Middlewares/Third_Party/FreeRTOS/Source).
6. Build (Ctrl+B), target 0 error.

## H. Flash dengan ST-Link V2
SWDIO-PA13, SWCLK-PA14, GND-GND (jangan sambung 3,3 V ST-Link bila board diberi daya USB). Run > Debug As > STM32 C/C++ Application, Debugger ST-LINK (SWD). Jika "No target": Connect under reset; klon CKS32/CS32 dapat memakai OpenOCD. BOOT0 ke GND.

## I. Verifikasi bertahap
1. COM port muncul (Device Manager). Jika tidak: kabel data, pull-up D+ 1,5 kohm.
2. `python hmi/hmi.py`, Connect: status Terhubung, grafik bergerak.
3. Tutup LDR dengan tangan: ADC turun, duty naik (mode AUTO).
4. Tombol uji paket rusak: counter error naik, telemetri tetap jalan.
5. Jika macet di `Default_Handler`/`configASSERT`: periksa prioritas NVIC (>=5) dan heap.
