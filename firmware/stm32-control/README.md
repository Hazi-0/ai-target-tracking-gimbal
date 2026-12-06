# STM32 Kontrol Kartı

STM32 NUCLEO-F401RE üzerinde çalışan kontrol yazılımı. STM32CubeIDE projesi: [`gimbal_1/`](gimbal_1).

**Görevler:**
- ESP32-CAM'den gelen paketleri UART + DMA (IDLE kesmesi) ile alıp CRC-16 kontrolü yapmak (`protocol.c`)
- Pan ve tilt eksenleri için PID döngüleri (`pid.c`, 50 Hz `controlTask`)
- TIM3 ile iki servoyu 50 Hz PWM ile sürmek (PA6 = pan, PA7 = tilt)
- Telemetriyi USART2 üzerinden yer istasyonuna göndermek

## Projeyi açmak

Depoda sadece kendi yazdığım/ayarladığım dosyalar var (`Core/`, `gimbal_1.ioc`, linker dosyaları). ST'nin hazır kütüphaneleri (`Drivers/`, `Middlewares/`) yer kaplamasın diye eklenmedi:

1. `gimbal_1.ioc` dosyasını STM32CubeMX ile aç → **Generate Code** (eksik `Drivers/` ve `Middlewares/` klasörleri oluşur, `USER CODE` blokları korunur).
2. STM32CubeIDE → *File → Import → Existing Projects into Workspace* → `gimbal_1` klasörünü seç.
3. Build → Run.

## Test modları

`Core/Src/freertos.c` içindeki `SERVO_TEST_MODE`:

| Değer | Davranış |
|---|---|
| 0 | Normal çalışma (PID ile takip) |
| 1 | İki servo ortada (1500 µs) sabit |
| 2 | Sadece pan süpürme (1500 → 1000 → 1500 → 2000 µs) |
| 3 | Sadece tilt süpürme |
| 4 | Sırayla 6 s pan, 6 s tilt (montajlı test) |

Şu an test paketleri ST-Link sanal COM portundan alınıyor (`#define LINK_UART huart2`). ESP32-CAM bağlanınca `huart1`'e (PA9/PA10) çevrilecek.
