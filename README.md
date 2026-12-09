# SisTer2026-K4A — Pengendali Cahaya LDR + PWM (STM32F103 Blue Pill, FreeRTOS)

## Isi repo
| Folder/file | Isi |
|---|---|
| `firmware/Core/Src, Inc` | Kode aplikasi (app, protocol, bh1750). Disalin ke proyek CubeIDE hasil generate |
| `hmi/` | HMI Python (`hmi.py`), protokol, uji paket |
| `arduino/` | Sketch Arduino IDE untuk uji cepat rangkaian (TIDAK memenuhi W3, bukan untuk dinilai) |
| `docs/SETUP_CUBEMX.md` | Langkah CubeMX + CubeIDE lengkap |
| `docs/WIRING.md` | Skema dan perakitan breadboard |
| `docs/DFD_MAPPING.md` | Context diagram, DFD level 1, tabel pemetaan (untuk slide dosen) |
| `CHECKLIST.md` | Lokasi bukti W1-W8 (isi menit video dan bagian laporan) |

## Peta pin
| Pin | Fungsi |
|---|---|
| PA0 | ADC1_IN0 (LDR, pembagi 10k) |
| PA1 | TIM2_CH2 output compare toggle (titik ukur 100 Hz = event 200 Hz) |
| PA6 | TIM3_CH1 PWM LED 1 kHz -> R 1k -> basis 2N2222 |
| PB0 / PB1 | Tombol mode / setpoint+, EXTI falling, pull-up internal |
| PB6 / PB7 | I2C1 SCL/SDA (OLED 0x3C, BH1750 0x23) |
| PA11 / PA12 | USB D- / D+ (CDC) |
| PA13 / PA14 | SWDIO / SWCLK (ST-Link V2) |

## Task RTOS
| Task | Prio | Periode | Stack (word) | IPC |
|---|---|---|---|---|
| Control | 4 | 100 ms | 256 | queue (terima), mutex status |
| Button | 3 | event | 128 | semaphore dari ISR, queue (kirim) |
| Comm | 2 | event + 100 ms telemetri | 256 | stream buffer dari ISR USB, queue (kirim), mutex status |
| Display | 1 | 200 ms | 384 | mutex status |
| defaultTask | idle | - | 128 | tidak dipakai |

## Protokol
`[0xAA][LEN][CMD][PAYLOAD][CRC8]`, CRC8 poli 0x07 atas LEN..PAYLOAD, LEN = 1+len(PAYLOAD) <= 32, timeout antar-byte 50 ms.
PC->MCU: `0x01` SP(u16), `0x02` Kp,Ki(float32 LE x2), `0x03` mode(u8), `0x04` duty(u16 0..1000).
MCU->PC: `0x81` telemetri 22 byte (`<IHHHHBBHHHH`), `0x82` ACK `[cmd][status]`.

## Build firmware
generate dari `.ioc`, salin file `firmware/Core`, edit blok USER CODE, Build (Ctrl+B), flash lewat ST-Link V2.

## Menjalankan HMI
```
cd hmi && pip install -r requirements.txt && python hmi.py
python test_protocol.py            # uji lokal
python test_protocol.py COM5       # fuzz 1000 paket rusak ke perangkat
```
Video: https://youtu.be/VUFpCu0RU9w?si=IWddSMIgh2DRIQJH
