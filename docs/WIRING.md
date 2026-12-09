# Perakitan breadboard

Rel: 3V3 (pin 3.3), 5V (pin 5V), GND (pin G). Semua GND disatukan. Daya dari kabel micro-USB ke PC.

## LDR (PA0)
`3V3 - LDR - node - 10k - GND`; node ke **A0**; kapasitor 100 nF node-GND (opsional). Terang = ADC naik.

## LED + 2N2222 (PA6)
```
5V -[220]-LED(+ panjang)-LED(-) -+
5V -[220]-LED -------------------+- Collector
5V -[220]-LED -------------------+
A6 -[1k]- Base ; Base -[10k]- GND (disarankan) ; Emitter - GND
```
Tiap LED punya resistor 220 ohm sendiri. Pinout 2N2222 TO-92 berbeda antar produsen: cek multimeter mode dioda. Tes: lepas kabel A6, sambung ujung 1k ke 3V3, ketiga LED harus menyala.

## Tombol (EXTI)
BTN1: **B0** - GND. BTN2: **B1** - GND. Tanpa resistor (pull-up internal). Tombol 4 kaki: tancapkan melintang di celah tengah; satu kaki sisi kiri ke pin, satu kaki sisi kanan ke GND (jangan dua kaki sisi yang sama).

## I2C (daya 3,3 V, bukan 5 V)
SCL ke **B6**, SDA ke **B7**, paralel ke OLED (0x3C) dan BH1750 (0x23, ADDR ke GND). Pull-up biasanya sudah ada di modul.

## USB dan ST-Link
Micro-USB ke PC (daya + CDC). ST-Link: SWDIO-**DIO**, SWCLK-**CLK**, GND; jangan sambung 3,3 V ST-Link bila ada daya USB.

## Urutan uji
1. Cek 3V3 dan 5V dengan multimeter. 2. LDR: tegangan node berubah. 3. I2C scanner: 0x3C dan 0x23. 4. Tombol. 5. LED+transistor terakhir; pastikan ADC berubah jelas saat LED menyala (duty 100% vs 0%).
