# Yapay Zekâ Destekli Hedef Tespit ve Takip Gimbalı

> 🚧 **Geliştirme devam ediyor.** Bu repo şu an projenin iskeleti; kodlar adım adım eklenecek.

Kameranın gördüğü hedefi yapay zekâ ile bulan ve iki eksenli bir gimbal ile hedefi görüntünün ortasında tutmaya çalışan küçük bir sistem. Fikir, İHA'lardaki elektro-optik gimballerin çok küçük ve basit bir versiyonunu sıfırdan kurmak.

Sistemi bilerek iki karta böldüm: biri sadece görüntüyle, diğeri sadece kontrolle ilgileniyor. Aralarındaki haberleşmeyi de kendi tasarladığım bir paket protokolüyle yapıyorum.

## Mimari

```
┌──────────────────────┐   UART (CRC'li paket)   ┌─────────────────────────┐
│   Görüntü kartı      │ ──────────────────────▶ │   Kontrol kartı         │
│   ESP32-CAM          │   hedef x, y, güven     │   STM32 NUCLEO-F401RE   │
│   Edge Impulse FOMO  │                         │   FreeRTOS + PID        │
└──────────────────────┘                         └───────┬─────────┬───────┘
                                                   PWM   │         │  USB (UART)
                                              ┌──────────▼───┐ ┌───▼──────────────┐
                                              │ Pan / Tilt   │ │ Python yer       │
                                              │ servolar     │ │ istasyonu        │
                                              └──────────────┘ └──────────────────┘
```

1. **ESP32-CAM** kameradan görüntü alır, Edge Impulse ile eğitilmiş FOMO modeliyle hedefi bulur ve hedefin konumunu gönderir.
2. **STM32**, gelen paketi doğrular (CRC), hedefin görüntü merkezine olan uzaklığını hata olarak alır ve pan/tilt eksenleri için ayrı PID döngüleri çalıştırır.
3. **Servolar** PWM ile sürülür ve kamerayı hedefe doğru çevirir.
4. **Yer istasyonu** (Python) STM32'den gelen telemetriyi (hedef konumu, hata, FPS) canlı gösterir.

## Donanım

| Parça | Görev |
|---|---|
| STM32 NUCLEO-F401RE | Kontrol kartı (FreeRTOS, PID, PWM) |
| ESP32-CAM | Görüntü alma ve nesne tespiti |
| 2 × MG90S servo + pan-tilt kit | 2 eksenli gimbal |
| FTDI USB-TTL | ESP32-CAM programlama |
| MPU6050 *(opsiyonel)* | Platform hareketini telafi etmek için IMU |
| 5V 2A harici besleme | Servolar ve ESP32-CAM |

## Planlanan pin kullanımı (STM32F401RE)

| Görev | Çevre birimi | Pin |
|---|---|---|
| Pan servo | TIM3 CH1, 50 Hz PWM | PA6 |
| Tilt servo | TIM3 CH2, 50 Hz PWM | PA7 |
| ESP32-CAM bağlantısı | USART1 (DMA) | PA9 / PA10 |
| Yer istasyonu | USART2 (ST-Link VCP) | PA2 / PA3 |
| MPU6050 *(opsiyonel)* | I2C1 | PB8 / PB9 |

## Repo yapısı

```
firmware/
  stm32-control/     → STM32CubeIDE projesi (FreeRTOS, PID, servo, UART)
  esp32cam-vision/   → ESP32-CAM tarafı (kamera + Edge Impulse modeli)
ground-station/      → Python yer istasyonu
docs/                → protokol tanımı, şemalar, ölçümler
```

## Yol haritası

- [ ] STM32: CubeMX kurulumu, FreeRTOS iskeleti, TIM3 PWM, USART1/2
- [ ] UART paket protokolü (preamble + CRC) ve PC'den test
- [ ] Hedef görüntülerini toplama ve etiketleme
- [ ] Edge Impulse ile FOMO modelini eğitme
- [ ] Pan-tilt montajı ve servo sürme
- [ ] ESP32-CAM'i çalıştırma ve modeli gömme
- [ ] İki kartı UART ile birleştirme
- [ ] PID ayarı ve kararlı takip
- [ ] Python yer istasyonu
- [ ] Ölçümler: FPS, uçtan uca gecikme, takip hatası
- [ ] Demo videosu
- [ ] *(Bonus)* MPU6050 ile stabilizasyon

## Ölçümler

Proje bittiğinde burada FPS, uçtan uca gecikme ve takip hatası değerleri olacak.
