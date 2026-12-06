# ESP32-CAM Görüntü Kartı

Kameradan görüntü alıp Edge Impulse ile eğitilmiş FOMO modeliyle hedefi bulan ve hedefin konumunu UART üzerinden STM32'ye gönderen yazılım.

**Görevler:**
- Kamerayı başlatmak ve düşük çözünürlükte görüntü almak
- Modeli çalıştırıp hedefin merkezini (x, y) ve güven değerini bulmak
- Sonucu protokol paketine çevirip göndermek (bkz. `docs/protocol.md`)

## Şu ana kadar

[`esp32cam_test/`](esp32cam_test): ilk kamera testi (Arduino IDE, esp32 core 4.0.0, kart: *AI Thinker ESP32-CAM*).
PSRAM'i kontrol eder, kamerayı başlatır (GC2145 sensör donanımsal JPEG yapmadığı için RGB565, 320×240), sensör kimliğini yazar ve saniyede bir kare alıp Serial Monitor'e (115200) bilgi basar.

Not: Kartın kamerası RHYX M21-45 (GC2145), yaygın OV2640 değil.
