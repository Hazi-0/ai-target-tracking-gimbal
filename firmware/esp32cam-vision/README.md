# ESP32-CAM Görüntü Kartı

Kameradan görüntü alıp Edge Impulse ile eğitilmiş FOMO modeliyle hedefi bulan ve hedefin konumunu UART üzerinden STM32'ye gönderen yazılım buraya gelecek.

**Görevler:**
- Kamerayı başlatmak ve düşük çözünürlükte görüntü almak
- Modeli çalıştırıp hedefin merkezini (x, y) ve güven değerini bulmak
- Sonucu protokol paketine çevirip göndermek (bkz. `docs/protocol.md`)
