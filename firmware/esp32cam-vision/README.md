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

[`esp32cam_web/`](esp32cam_web): Wi-Fi üzerinden görüntü ve veri toplama aracı.
ESP32-CAM, Wi-Fi'a istasyon olarak bağlanır ve 80. portta bir web sunucusu açar:
- `/`: veri toplama sayfası. Görüntü sürekli yenilenir, **Kaydet** butonu (ya da boşluk tuşu) o anki kareyi `hedef_001.jpg`, `hedef_002.jpg`... olarak indirir.
- `/foto`: tek JPEG. `/stream`: MJPEG canlı akış. `/eski`: canlı akış sayfası.

GC2145 donanımsal JPEG yapmadığı için kareler `frame2jpg` ile yazılımla JPEG'e çevriliyor (2–4 kare/sn).
Kullanmadan önce kodun başındaki `WIFI_ADI` ve `WIFI_SIFRE` satırlarını doldurun. Ağ **2.4 GHz** olmalı (iPhone hotspot'unda "Uyumluluğu En Üst Düzeye Çıkar" açık olmalı).

[`esp32cam_fomo/`](esp32cam_fomo): FOMO modeli ESP32-CAM üzerinde. Kare 96×96'ya "squash" ile küçültülür (eğitimdeki gibi), model çalışır, topun merkezi, güven değeri ve süre Serial Monitor'e (115200) yazılır. Gerekli kütüphane: Edge Impulse'tan indirilen Arduino kütüphanesi `gimbal_top_ye_il_inferencing` (.zip, Sketch → Include Library → Add .ZIP Library).

[`esp32cam_fomo_web/`](esp32cam_fomo_web): Aynı model + Wi-Fi. Tarayıcıda kamera karesi, modelin bulduğu merkez ve modele giren 96×96 görüntü canlı görünür; **Kaydet** (boşluk tuşu) yeni veri için kareyi indirir. Kullanmadan önce `WIFI_ADI` ve `WIFI_SIFRE` satırlarını doldurun.
