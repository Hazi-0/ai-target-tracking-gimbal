# Adım Adım: Kurulumdan Bugüne

Bu dosya, projeyi sıfırdan nasıl kurduğumu ve şu ana kadar geldiğim aşamayı adım adım anlatıyor. Her adımda **ne yaptığımı**, **neden öyle yaptığımı** ve **karşılaştığım hataları ve çözümlerini** yazdım. Fotoğraflar ilgili adımın hemen altında.

Daha ayrıntılı, saat saat tutulmuş ham notlar: [gelistirme-gunlugu.md](gelistirme-gunlugu.md)

## İçindekiler

0. [Malzemeler ve yazılım ortamı](#0-malzemeler-ve-yazılım-ortamı)
1. [UART paket protokolü](#1-uart-paket-protokolü)
2. [STM32CubeMX ile proje iskeleti](#2-stm32cubemx-ile-proje-iskeleti)
3. [PWM'i servosuz doğrulama](#3-pwmi-servosuz-doğrulama)
4. [STM32'nin UART'tan paket alması](#4-stm32nin-uarttan-paket-alması)
5. [PID kontrol döngüsü](#5-pid-kontrol-döngüsü)
6. [Servoları harici 5V ile çalıştırma](#6-servoları-harici-5v-ile-çalıştırma)
7. [Pan-tilt kitinin montajı](#7-pan-tilt-kitinin-montajı)
8. [ESP32-CAM: ortam ve bağlantı](#8-esp32-cam-ortam-ve-bağlantı)
9. [ESP32-CAM'e ilk kod yükleme](#9-esp32-came-ilk-kod-yükleme-denemeleri)
10. [ESP32-CAM ilk görüntü testi](#10-esp32-cam-ilk-görüntü-testi)
11. [Görüntüyü tarayıcıda canlı görmek (Wi-Fi)](#11-görüntüyü-tarayıcıda-canlı-görmek-wi-fi)
12. [Veri toplama aracı](#12-veri-toplama-aracı-fomo-eğitimine-hazırlık)
13. [Gerçek veri toplama ve veri setini temizleme](#13-gerçek-veri-toplama-ve-veri-setini-temizleme)
14. [Etiketleme: klasik görüntü işlemeyle cevap anahtarı + elle kontrol](#14-etiketleme-klasik-görüntü-işlemeyle-cevap-anahtarı--elle-kontrol)
15. [Edge Impulse ve FOMO: eğitime hazırlık](#15-edge-impulse-ve-fomo-eğitime-hazırlık)
16. [Eğitim sonuçları (ilk eğitim)](#16-eğitim-sonuçları-ilk-eğitim)
17. [Modeli ESP32-CAM'e gömme ve canlı test](#17-modeli-esp32-came-gömme-ve-canlı-test)
18. [Şu anki durum ve sıradakiler](#18-şu-anki-durum-ve-sıradakiler)
19. [Hata özet tablosu](#19-hata-özet-tablosu)

---

## 0. Malzemeler ve yazılım ortamı

**Donanım**

| Parça | Görev |
|---|---|
| STM32 NUCLEO-F401RE | Kontrol kartı (FreeRTOS, PID, PWM) |
| ESP32-CAM (AI Thinker) + RHYX M21-45 kamera (GC2145 sensör) | Görüntü alma, nesne tespiti |
| 2 × MG90S servo + metal pan-tilt kit | 2 eksenli gimbal |
| FT232RL USB-TTL dönüştürücü | ESP32-CAM'e kod yükleme |
| 2 × 400 delikli breadboard, jumper kablolar | Bağlantılar |
| Elektrolitik kondansatör seti (470 µF kullanıldı) | Servo ani akımlarını yumuşatma |
| Telefon şarj aleti + ucu kesilmiş USB kablo | Servolar için harici 5V |
| MPU6050 *(ileride, opsiyonel)* | Stabilizasyon |

**Yazılım**

- **STM32CubeMX** (ayrı uygulama) + **STM32CubeIDE 2.x**: STM32 projesi
- **Docklight**: seri port terminali (paket gönderme / okuma)
- **Python 3 + pyserial**: PC'den test paketi gönderme ([send_packets.py](../ground-station/tools/send_packets.py))
- **Arduino IDE 2.3.11** + **esp32 by Espressif Systems 4.0.0**: ESP32-CAM

**Kullandığım Nucleo pinleri**

| Görev | Çevre birimi | Pin |
|---|---|---|
| Pan servo | TIM3 CH1, 50 Hz PWM | PA6 (D12) |
| Tilt servo | TIM3 CH2, 50 Hz PWM | PA7 (D11) |
| ESP32-CAM bağlantısı | USART1 + DMA | PA9 (D8) / PA10 (D2) |
| PC / yer istasyonu | USART2 (ST-Link sanal COM) | PA2 / PA3 |

![NUCLEO-F401RE pin diyagramı](nucleo-f401re-pinout.png)

---

## 1. UART paket protokolü

**Ne yaptım:** ESP32-CAM'in STM32'ye göndereceği hedef paketinin formatını belirledim.
**Neden:** İki kartın kodu da bu formata bağlı. Önce bunu sabitleyince STM32 tarafını kamera hazır olmadan PC'den sahte paketlerle test edebildim.

12 baytlık paket (little-endian, 115200 baud, bir paket ≈ 1 ms):

| Bayt | Alan | Değer |
|---|---|---|
| 0–1 | Başlangıç | `0xAA 0x55` |
| 2 | Mesaj tipi | `0x01` = hedef verisi |
| 3 | Uzunluk | `6` |
| 4–5 | x | 0–1000 |
| 6–7 | y | 0–1000 |
| 8 | Güven | 0–100 (`0` = hedef yok) |
| 9 | Kare sayacı | her pakette +1 |
| 10–11 | CRC | CRC-16/CCITT-FALSE (bayt 2–9) |

Kararlarım:
- **Başlangıç baytları:** Bir bayt kayarsa paket başı yeniden bulunabilsin.
- **CRC-16:** Servo kablolarının yarattığı gürültüde çoklu bit hatalarını CRC-8'den çok daha iyi yakalıyor, maliyeti sadece 1 bayt.
- **0–1000 ölçeği:** Kamera çözünürlüğü değişse de STM32 kodu değişmesin.
- **Güven = 0 → hedef yok:** Ayrı bir mesaj tipine gerek kalmadan servolar son konumda tutuluyor.
- **Kare sayacı:** Kayıp paketi ve donmuş görüntüyü fark etmek için.

Ayrıntı: [docs/protocol.md](../docs/protocol.md)

---

## 2. STM32CubeMX ile proje iskeleti

**Ne yaptım:** NUCLEO-F401RE için `gimbal_1` projesini oluşturdum.
- Sistem saati 84 MHz.
- **TIM3**: Prescaler 83, Period 19999 → 1 tick = 1 µs, periyot 20 ms (50 Hz). Böylece Pulse değeri doğrudan mikro saniye cinsinden servo darbesi oluyor (1000–2000, orta 1500). CH1 → PA6, CH2 → PA7.
- **USART1** 115200 (PA9/PA10), RX için DMA2 Stream2 **Circular**.
- **USART2** 115200 (ST-Link sanal COM portu).
- **FreeRTOS (CMSIS_V2)**.
- **SYS Timebase = TIM1**: SysTick'i FreeRTOS kullandığı için HAL'in zaman tabanını başka bir timer'a aldım.

**Hata 1: CubeIDE'nin yeni proje sihirbazında CubeMX seçeneği yoktu.**
Projeyi IDE'den açınca `.ioc` dosyası ve `Core/`, `Drivers/` klasörleri olmadan, boş bir proje oluştu.
- *Sebep:* STM32CubeIDE 2.x sürümlerinde CubeMX artık IDE'nin içinde değil, ayrı bir uygulama olarak kullanılıyor. Sihirbazda sadece Empty / C / C++ / CMake seçenekleri var.
- *Çözüm:* Ayarları ayrı STM32CubeMX'te yaptım (Toolchain = STM32CubeIDE), kodu ürettim ve IDE'ye *File → Import → Existing Projects into Workspace* ile aldım.

**Ayar kontrolünde düzelttiklerim:**
1. FreeRTOS (CMSIS_V2) açılmamıştı → açtım.
2. USART1 ve DMA2 Stream2 kesme önceliği 0'dı. FreeRTOS fonksiyonu çağıran kesmelerin önceliği 5 veya daha büyük olmalı (`configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5`), yoksa `configASSERT`'te kilitleniyor → 5 yaptım.
3. *Project Manager → Thread-safe Settings → Enable multi-threaded support* işaretlendi (FreeRTOS ile `printf`/`malloc` güvenli olsun diye).

| | |
|---|---|
| ![Saat ayarı](adim2-03-cubemx.png) Saat ayarı (84 MHz) | ![Pinout](adim2-04-cubemx.png) Pinout görünümü |
| ![SYS timebase](adim2-05-cubemx.png) SYS: Timebase = TIM1 | ![TIM3 parametreleri](adim2-06-cubemx.png) TIM3: PSC 83, ARR 19999, Pulse 1500 |
| ![TIM3 kanalları](adim2-07-cubemx.png) TIM3: CH1/CH2 PWM | ![USART1 NVIC](adim2-08-cubemx.png) USART1 kesmeleri (öncelik sonra 5 yapıldı) |
| ![USART1 DMA](adim2-09-cubemx.png) USART1_RX DMA, Circular | ![DMA](adim2-11-cubemx.png) DMA ayarları |
| ![Code generator](adim2-12-cubemx.png) Code Generator | ![Project Manager](adim2-13-cubemx.png) Proje adı ve Toolchain |

---

## 3. PWM'i servosuz doğrulama

**Ne yaptım:** Servolar henüz elime geçmediği için PWM'i servosuz doğruladım.
- `main.c` → `USER CODE BEGIN 2` içinde iki kanal için `HAL_TIM_PWM_Start` (PWM, scheduler başlamadan bir kez açılıyor).
- `freertos.c` → `StartDefaultTask` içinde `servo_set_us()` ile 1500 → 1000 → 1500 → 2000 µs süpürme. Fonksiyon değeri 1000–2000 ile sınırlıyor ki servo mekanik sınıra zorlanmasın.
- Döngüye `HAL_GPIO_TogglePin(LD2)` ekledim: yeşil LED yanıp sönüyorsa task çalışıyor demek.
- Debug'da *Live Expressions*'a `htim3.Instance->CCR1` / `CCR2` ekleyip değerlerin 1500 → 1000 → 1500 → 2000 değiştiğini izledim.

**Hata 2: Debug/Run'a basınca "Unable To Launch" hatası.**
- *Sebep:* CubeMX'ten import edilen projede IDE'nin henüz "son çalıştırma" kaydı yok. Araç çubuğundaki ▶ düğmesi neyi başlatacağını bilmiyor.
- *Çözüm:* İlk seferde *Run → Debug Configurations → STM32 C/C++ Application → gimbal_1 Debug → Debug* ile elle başlattım. Sonraki seferlerde düğme son yapılandırmayı hatırlıyor.

Sonuç: Proje derlendi, karta yüklendi, LED yanıp sönüyor ve CCR değerleri doğru değişiyor.

<img src="adim3a-led-kanit.jpeg" alt="Nucleo üzerinde yanıp sönen LD2" width="420">
---

## 4. STM32'nin UART'tan paket alması

**Ne yaptım:** `protocol.c/.h` ile paket ayrıştırıcıyı ve `commTask`'ı yazdım.
- Ayrıştırıcı bayt bayt çalışan bir durum makinesi: BAŞLANGIÇ1 → BAŞLANGIÇ2 → TİP → UZUNLUK → VERİ → CRC. Bayt kayarsa bir sonraki `AA 55`'te kendini toparlıyor.
- **DMA dairesel tampon (64 bayt) + `HAL_UARTEx_ReceiveToIdle_DMA`:** CPU her baytta kesilmiyor. Kesme sadece `commTask`'ı uyandırıyor (`osThreadFlagsSet`), ayrıştırma task içinde yapılıyor.
- UART hatasında (`HAL_UART_ErrorCallback`) alım yeniden başlatılıyor. Yoksa tek bir gürültü baytı alımı kalıcı durdurabilir.

**Masaüstü testi:** `protocol.c`'yi PC'de gcc ile derleyip Python'un ürettiği paketlerle besledim.
- CRC kontrol değeri ("123456789" → `0x29B1`) C ve Python'da aynı.
- Başta çöp bayt, araya fazladan `AA` ve bozuk CRC olan 12 paketten 11'i doğru okundu, bozuk olan reddedildi.

**Hata 3: USB-TTL dönüştürücü o an elimde yoktu.**
- *Çözüm:* Nucleo'daki ST-Link'in sanal seri portunu (USART2) kullandım. USART2'ye RX DMA (DMA1 Stream5, Circular) ekledim ve önceliği 5 yaptım. Hangi UART'tan okunacağını tek satırla seçilebilir yaptım: `#define LINK_UART huart2`. ESP32-CAM bağlanınca bu `huart1` olacak.

**Hata 4: Kod parçalarını freertos.c'ye eklerken yapılan hatalar.**
- `RX_DMA_SIZE` iki kez tanımlanmıştı.
- `USER CODE BEGIN FunctionPrototypes` satırı iki kez yazılmıştı (CubeMX yeniden üretirken blokları karıştırabilir).
- `StartCommTask` içi boş kalmıştı, yani paketler hiç okunmayacaktı.
- Callback'ler hâlâ `huart1` kullanıyordu, yani USART2'den gelen veri task'ı uyandırmayacaktı.
- *Çözüm:* Dosyanın tamamı kontrol edilip düzeltildi. *Ders:* şablondan parça yapıştırırken her parçanın doğru `USER CODE` bloğuna ve bir kez gittiğini kontrol etmek.

**Hata 5: Docklight'ta paket gönderince STM32 hiç tepki vermedi.**
- *Sebep:* Dizi HEX yerine ASCII metin olarak gönderilmişti (`AA 55 ...` karakterleri). İçinde gerçek `0xAA` baytı olmadığı için ayrıştırıcı hiçbir şey görmedi.
- *Çözüm:* Docklight *Send Sequences*'e dizileri **HEX** modunda girdim:
  - `AA 55 01 06 F4 01 F4 01 5A 00 7C 69` → x=500, y=500, güven=90
  - `AA 55 01 06 64 00 84 03 4B 01 FF 01` → x=100, y=900, güven=75
  - `AA 55 01 06 E8 03 00 00 00 02 22 9F` → hedef yok
  - Bozuk CRC testi: ilk paketin son baytı `00`

Sonuç: Doğru paketler okundu, bozuk CRC'li paket reddedildi ve hata sayacı arttı. Gönderimden cevaba ~10–15 ms.

![Docklight test sonucu](adim4b-02-docklight-sonuc.png)

---

## 5. PID kontrol döngüsü

**Ne yaptım:** `pid.c/.h` ve 50 Hz çalışan `controlTask`'ı yazdım.
- Hata: `hata_x = x − 500`, `hata_y = y − 500` (500 = görüntü merkezi).
- Pan ve tilt için ayrı PID. Servo komutu **artımlı**: `yeni = eski + düzeltme`, sonuç 1000–2000 µs ile sınırlı.
- Ölü bölge ±15: merkeze çok yakınken servo titremesin.
- `PAN_DIR` / `TILT_DIR` = ±1: servo ters dönerse tek satırla çevrilir.
- Güven = 0 (hedef yok): servo yerinde kalır, I terimi sıfırlanır.
- `commTask` son hedefi kritik bölgede ortak değişkene yazıyor, `controlTask` oradan kopyalıyor. Böylece yarım güncellenmiş veri okunmuyor ve USART2'ye tek bir task yazıyor.
- Başlangıç kazançları: kp = 0.02, ki = 0, kd = 0.005, adım sınırı 20 µs.

**Tasarım notu:** Komut artımlı olduğu için P terimi konumu kendisi biriktiriyor ve kalıcı hatayı zaten sıfırlıyor. Bu yüzden I başlangıçta 0. Kodda hazır, gerekirse açılacak.

**PC simülasyonu** (kamera 10 Hz, 1 kare gecikme): x = 800 → 677 (0,5 s) → 562 (1,5 s) → 514 (3 s'de ölü bölgede durdu). Salınım ya da aşma yok.

**Docklight testi:**
- `hedef yok` → pan = tilt = 1500, servolar yerinde.
- x = 100, y = 900 → `err_x = -400`, `err_y = 400`. Pan her satırda 80 azaldı, tilt 80 arttı (0,02 × 400 = 8 µs/adım × 10 adım). Hesapla birebir aynı.
- Pan 1000'de, tilt 2000'de sınırda durdu.
- Paket geldikten ~60 ms sonra ilk tepki.

![PID Docklight testi](adim5-01-pid-docklight.png)

---

## 6. Servoları harici 5V ile çalıştırma

**Neden harici besleme:** İki MG90S hareket ederken birlikte 0,5–1 A çekebiliyor (kilitlenince tek başına ~0,7 A). Nucleo'nun 5V'u USB'den geliyor; bu akımda gerilim düşüp kart resetlenir. Bu yüzden servolar ayrı bir 5V kaynaktan beslenmeli ve GND'ler ortak olmalı.

**Hata 6: Malzeme listesinde harici güç kaynağı yoktu.**
- *Çözüm:* Eski bir USB kablosunun ucunu kestim. Kırmızı (+5V) ve siyah (GND) telleri soyup jumper'lara sardım ve bantladım. Beyaz/sarı veri tellerini ayrı ayrı bantladım. Kaynak olarak telefon şarj aletini kullandım.
- Servo ani akımları için raylar arasına **470 µF** elektrolitik kondansatör koydum (uzun bacak +, kısa bacak −).

**Bağlantı:**
- Breadboard **+ rayı** (kırmızı çizgi): şarj kırmızısı, servoların kırmızısı, kondansatörün uzun bacağı.
- **− rayı** (mavi çizgi): şarj siyahı, servoların kahverengisi, kondansatörün kısa bacağı, Nucleo GND'ye giden kablo.
- Sinyaller: pan turuncu → D12 (PA6), tilt turuncu → D11 (PA7).
- + ray Nucleo'ya bağlanmaz.

**Hata 7: Breadboard'da raylar ile ortadaki ızgara karıştı.**
Bazı kablolar raylar yerine ortadaki harfli/numaralı deliklere takılmıştı. Ayrıca bir yerde + ve − aynı numaralı satırın a ve b deliklerine takılmıştı.
- *Sebep:* Breadboard'da aynı numaralı satırın a–e delikleri içeriden birbirine bağlı. Yani a30 ve b30 aynı nokta. + ve − buraya takılırsa doğrudan **kısa devre** olur. Ortadaki delikler raylarla da bağlı değil.
- *Çözüm:* Güç vermeden fark edildi. Bütün güç kabloları ortadan çıkarılıp doğrudan raylara takıldı. *Ders:* İki farklı sinyal asla aynı numaralı satırın a–e deliklerine takılmaz.

<img src="adim3b-02-kablo-duzeltildi.jpeg" alt="Kablo hazırlığı" width="420">
| | |
|---|---|
| ![Güç rayı](adim3b-03-breadboard-guc.jpeg) | ![Düzeltilmiş bağlantı](adim3b-08-duzeltilmis.jpeg) |
| ![Düzeltilmiş bağlantı](adim3b-09-duzeltilmis.jpeg) | ![Düzeltilmiş bağlantı](adim3b-010-duzeltilmis.jpeg) |

**Test modları:** `freertos.c`'ye `SERVO_TEST_MODE` ekledim (PID çıktısını eziyor, normal moda dönmek tek rakam):

| Mod | Davranış |
|---|---|
| 0 | Normal PID |
| 1 | İki servo ortada (1500 µs) |
| 2 | Sadece pan süpürme (1500 → 1000 → 1500 → 2000, 1,5 s arayla) |
| 3 | Sadece tilt süpürme |
| 4 | Sırayla 6 s pan, 6 s tilt |

**Sonuçlar:**
- Mod 1: Pan servo ortaya gelip durdu. Isınma, koku ya da vızıltı yok.
- Mod 2: Pan kolu iki yana yaklaşık eşit açıyla gidip geliyor.
- Mod 3: Tilt süpürüyor, pan 1500'de sabit. İki servo aynı 5V'tan çalışırken Nucleo resetlenmedi.

<img src="adim3b-11-servo-kol.jpeg" alt="Servo kolu" width="420">
| Pan süpürme (mod 2) | Tilt süpürme (mod 3) |
|---|---|
| <img src="adim3b-12-pan-supurme.gif" alt="Pan süpürme videosu" width="300"> | <img src="adim3b-14-tilt-supurme.gif" alt="Tilt süpürme videosu" width="300"> |
| ![Pan](adim3b-13-pan-supurme-kareler.jpg) | ![Tilt](adim3b-15-tilt-supurme-kareler.jpg) |

---

## 7. Pan-tilt kitinin montajı

**Kit:** Metal kısa U braket, uzun U braket, servo tutucu (taban) braketi, vidalar/somunlar/pullar, 2 × MG90S.

**Nasıl birleştirdim:**
- Montajdan önce iki servoyu mod 1 ile **ortaya (1500 µs)** aldım. Böylece iki yönde eşit hareket alanı kalıyor.
- İki U braketi kollarından üst üste bindirip bir tarafta cıvata + somunla birleştirdim. Bu birleşim tilt ekseninin **menteşesi**.
- Tilt servoyu karşı taraftaki birleşime yerleştirdim. Servo mili cıvatayla aynı çizgide.
- Pan servo altta, tilt çerçevesi üstte.
- Vidalar: sivri uçlu küçük vidalar plastiğe (servo kolu, servo kulakları), düz cıvata + somun metal-metale (menteşe), pul sürtünmeyi azaltmak için.

**Hata 8: Montaj videolarındaki beyaz disk servo kolu bende yoktu.**
- *Çözüm:* Disk yerine elimdeki çarpı/çift kolu braketin deliklerine vidaladım.

**Hata 9: Sivri vidalar servo kolunun deliklerine girmiyordu.**
- *Sebep:* Kol delikleri kasten vidadan dar. Sivri (kendinden kılavuzlu) vida itilerek değil, **döndürülerek** plastiğe kendi dişini açıyor.
- *Çözüm:* Vidayı kol deliğine bastırıp tornavidayla sıkıca döndürdüm. İlk gece olmadı, ertesi gün dinlenmiş kafayla tekrar deneyip montajı bitirdim.

| | |
|---|---|
| ![Kit parçaları](adim3b-16-pan-tilt-kit-parcalar.jpeg) Kit parçaları | ![U braketler](adim3b-17-u-braketler-birlesik.jpeg) Birleştirilmiş U braketler |
| ![Tilt servo ve çerçeve](adim3b-18-tilt-servo-ve-cerceve.jpeg) Tilt servo ve çerçeve | ![Monte edilmiş kit](adim3b-26-pan-tilt-monte.jpeg) Monte edilmiş kit |
| ![Nucleo pinleri](adim3b-23-nucleo-pinler.jpeg) Nucleo: D11, D12, GND | ![Breadboard güç](adim3b-24-breadboard-guc.jpeg) Breadboard güç rayları |

<img src="adim3b-25-genel-duzen.jpeg" alt="Genel düzen" width="420">
**Hata 10: Montajlı hâlde servolar hareket etmedi, vızıldadı.**
- *Sebep:* Menteşe cıvatası çok sıkıydı. Servo çerçeveyi döndüremeyip zorlanıyordu.
- *Çözüm:* Menteşe somununu gevşettim. Servoları elle çevirmedim, hareketi kodla yaptırdım. Servoyu elle çevirmek dişlileri zorlar.
- Mod 4 ile montajlı test başarılı: Önce bütün çerçeve pan ekseninde dönüyor, sonra iç U braket menteşe etrafında eğiliyor.

| Mod 4 montajlı test (video) | Mod 4 montajlı test (kareler) |
|---|---|
| <img src="adim3b-30-mod4-test.gif" alt="Mod 4 montajlı test videosu" width="300"> | ![Mod 4 montajlı test](adim3b-31-mod4-test-kareler.jpg) |

**Açık iş: Tilt servonun gövdesi sabit değil.**
Tilt hareketinde braketi döndürmek yerine servonun kendi gövdesi dönüyor. Çünkü sadece kolu bağlı, gövdesi hiçbir yere sabitlenmemiş.
- *Kural:* Her servonun gövdesi sabit parçaya, kolu hareket eden parçaya bağlanır.
- *Yapılacak:* Tilt gövdesi kulak deliklerinden kısa U'nun yan koluna vidalanacak (ya da kelepçelenecek). Bu, PID ayarından önce yapılmalı.

---

## 8. ESP32-CAM: ortam ve bağlantı

### 8a. Arduino IDE kurulumu
- Arduino IDE 2.3.11'i kurdum.
- *File → Preferences → Additional boards manager URLs* alanına Espressif'in ESP32 adresini ekledim.
- *Boards Manager*'dan **esp32 by Espressif Systems 4.0.0**'ı kurdum.
- Kart: **AI Thinker ESP32-CAM**.

### 8b. Donanımı tanıma
- ESP32-CAM'de USB'li programlama alt kartı (**ESP32-CAM-MB**) yok. Kod yüklemek için harici USB-TTL (FT232RL) gerekiyor.
- Kamera modülü **RHYX M21-45 = GC2145** sensör (yaygın OV2640 değil). GC2145 donanımsal JPEG yapmıyor (RGB565/YUV veriyor). Bu yüzden kamera ayarları buna göre seçilmeli. Edge Impulse zaten RGB kullandığı için sorun değil.
- Kamera şeridini FPC konnektörüne taktım: kilit kapağını kaldırdım, şeridi temas çizgileri doğru yöne bakacak şekilde sonuna kadar ittim, kilidi kapattım ve hafifçe çekerek kontrol ettim.

| | |
|---|---|
| ![ESP32-CAM, FTDI, kamera](adim6b-01-esp32cam-ftdi-kamera.jpeg) ESP32-CAM, FT232RL, kamera | ![Pin yazılı yüz](adim6b-02-esp32cam-kamera-yuzu.jpeg) Pin yazılarının olduğu yüz |

<img src="adim6b-03-kamera-takildi.jpeg" alt="Kamera takıldı" width="420">
### 8c. FT232RL ↔ ESP32-CAM bağlantısı
- FT232RL jumper'ı **3.3V**'ta (ESP32 pinleri 5V'a dayanıklı değil).
- FTDI **TX → U0R**, FTDI **RX → U0T** (çapraz), **GND → GND**.
- ESP32-CAM'in gücü FTDI'dan değil, breadboard'daki harici 5V'tan: **5V → + ray**, **GND → − ray**. FTDI'ın 3.3V çıkışı kamera + Wi-Fi için zayıf kalıyor.
- Programlama modu: **IO0 → GND** köprüsü. Yükleme bitince köprü çıkarılıp RST'ye basılıyor.
- FTDI'ın VCC, CTS, DTR pinleri boş.

**Dikkat edilen nokta:** Nucleo'da GND sanılan **CN6 pin 8 aslında VIN**. GND pinleri: CN6 pin 6–7, CN7 pin 8, CN10 pin 20 ve D13'ün yanındaki GND.

| | |
|---|---|
| ![Nucleo GND işaretli](adim6b-04-nucleo-baglanti-isaretli.png) Nucleo GND pinleri | ![Bağlantı şeması](adim6b-05-ftdi-esp32cam-baglanti.png) FT232RL ↔ ESP32-CAM şeması |
| ![Kablolama](adim6b-06-kablolama-1.jpeg) Kablolama | ![FTDI tarafı](adim6b-07-kablolama-ftdi.jpeg) FT232RL tarafı |

<img src="adim6b-08-kablolama-esp32.jpeg" alt="ESP32-CAM tarafı" width="420">
---

## 9. ESP32-CAM'e ilk kod yükleme denemeleri

**Test kodu:** [esp32cam_test.ino](../firmware/esp32cam-vision/esp32cam_test/esp32cam_test.ino)
PSRAM'i kontrol ediyor, kamerayı başlatıyor (RGB565, 320×240) ve sensör kimliğini yazıyor (GC2145 için 0x2145 bekleniyor). Sonra saniyede bir kare alıp boyutunu ve ortadaki pikselin değerini Serial Monitor'e (115200) basıyor.
Derleme başarılı: 397 595 bayt (%12).

**Hata 11: FT232RL bilgisayarda COM portu olarak görünmedi.**
Arduino'da sadece COM3 ve COM4 vardı (ikisi de bilgisayarın Bluetooth portları). FTDI'ın LED'i yanıyordu.
- *Sebep:* Kullandığım USB kablo **sadece şarj** kablosuydu, veri telleri yoktu.
- *Çözüm:* Nucleo'nun veri taşıyan mini-USB kablosunu kullandım. FTDI **COM6** olarak göründü.

**Hata 12: "Failed to connect to ESP32: Invalid head of packet (0xFF)".**
Serial Monitor'de de sürekli anlamsız karakter akıyordu.
Kontrol ettiklerim: pin sırası doğru, ESP32-CAM elektrik alıyor (RST'ye basınca akış duruyor), Upload Speed 115200.
- *Sebep:* Bu ESP32-CAM kopyasında, flaş LED'li sıranın **en ucundaki "GND" pini aslında hiçbir yere bağlı değil**. FTDI'ın GND'si bu pine takılıydı, yani FTDI ile ESP32'nin ortak toprağı yoktu ve FTDI sinyal yerine gürültü okuyordu.
- *Çözüm:* FTDI GND kablosunu breadboard'un **− rayına** taşıdım. Sonuç: `Connected to ESP32 on COM6 — Chip type: ESP32-D0WDQ6 (revision v1.1)`.
- *Ders:* Pin üzerinde "GND" yazması o pinin gerçekten bağlı olduğunu göstermiyor. ESP32-CAM'de güvenli GND, 5V'un yanındaki GND.

**Hata 12b: Bağlandıktan sonra "Invalid head of packet (0x65)".**
- *Sebep:* "Connecting..." çıktıktan sonra RST'ye ikinci kez basmıştım. Kart yükleme ortasında yeniden başladı (0x65 = açılış yazısındaki "e" harfi).
- *Çözüm:* RST'ye sadece Upload'dan önce bir kez basmak. Bağlantı kurulunca dokunmamak.

**Hata 12c: Yükleme %7,2'de "No more data to read from the serial port" ile koptu.**
Bu denemede bootloader, bölümleme tablosu ve boot_app0 yazılıp doğrulandı. Asıl program yazılırken bağlantı koptu.
- *Muhtemel sebep:* Flash'a yazma kartın en çok akım çektiği an. Telefon şarj aleti + breadboard + ince jumper'larla gerilim anlık düştü ya da bir kablo oynadı.

**Hata 13: FT232RL aşırı ısındı (bozuldu sandım).**
Bir sonraki denemede FTDI çok ısındı. Pinlerine hiçbir kablo takılı değilken bile, USB'ye takıldığı anda ısınmaya devam etti. O gece kartın içten hasar gördüğünü düşünüp bıraktım.
- *Muhtemel sebep:* GND kablosu breadboard'a taşınırken bir an **+ rayına (5V)** değdi ya da yanlış sütuna girdi.
- *Ertesi gün yaptığım test (loopback):* FTDI'ın **TX ile RX pinini birbirine bağlayıp** Docklight'tan yazı gönderdim. Kart sağlamsa gönderdiği her şeyi kendi kendine geri okur. "aaaaaaaaaaaaaa" üç kez gönderildi, üçü de 8–17 ms içinde aynen geri geldi. Yani USB tarafı ve TX/RX hattı **çalışıyor**. Testin ortasında bir kez "General I/O error" çıktı ama o, kabloyu benim çekmemden kaynaklanıyordu.
- *Sonuç:* FTDI ısınıyor ama çalışıyor. Bu yüzden onu **gözetim altında, kısa süreli** kullanmaya karar verdim: kod yüklemeden önce derlemeyi FTDI takılı değilken yapıyorum, yükleme biter bitmez FTDI'ı çıkarıyorum.
- *Ders:* Kablo taşırken **her şeyin fişi çekili** olmalı ve kablonun girdiği sütun (kırmızı + / mavi −) mutlaka kontrol edilmeli. Bunun için bir **multimetre** alınacak.

![FTDI loopback testi](adim9-01-ftdi-loopback.png)

**Yedek planlar (gerekmedi ama hazırdı):**
- Nucleo'nun ST-Link sanal COM portunu USB-seri çevirici olarak kullanmak: F401'i RESET'te tutup (CN6 RESET → GND) ESP32'nin U0T'sini D1'e, U0R'sini D0'a bağlamak.
- **ESP32-CAM-MB** (CH340C'li USB programlama alt kartı): ESP32-CAM bu kartın üstüne oturuyor, tek bir USB kablosuyla hem besleniyor hem programlanıyor. Üstündeki IO0 düğmesi köprüye de gerek bırakmıyor.

### 9b. Sadeleştirilmiş bağlantıyla başarılı yükleme

%7'de kopma ve ısınma, breadboard'da çok fazla şey bağlıyken olmuştu (servolar, Nucleo, adaptör, ESP32 hepsi aynı raylarda). Bu yüzden **servo ve Nucleo bağlantılarını tamamen söktüm**. Breadboard'da sadece kod yükleme için gerekenleri bıraktım:
- Şarj adaptöründen gelen **+ / −** (5V)
- **470 µF / 16V** kondansatör. 16V'luk kondansatör 5V için uygun, çünkü gerilim değeri kullanılan gerilimden yüksek olmalı. Adaptör QC3.0 destekliyor ama 9/12V'a çıkması için telefonla "konuşması" gerekiyor. Kesik kablonun veri telleri bağlı olmadığından çıkış hep 5V kalıyor.
- ESP32-CAM'in **5V/GND**'si (sarı/siyah)
- FTDI'ın **GND**'si (kahverengi, − rayında)

FTDI tarafında: kahverengi **en sağdaki GND**'de, yeşil **TX**, mavi **RX**, jumper **3.3V**'ta. DTR, VCC ve CTS boş.

> ℹ️ **Bilgi kutusu: TX ve RX çapraz bağlanır.** FTDI **TX → U0R**, FTDI **RX → U0T**. Bir cihazın "ağzı" (TX) diğerinin "kulağına" (RX) gider. FTDI'ın GND'si alt sıradaki en sağ pin (sıra: DTR, RX, TX, VCC, CTS, GND).

| | |
|---|---|
| ![Sade breadboard](adim9-02-sade-breadboard.jpeg) Sadece adaptör, kondansatör ve ESP32 gücü kaldı | ![Sade kablolama](adim9-03-sade-kablolama.jpeg) Sade kablolama |

<img src="adim9-04-sade-kablolama.jpeg" alt="FTDI bağlantısı" width="420">
**Yükleme sırası** (bunu her yüklemede uyguluyorum):
1. Kodu FTDI takılı değilken **✓ (Verify)** ile derle. Derleme sadece bilgisayarda yapılan bir çeviri, karta bir şey gönderilmiyor.
2. **IO0–GND köprüsünü** tak.
3. Adaptörü prize, sonra FTDI'ı bilgisayara tak. Port: **COM6**.
4. ESP32'de **RST'ye bir kez** bas, hemen **Upload**'a bas. "Connected" yazınca hiçbir şeye dokunma.
5. "Hard resetting via RTS pin" yazınca köprüyü çıkar ve **RST**'ye bas. Kod çalışmaya başlar.

> ℹ️ **Bilgi kutusu: IO0 köprüsü.** ESP32 IO0 pinine sadece açılış anında bakıyor. Bu yüzden köprüyü kart çalışırken çıkarmak zarar vermez.

**Sonuç:**
```
Writing at 0x000711b0 [==============================] 100.0% 228271/228271 bytes...
Wrote 397744 bytes (228271 compressed) at 0x00010000 in 20.8 seconds (152.7 kbit/s).
Hash of data verified.
Hard resetting via RTS pin...
```
"Hash of data verified", yazılan verinin bir parmak iziyle (hash) kontrol edildiğini ve eksiksiz olduğunu gösteriyor. Önceki %7 kopmasının asıl nedeni muhtemelen kalabalık bağlantı ve kablo oynamasıydı.

![Yükleme başarılı](adim9-05-yukleme-basarili.png)

---

## 10. ESP32-CAM ilk görüntü testi

IO0 köprüsünü çıkarıp RST'ye bastım ve Serial Monitor'ü **115200**'de açtım:
```
Kare 6: 320x240, 153600 bayt, orta piksel=0x7AB5
Kare 7: 320x240, 153600 bayt, orta piksel=0x9AB5
Kare 8: 320x240, 153600 bayt, orta piksel=0x9AB5
Kare 9: 320x240, 153600 bayt, orta piksel=0x7AB5
Kare 10: 320x240, 153600 bayt, orta piksel=0x39B5
```
- **320x240:** Her kare 320 piksel genişliğinde, 240 piksel yüksekliğinde.
- **153600 bayt = 320 × 240 × 2:** Her piksel 2 bayt (**RGB565**: 5 bit kırmızı, 6 bit yeşil, 5 bit mavi). Gözümüz yeşile daha duyarlı olduğu için yeşile bir bit fazla veriliyor.
- **Orta piksel değeri değişiyor:** Sensör gerçekten ışık görüyor.
- Başlangıç satırları ("test basladi", "Sensor PID") görünmedi, çünkü Serial Monitor'ü açmam o satırlardan sonraya denk geldi. Kareler geldiğine göre kamera başarıyla başlatılmıştı.

![İlk kareler](adim10-01-ilk-kareler.png)

> ℹ️ **Bilgi kutusu: ESP32'ye nasıl bağlandık?**
> **FTDI**, bilgisayarın USB'sini ESP32'nin anladığı **UART**'a çeviren bir tercüman (Windows'ta **COM6**). UART iki kabloyla çalışır: **TX** (gönder) ve **RX** (al). Saat kablosu yok, iki taraf hızda önceden anlaşıyor (**115200 baud**). Sinyaller GND'ye göre ölçüldüğü için **ortak GND** şart. ESP32'nin içindeki **bootloader** her açılışta IO0'a bakıyor. IO0 GND'deyse UART'tan yeni program bekliyor.

> ℹ️ **Bilgi kutusu: Kameradaki 3 protokol**
> | Protokol | Nerede | Ne taşıyor |
> |---|---|---|
> | UART | ESP32 ↔ bilgisayar | Serial Monitor yazıları |
> | SCCB (I2C benzeri) | ESP32 ↔ kamera | Ayarlar ve sensör kimliği |
> | DVP (8 bit paralel) | Kamera → ESP32 | Görüntünün kendisi |

**Önemli:** Projenin son halinde görüntü bilgisayara **gitmeyecek**. Yapay zekâ modeli (FOMO) ESP32'nin içinde çalışacak. STM32'ye UART ile sadece hedefin koordinatlarını taşıyan **12 baytlık** protokol paketi gidecek. Wi-Fi görüntüsü sadece benim kontrol etmem ve eğitim fotoğrafı toplamam için bir araç.

**Kod:** [esp32cam_test.ino](../firmware/esp32cam-vision/esp32cam_test/esp32cam_test.ino)

---

## 11. Görüntüyü tarayıcıda canlı görmek (Wi-Fi)

**Amaç:** Kameranın gördüğünü bilgisayarda canlı izlemek.
**Yol:** Kamera →(DVP)→ ESP32 → JPEG'e sıkıştırma →(Wi-Fi)→ telefon hotspot'u →(Wi-Fi)→ bilgisayar → tarayıcı.

**Neden Wi-Fi?** Bir kareyi UART'tan göndermek ham haliyle 13 saniye sürerdi ve FTDI ısınıyordu. Wi-Fi'da kod bir kez yüklendikten sonra FTDI'a gerek kalmıyor, ESP32 gücünü breadboard'dan alıyor.

**Kod:** [esp32cam_web.ino](../firmware/esp32cam-vision/esp32cam_web/esp32cam_web.ino). Wi-Fi adı ve şifresi kodun en üstüne yazılıyor. Depodaki sürümde bu satırlar boş bırakıldı.

### 11a. Kod ne yapıyor?

| Kütüphane | Görev |
|---|---|
| `esp_camera.h` | Kamera sürücüsü |
| `img_converters.h` | `frame2jpg`: RGB565 kareyi yazılımla JPEG'e çevirir (GC2145 kendisi JPEG yapamıyor) |
| `WiFi.h` | Wi-Fi'a bağlanma |
| `WebServer.h` | 80. portta çalışan HTTP sunucusu |

**setup():**
1. Kamera başlatılıyor (ayarlar Adım 10'daki gibi). Tek fark `CAMERA_GRAB_LATEST`: her zaman en yeni kare alınıyor, böylece canlı görüntüde gecikme azalıyor.
2. `WiFi.mode(WIFI_STA)`: ESP32 kendi ağını kurmuyor, var olan bir ağa katılıyor (**istasyon modu**).
3. `WiFi.setSleep(false)`: Wi-Fi'ın enerji tasarrufu için uyuması engelleniyor, yoksa görüntü takılıyor.
4. Ağ taraması ve Türkçe harf önlemi (Hata 14'ten sonra eklendi).
5. `WiFi.begin()` ile bağlanılıyor. 20 saniyede bağlanamazsa hata ve durum kodu yazılıyor.
6. Telefonun verdiği **IP adresi** yazdırılıyor.
7. `server.on(...)` ile hangi adreste hangi fonksiyonun çalışacağı belirleniyor:

| Adres | Ne yapıyor |
|---|---|
| `/` | Veri toplama sayfası (Hata 15'ten sonra ana sayfa oldu) |
| `/foto` | Tek bir JPEG |
| `/stream` | Canlı MJPEG akışı |
| `/eski` | İlk yazdığım canlı akış sayfası |

**loop():** `server.handleClient()` gelen isteklere bakıyor.

**tekFoto():** Kare al → `frame2jpg(fb, 80, ...)` ile JPEG yap (80 = kalite) → kare belleğini geri ver → JPEG'i gönder → `free(jpg)`. Belleği serbest bırakmazsak birkaç dakikada dolar ve ESP32 çöker.

**akis():** Önce `multipart/x-mixed-replace; boundary=kare` başlığını gönderiyor. Anlamı: "Sana çok sayıda resim göndereceğim, her yenisi öncekinin yerine geçsin." Sonra tarayıcı bağlı kaldığı sürece kare al → JPEG (kalite 70) → gönder döngüsü dönüyor. Her 20 karede bir hızı Serial Monitor'e yazıyor.

### 11b. Ağa bağlanma ve karşılaştığım sorunlar

**Sorun: Dosya açılamadı ("Yol yok").** File → Open'a sadece `Desktop\gimbal\...` yazmıştım. *Çözüm:* Tam yolu yazmak: `C:\Users\User\Desktop\gimbal\esp32cam_web\esp32cam_web.ino`.

**Sorun: Bulunduğum yerdeki ortak ağ kullanılamadı.**
- Bağlandıktan sonra tarayıcıda giriş sayfası açan ağlara **captive portal** deniyor. ESP32'nin tarayıcısı olmadığı için bu sayfayı geçemez.
- Ortak ağlar güvenlik için cihazların birbirini görmesini de engelliyor (**istemci izolasyonu**). ESP32 bağlansa bile bilgisayar ona ulaşamazdı.
- *Çözüm:* Telefonun **hotspot'u**. ESP32 ve bilgisayar aynı hotspot'a bağlanıyor.

**Sorun: Bilgisayar hotspot'a bağlanamadı ("Bağlanıyor... Ağ gereksinimleri denetleniyor" ekranında takıldı).** Hotspot'un adında Türkçe "Ç" harfi vardı ve "Uyumluluğu En Üst Düzeye Çıkar" ayarı kapalıydı. Eski kaydı unutup yeniden bağlanınca bilgisayar internete bağlandı.

**Hata 14: ESP32 Wi-Fi'a bağlanamadı.**
```
Kamera hazir
Wi-Fi'a baglaniyor........................................
HATA: Wi-Fi'a baglanamadi. Ag adi/sifre dogru mu? Ag 2.4 GHz mi?
```
- *Sebep:* ESP32 sadece **2.4 GHz** Wi-Fi'ı görebiliyor. iPhone hotspot'u normalde 5 GHz'de yayın yapıyor ve **"Uyumluluğu En Üst Düzeye Çıkar"** ayarı kapalıydı.
- *Teşhis için koda eklenenler:*
  - Bağlanmadan önce görülen bütün ağların listesi (aranan ağın yanına `<-- BU` yazılıyor) ve hata durumunda **durum kodu** (1 = ağ bulunamadı, 4 = şifre reddedildi).
  - Telefonun adını değiştiremedim, ağ adında "Ç" kaldı. Telefon bu harfi koddakinden farklı baytlarla yazıyor olabilir diye, Türkçe harfleri yok sayarak karşılaştıran bir `sadeceAscii()` fonksiyonu eklendi.
- *Çözüm:* Telefonda Uyumluluk ayarını **açmak**. Kodu yükledim ve ESP32 bağlandı:

| | |
|---|---|
| ![Kod yükleme](adim11-01-web-yukleme.png) Kodun yüklenmesi (1,1 MB, 65 saniye) | ![Wi-Fi bağlandı](adim11-02-wifi-baglandi.png) Serial port: ağ taraması ve "Baglandi!" |

<img src="adim11-03-baglandi-ip.png" alt="Serial port: IP adresi" width="420">

iPhone hotspot'u kendini sürekli duyurmadığı için tarama listesinde çıkmadı, ama adını bilen cihaz bağlanabiliyor.

**Küçük sorun: "waiting for download".** IO0 köprüsü hâlâ takılıyken RST'ye bastığımda ekranda `boot:0x3 (DOWNLOAD_BOOT ...) waiting for download` yazdı. Kart bootloader'da yeni kod bekliyordu. *Çözüm:* Yükleme bitince köprüyü çıkarıp RST'ye basmak.

### 11c. Sonuç: canlı görüntü

> ℹ️ **Bilgi kutusu: Tarayıcı ESP32'ye nasıl bağlanır?**
> Hotspot küçük bir yerel ağ kuruyor ve cihazlara **IP adresi** veriyor (ESP32: **172.20.10.2**). Tarayıcıya `http://172.20.10.2` yazınca tarayıcı ESP32'nin **80. portundaki** web sunucusuna "bana ana sayfayı ver" (**HTTP GET**) diyor, ESP32 de bir HTML sayfası gönderiyor. Canlı görüntüde (**MJPEG**) ESP32 bağlantıyı açık tutup art arda JPEG gönderiyor, tarayıcı da her yenisini öncekinin yerine koyuyor. "Güvenli değil" uyarısı şifresiz **http** kullanıldığı için çıkıyor.

Görüntü tarayıcıya net geldi, saniyede **2–4 kare**.

> ℹ️ **Bilgi kutusu: Neden yavaş, sorun olur mu?** GC2145 JPEG yapamadığı için her kareyi işlemci yazılımla sıkıştırıyor ve zamanın çoğu burada gidiyor. Bu takibi etkilemeyecek: Wi-Fi görüntüsü sadece fotoğraf toplamak ve kontrol etmek için bir geliştirme aracı. Son sistemde model küçük bir kareye doğrudan bellekte bakacak, JPEG ve Wi-Fi kullanılmayacak.

| | |
|---|---|
| ![İlk canlı görüntü](adim11-04-ilk-canli-goruntu.png) Tarayıcıda ilk canlı görüntü | ![Akış hızı](adim11-05-akis-hizi.png) Akış hızı: 2–4 kare/sn |

Canlı görüntü ekran kaydı:

<img src="adim11-06-canli-goruntu.gif" alt="Tarayıcıda ESP32-CAM canlı görüntüsü" width="480">

---

## 12. Veri toplama aracı (FOMO eğitimine hazırlık)

**Plan:** **Edge Impulse** üzerinde **FOMO** (Faster Objects, More Objects) modeli eğitmek. FOMO, ESP32 gibi küçük kartlarda bile çalışabilen, küçük ve hızlı bir nesne bulma modeli. Adımlar:
1. Hedefin 80–100 fotoğrafını toplamak.
2. Her fotoğrafta hedefin etrafına kutu çizmek (**etiketleme**).
3. Edge Impulse'ta modeli eğitmek.
4. Modeli ESP32'ye gömmek.

**Hedef seçimi:** **Renkli top veya küçük oyuncak.** Arka plandan net ayrılan, tek renkli bir nesneyi model en kolay öğrenir. İnsan yüzü daha etkileyici bir demo olurdu ama daha çok fotoğraf gerektirir, ışık ve açı değişince de zorlanabilir.

**Araç:** Web sayfasına bir **Kaydet** butonu eklendi. Butona ya da klavyedeki boşluk tuşuna basınca o anki kare `hedef_001.jpg`, `hedef_002.jpg` gibi isimlerle bilgisayarın **İndirilenler** klasörüne iniyor.

**Hata 15: Kayıt sayfası açılmadı (ERR_CONNECTION_TIMED_OUT).**
Ana sayfadaki "Veri toplama" bağlantısına basınca sekme sadece döndü, sonunda "Bu siteye ulaşılamıyor" çıktı. Canlı görüntü de yavaşladı.
- *Sebep:* ESP32'deki web sunucusu **aynı anda tek bir iş yapabiliyor**. Ana sayfadaki canlı akış (`akis()` döngüsü) sunucuyu sürekli meşgul ettiği için yeni isteğe cevap verilemedi. Sekme değişince de ESP32, tarayıcının gittiğini hemen fark etmedi ve akışı göndermeye devam etti.
- *Çözüm:*
  - Ana sayfa (`/`) artık doğrudan **kayıt sayfası**. Bu sayfa sürekli açık bir akış kullanmıyor, JavaScript ile `/foto`'yu tekrar tekrar istiyor. Böylece her istek kısa sürüyor ve sunucu kilitlenmiyor.
  - Akış döngüsü artık veri gönderilemediği anda (`client.write` eksik yazınca) duruyor.
- *Ders:* Bu kodlarda dosyayı Arduino'da kapatıp yeniden açmak gerekiyor, yoksa dışarıdan yapılan değişiklik görünmüyor.

> ℹ️ **Bilgi kutusu: Tek kasiyerli market.** `WebServer` aynı anda tek bir isteğe bakıyor. Bitmeyen bir akış, kasiyeri sonsuza kadar meşgul eden bir müşteri gibi, arkadaki istekler zaman aşımına uğruyor. Kısa `/foto` istekleri ise her seferinde sırayı boşaltıyor.

**Sonuç:** Kaydet ile 13 deneme fotoğrafı (her biri 8–13 KB) İndirilenler'e indi. Bu fotoğraflar sadece aracı denemek içindi, gerçek hedef değildi. **Eğitimde kullanılmayacak.**

![Kaydet çalışıyor](adim12-01-kaydet-calisiyor.png)

**Gerçek veri toplama için plan:**
- 80–100 fotoğraf. Yakın (30 cm), orta (60 cm) ve uzak (1–1,5 m) mesafelerden.
- Top resmin ortasında, köşelerinde ve kenarlarında olacak.
- Farklı arka planlar (masa, duvar, yer) ve farklı ışıklar (gündüz, lamba).
- Kamera sabit, top hareketli. Bulanık çıkmaması için top dururken çekilecek.
- Ayrıca içinde top olmayan 10–15 "boş sahne" fotoğrafı.
- Lens sabit odaklı, 30 cm'den yakın nesneler bulanık çıkıyor.

---

## 13. Gerçek veri toplama ve veri setini temizleme

**Amaç:** Modelin "yeşil top"u öğrenmesi için çok sayıda ve **çeşitli** fotoğraf toplamak. Model sadece gösterdiğim şeyden öğreniyor ve her zaman **en kolay ipucuna** tutunuyor. O yüzden fotoğrafların birbirinden farklı olması, sayılarının çok olmasından daha önemli.

**Nasıl topladım:** Bölüm 12'deki kayıt sayfasıyla. Kamera sabit, top hareketli. Her karede boşluk tuşuna basıp kaydettim. Fotoğrafların hepsi 320x240.

**1. tur: 112 fotoğraf**

<img src="adim13-01-veri-ilk-tur.jpg" alt="İlk tur fotoğraflarından bir bölüm" width="640">

Top üç farklı arka planda (duvar, kot, mor kumaş) net ayrılıyordu. Ama dört eksik vardı:
1. **Neredeyse her karede elim vardı.** Model "top = yanında el olan şey" diye öğrenebilirdi ve masadaki tek başına topu bulamazdı.
2. **Çok yakın karelerde top aşırı pozlanmıştı.** Top bembeyaz olmuş ya da kadrajdan taşmıştı. Bu kareler modele yanlış bilgi verirdi.
3. **Uzaktan çekim azdı.** Uzaktaki küçük topu tanıması için uzak kareler de lazım.
4. **Hiç topsuz sahne yoktu.** Model "burada top yok" durumunu da görmeli, yoksa her yeşilimsi şeye "top" diyebilir. Buna **yanlış alarm (false positive)** deniyor.

**2. tur: 54 fotoğraf.** Top masada, **elsiz**, farklı mesafe ve konumlarda. Gri zeminde uzaktan çekilmiş küçük toplar da var.

<img src="adim13-02-veri-elsiz.jpg" alt="İkinci tur: elsiz ve uzak çekimler" width="640">

**3. tur: 9 fotoğraf.** İçinde top olmayan boş sahneler.

<img src="adim13-03-topsuz-sahneler.jpg" alt="Topsuz sahneler" width="360">

**Temizlik:**
- Aşırı pozlanmış ya da bozuk 7 fotoğrafı ayırdım.
- Turlar aynı isimle başladığı için dosya adları çakışıyordu (`hedef_031.jpg` ile `hedef_031 (1).jpg` farklı fotoğraflar). Bozuk olanları isimle değil, küçük görüntüleri karşılaştırarak buldum.
- Bir fotoğrafın iki kopyası vardı, birini çıkardım.
- Çıkarılanları silmedim, ayrı bir klasöre (`_cikarilanlar`) taşıdım. Gerekirse geri alınabilir.

**Sonuç:** **167 fotoğraf**. 157'sinde top var, 10'u topsuz. Hepsi 320x240, kopya yok.

**Fotoğraf çeşitliliği neden önemli? (Aşırı öğrenme)**
- **El:** Her fotoğrafta el olsaydı, model eli topun parçası sanabilirdi.
- **Mesafe:** Yakında top büyük, uzakta küçük görünüyor. İkisini de görmeli.
- **Boş sahne:** "Top yok" örnekleri yanlış alarmı azaltıyor.
- **Işık ve arka plan:** Topun rengi ışıkla değişiyor. Model bu değişimi görmezse yeni bir odada şaşırır.
- Eğitim fotoğraflarında mükemmel olup yeni görüntüde kötü çalışan modele **aşırı öğrenme (overfitting)** deniyor. Yani model öğrenmemiş, ezberlemiş oluyor. Çeşitlilik bunun en iyi ilacı.

---

## 14. Etiketleme: klasik görüntü işlemeyle cevap anahtarı + elle kontrol

> **Bu adım eğitim değil.** Burada henüz hiçbir yapay zekâ (makine öğrenmesi) kullanılmadı. Yapılan iş, modelin öğreneceği **cevap anahtarını** hazırlamak. Taslağı **klasik görüntü işleme** (renk eşiği) çıkardı, sonra ben tek tek kontrol edip hatalıları düzelttim. Model (FOMO) ancak bu cevap anahtarı hazır olduktan sonra eğitilecek (bölüm 15).

### 14a. Etiketleme nedir, neden gerekiyor?
Model "top" kelimesinin ne demek olduğunu bilmiyor. Ona her fotoğrafta **doğru cevabı** göstermek gerekiyor. Topun etrafına bir dikdörtgen çizip adını `top` koyuyorum. Bu dikdörtgene **bounding box (sınırlayıcı kutu)** deniyor. Kutu dört sayıdan oluşuyor: sol üst köşenin x'i ve y'si, genişlik ve yükseklik.
- Etiketli fotoğraf, cevap anahtarı olan bir soru gibi. Model eğitimde tahmin yapıyor, cevap anahtarıyla karşılaştırıyor, yanlışsa kendini düzeltiyor.
- Topsuz fotoğraflara kutu çizilmiyor. Onların cevabı "burada top yok". Bu da öğretici bir örnek.
- Edge Impulse'ta etiketleme yöntemi **Bounding boxes (object detection)** seçildi. Diğer seçenek (tek etiket) sadece "resimde top var/yok" der. Bize ise topun **yeri** lazım, çünkü gimbal topu ortaya getirmeye çalışacak.

### 14b. Neden kutuları elle değil, görüntü işlemeyle çizdik?
- 157 fotoğrafa tek tek kutu çizmek çok uzun sürer ve yorucu olduğu için hata yapmaya açıktır.
- Topumuz **tek renkli ve arka plandan farklı renkte** (açık yeşil). Böyle bir nesneyi basit bir renk kuralı çoğu fotoğrafta doğru bulabiliyor.
- Böylece kutuların çoğu otomatik çıktı. Bana sadece **kontrol etmek ve hatalıları düzeltmek** kaldı.

### 14c. Renk kuralı nasıl çalışıyor?
1. Bilgisayar her pikseli **RGB** olarak tutar: kırmızı, yeşil, mavi, her biri 0–255. Ama "yeşil"i RGB'de tarif etmek zor, çünkü ışık değişince üç sayı birden değişiyor.
2. O yüzden her piksel **HSV**'ye çevrildi:
   - **H (Hue, renk tonu):** Rengin kendisi, bir açı olarak (kırmızı ≈ 0, yeşil ≈ 60–90…).
   - **S (Saturation, doygunluk):** Rengin ne kadar canlı olduğu. Gri ve beyaz için düşük.
   - **V (Value, parlaklık).**
   Işık değişince en çok V değişiyor, H pek değişmiyor. Bu yüzden rengi ayırmak HSV'de daha kolay.
3. Kural: **"H yeşil aralığında (38–95) ve S yeterince yüksekse, bu piksel top olabilir."**
4. Bu piksellerin oluşturduğu **en büyük leke** bulundu ve çevresine kutu çizildi.
5. **Ek kural:** Yakın çekimlerde top aşırı pozlanıp beyazlaşıyordu ve ilk kural bunu kaçırıyordu. Bu yüzden ikinci bir kural eklendi: **"yeşil kanal kırmızıdan belirgin fazlaysa (G − R > 12) yine top say."**

**Sonuç:** 167 fotoğrafın 154'ünde kutu çıktı. Kutusuz kalanların çoğu zaten topsuz sahnelerdi.

<img src="adim14-01-otomatik-kutular.jpg" alt="Renk kuralıyla çizilen otomatik kutulardan bir bölüm" width="800">

*Bu örneklerde de bazı hatalar görünüyor: 030, 034, 051 gibi beyazlaşmış toplarda kutu küçük kalmış ya da kaymış.*

### 14d. Elle kontrol (insan kontrolü)
Edge Impulse'ın **Data acquisition** sayfasında bütün fotoğrafları tek tek açıp kutulara baktım. **11 fotoğrafta kutu yanlıştı.**

**Hata 16: Renk kuralı aşırı ışıkta beyaza kayan topu bulamadı.**
- **Belirti:**
  - 8 fotoğrafta kutu topun sadece küçük bir parçasını, çoğunlukla alt kenarını sarıyordu: 061, 059, 051, 046, 034, 030, 028, 012_1.
  - 3 fotoğrafta hiç kutu yoktu: 058, 043, 033.
- **Sebep:** Bu fotoğrafların hepsinde top, ışık fazla geldiği için **bembeyaz** görünüyor. Beyaz bir pikselin doygunluğu (S) neredeyse sıfır, yani renk tonu da (H) anlamsız. Kural sadece topun hâlâ yeşil kalan kenarını yakaladı, ya da hiçbir şey bulamadı. Eklediğim ek kural yarı-beyazı yakalıyor ama tam beyazı yakalayamıyor. Çünkü tam beyaz bir piksel topun mu, elimin mi, duvarın mı, **renge bakarak anlaşılmıyor**. Bunu ayırt etmek için **şekli** görmek gerekiyor.
- **Çözüm:** 11 kutu, ızgaralı görüntü üzerinde topun kenarları ölçülerek **elle yeniden çizildi**. Edge Impulse'ta güncellendi ve tekrar kontrol edildi.

| Renk kuralının çizdiği (hatalı) | Düzeltilmiş |
|---|---|
| <img src="adim14-02-hatali-kutular.jpg" alt="Hatalı otomatik kutular" width="420"> | <img src="adim14-03-duzeltilmis-kutular.jpg" alt="Düzeltilmiş kutular" width="420"> |

<details>
<summary>Edge Impulse'ta hatalı bulduğum kutuların ekran görüntüleri (11 adet)</summary>

| | |
|---|---|
| ![hedef_061](adim14-ei-hata-061.jpg) hedef_061: kutu sadece alt kısımda | ![hedef_059](adim14-ei-hata-059.jpg) hedef_059: çok küçük kutu |
| ![hedef_058](adim14-ei-hata-058.jpg) hedef_058: kutu yok | ![hedef_051](adim14-ei-hata-051.jpg) hedef_051: çok küçük kutu |
| ![hedef_046](adim14-ei-hata-046.jpg) hedef_046: kutu sadece alt kısımda | ![hedef_043](adim14-ei-hata-043.jpg) hedef_043: kutu yok |
| ![hedef_034](adim14-ei-hata-034.jpg) hedef_034: kutu kaymış | ![hedef_033](adim14-ei-hata-033.jpg) hedef_033: kutu yok |
| ![hedef_030](adim14-ei-hata-030.jpg) hedef_030: kutu sadece yeşil kalan kenarda | ![hedef_028](adim14-ei-hata-028.jpg) hedef_028: kutu sadece alt kısımda |
| ![hedef_012_1](adim14-ei-hata-012_1.jpg) hedef_012_1: çok küçük kutu | |

</details>

**İkinci kontrol: 10 hata daha.** Eğitime başlamadan önce 167 fotoğrafın **hepsi**, test grubu da dahil, tekrar tek tek kontrol edildi. İlk kontrolde test grubundaki fotoğraflara bakmamıştım. Bu kontrolde **10 hatalı kutu daha** çıktı: 013_1, 027, 029 (kutu yoktu), 045, 052, 064, 065, 079, 110, 056. Çoğu test grubundaydı. Sebep yine aynıydı: top beyaza kaymış, kural sadece yeşil kalan alt kısmı kutulamış. Bunlar da elle düzeltildi.

| İkinci kontrol: hatalı | İkinci kontrol: düzeltilmiş |
|---|---|
| <img src="adim14-04-son-kontrol-hatali.jpg" alt="İkinci kontrolde bulunan hatalı kutular" width="420"> | <img src="adim14-05-son-kontrol-duzeltilmis.jpg" alt="İkinci kontrolde düzeltilen kutular" width="420"> |

**Toplam:** Renk kuralının çizdiği kutulardan **21'i** elle düzeltildi. Son durumda **158 fotoğrafta `top` kutusu** var, **9 fotoğraf** topsuz sahne. *Ders:* Test grubundaki etiketler de eğitim grubundakiler kadar önemli. Sınavın cevap anahtarı yanlışsa, modelin aldığı not da yanlış olur.

> ℹ️ **Bilgi kutusu: İnsan kontrolü sistemi otonom olmaktan çıkarır mı?** Hayır. İnsan sadece **eğitim verisinin** hazırlanmasında, bir kez devreye giriyor (**human-in-the-loop etiketleme**: araç taslak çıkarır, insan düzeltir). Eğitilmiş sistem çalışırken kimseye sormadan topu bulacak, servoları da kendisi çevirecek.

> ℹ️ **Bilgi kutusu: Renk kuralı varken neden yapay zekâ?** Renk kuralı kırılgan: beyaza kayan topu kaçırıyor, yeşil bir eşya onu kandırabiliyor. Kural sadece cevap anahtarını hazırlamaya yardım ediyor. Model ise renk, şekil ve çevreye birlikte bakmayı öğreniyor.

**Beyaza kaymanın önüne geçmek için plan:**
1. **Kamera pozlaması:** GC2145'in otomatik pozlaması parlak sahnede fazla ışık alıyor. ESP32 kodunda pozlama hedefi (AE seviyesi) düşürülebilir. Böylece top beyaz değil, yeşil görünür. Bu hem veriyi hem de çalışan sistemi düzeltir.
2. **Işık düzeni:** Topu ışığa karşı (pencere ya da lamba kameraya bakarken) çekmemek.
3. **Eğitimde parlaklık augmentation'ı:** Model hem soluk hem parlak topu görsün.
4. Gerekirse pozlama düzeltildikten sonra 20–30 yeni fotoğraf eklemek.

İlk eğitim şimdiki veriyle yapılacak. Beyaz toplarda hata çıkarsa 1. madde uygulanacak.

---

## 15. Edge Impulse ve FOMO: eğitime hazırlık

**Edge Impulse**, küçük cihazlar için yapay zekâ modelini tarayıcıdan eğitmeyi sağlayan bir site. Sonunda ESP32'ye yüklenebilen bir **Arduino kütüphanesi** veriyor.

**Proje ayarları:**
- **Hedef cihaz: Espressif ESP-EYE.** ESP32-CAM ile aynı çipi kullanıyor. Bu sayede modelin kartta ne kadar hızlı çalışacağı ve ne kadar RAM kullanacağı tahmin edilebiliyor.
- **Etiketleme yöntemi: Bounding boxes (object detection).**
- **133 eğitim / 34 test fotoğrafı.** Model test fotoğraflarını eğitimde görmüyor, sonda onlarla sınanıyor.
- Yükleme ve etiketleme Edge Impulse API'si ile yapıldı. **API anahtarı** projeye tam erişim veren bir şifre, bu yüzden koda ve depoya yazılmadı, gizli bir ortam değişkeninde tutuluyor.

**Impulse (fotoğraftan sonuca giden zincir):**
| Blok | Seçim | Neden |
|---|---|---|
| Giriş | 96x96, Squash | ESP32'nin RAM'i ~520 KB. 96x96 renkli kare ~27 KB tutuyor. Squash kareyi kırpmadan sıkıştırıyor, kenardaki top kaybolmuyor. |
| İşleme | Image, RGB | Topun en güçlü ipucu rengi, o yüzden renkli. |
| Öğrenme | FOMO (MobileNetV2 0.35) | ESP32'ye sığan küçük bir nesne bulma modeli. |

> ℹ️ **Bilgi kutusu: FOMO nasıl çalışıyor?**
> FOMO bir **CNN** (evrişimli sinir ağı). Resmin üzerinde kayan küçük filtrelerle önce kenar ve renk, sonra şekil öğreniyor. Önceden milyonlarca fotoğrafla eğitilmiş **MobileNetV2**'yi temel alıyor (**transfer öğrenme**), bu yüzden 167 fotoğraf yetiyor. Kutu tahmin etmek yerine resmi **12x12 ızgaraya** bölüp her hücre için "top mu, arka plan mı?" diye bakıyor. Top olan hücrelerin merkezi topun **x, y** koordinatını veriyor. Bu koordinat STM32'ye gönderilecek.

**Eğitim ayarları:** 60 epoch, learning rate 0.001, veri çoğaltma (augmentation) açık, int8 quantization (model 4 kat küçülüyor ve hızlanıyor). Sonuç **precision**, **recall** ve **F1** skoruyla ölçülecek.

**Durum:** Veri yüklendi, etiketler iki kez kontrol edilip düzeltildi (158 kutulu, 9 topsuz), impulse kuruldu. **Eğitim henüz başlamadı.**

---

## 16. Eğitim sonuçları (ilk eğitim)

**Ayarlar:** FOMO MobileNetV2 0.35, 96x96 RGB, 60 tur (epoch), learning rate 0.001, int8 quantization.

**Eğitim kaybı:** Kayıp (loss) ilk 10 turda hızla düştü, sonra ~0,1 civarında sabitlendi. Eğitim ve doğrulama eğrileri birbirine yakın kaldı. Bu, modelin ezberlemediğini (aşırı öğrenme olmadığını) gösteriyor.

<img src="adim16-02-kayip-grafigi.png" alt="Eğitim ve doğrulama kaybı" width="640">

**Doğrulama sonucu (int8):** F1 **%91,7**. Arka plan hücrelerinin %100'ü, top hücrelerinin %88'i doğru bulundu.

<img src="adim16-01-confusion-matrix.png" alt="Confusion matrix" width="420">

**Test sonucu (34 fotoğraf, model eğitimde bunları hiç görmedi):**

| Model | Doğru | Başarı |
|---|---|---|
| int8 (ESP32'ye gidecek) | 32 / 34 | %94,1 (F1 0,97) |
| float32 | 34 / 34 | %100 |

<img src="adim16-03-test-sonuclari.jpg" alt="Test fotoğraflarında model sonuçları" width="800">

*Yeşil kutu = etiket, kırmızı nokta = modelin bulduğu merkez ve güven değeri, kırmızı çerçeve = hatalı sonuç.*

**Edge Impulse Model testing örnekleri:** Üst satırda etiket kutusu, alt satırda 96x96 görüntüde modelin bulduğu nokta ve güven değeri var.

<img src="adim16-04-model-testing-ornekler.jpg" alt="Model testing örnekleri" width="800">

> ℹ️ **Bilgi kutusu: Neden kutu değil de nokta?** FOMO topun etrafına kutu çizmiyor, **merkezini** buluyor. 96x96 görüntüyü 12x12 hücreye bölüp her hücre için "top merkezi burada mı?" olasılığını hesaplıyor. Çember eşiği geçen hücrelerin merkezi, yanındaki sayı da güven değeri. Gimbal için zaten sadece merkez gerekiyor.

**Çıkarım 1: FOMO kutunun kenarlarına bakmıyor, sadece kutunun merkezini kullanıyor. Biz hedef takibi yaptığımız için bize sadece merkez önemli.** Servolar, topun merkezini görüntünün merkezine getirmeye çalışacak.

**Çıkarım 2: Işıkta beyazlaşan topta modelin güveni düşüyor (hedef_072: 0,78, hedef_065: hiç bulunamadı). Bu yüzden kameranın pozlamasını düşürmek önemli.**

**Hata 17: int8 modelin test hataları.**
- **hedef_065:** Top beyaza kaymış, model bulamadı. Etiketlemedeki sorunla (Hata 16) aynı sebep.
- **hedef_024:** Topu doğru buldu, ama parmakta ikinci bir yanlış tespit yaptı (güven 0,70).
- *Sebep:* int8'e çevirirken küçük bir doğruluk kaybı oluyor. float32 modelde bu iki hata yok.
- *Plan:* Kamerada pozlamayı düşürmek ve gerekirse beyazlaşan top / el içeren fotoğraf eklemek. ESP32'de güven eşiğini ayarlamak (ör. 0,7 üstünü kabul etmek).

**Hız tahmini:** ESP-EYE'da int8 model kare başına **~979 ms**. Takip için yavaş, ileride iyileştirilecek (daha küçük giriş, ayar).

---

## 17. Modeli ESP32-CAM'e gömme ve canlı test

**Ne yaptım:** Edge Impulse'tan modeli **Arduino kütüphanesi** (int8) olarak indirdim ve ESP32-CAM'de çalıştıran kodu yazdım: [`esp32cam_fomo.ino`](../firmware/esp32cam-vision/esp32cam_fomo/esp32cam_fomo.ino). Kamera karesi eğitimdeki gibi "squash" ile 96x96'ya küçültülüyor, model çalışıyor, sonuç Serial Monitor'e yazılıyor. esp32 core 4.0.0 ile ilk denemede derlendi (478 KB, %15).

<img src="adim17-01-yukleme-basarili.png" alt="FOMO kodunun yüklenmesi" width="640">

**İlk çalışma:** Model ESP32'de kare başına **~790 ms** sürüyor (Edge Impulse tahmini 979 ms idi). Kamerada top yokken "YOK" yazıyor.

<img src="adim17-02-ilk-canli-tahmin.png" alt="Serial Monitor'de ilk canlı tahmin" width="800">

**Tarayıcıda canlı tahmin:** Top kameranın önündeyken de çoğunlukla "YOK" çıktı. Sorunu görmek için modeli Wi-Fi koduyla birleştirdim: [`esp32cam_fomo_web.ino`](../firmware/esp32cam-vision/esp32cam_fomo_web/esp32cam_fomo_web.ino). Solda kamera karesi ve modelin bulduğu merkez, sağda modele giren 96x96 görüntü var.

<img src="adim17-03-tarayici-top-gorulmuyor.png" alt="Tarayıcıda canlı tahmin: top görülmüyor" width="640">

> ℹ️ **Bilgi kutusu: Sorun kodda mı, modelde mi?** Aynı int8 modeli bilgisayarda, tarayıcıdaki 96x96 görüntüyle çalıştırdım: güven **0,17** (eşik 0,5). Eğitim fotoğraflarında aynı model 0,76–1,00 veriyor. Yani ESP32 kodu doğru, sorun modelin bu sahneyi tanımaması.

**Canlı test (kırmızı kazak önünde, 2x hızlı):**

<img src="adim17-04-canli-test-kirmizi-kazak.gif" alt="Canlı test: kırmızı kazak önünde" width="560">

**Canlı test (farklı zeminler, 4x hızlı):**

<img src="adim17-05-canli-test-farkli-zeminler.gif" alt="Canlı test: farklı zeminler" width="640">

**Hata 18: Model yeni ışıkta ve yeni arka planda topu bulamıyor.**
- Top hareketsizken bile sonuç "YOK" ile "TOP 0,50–0,90" arasında gidip geliyor. Bej zeminde daha iyi (0,9+), kırmızı kazak önünde çoğunlukla "YOK".
- **Çıkarım 3: Model eğitimde topun rengine çok bağlı kaldı. Top gündüz nane yeşili RGB≈(209, 233, 223), akşam lambasında sarı-yeşil RGB≈(219, 231, 162) görünüyor, bu yüzden tanıyamıyor → farklı ışıklarda ek veri toplanacak.**
- **Çıkarım 4: Kırmızı, farklı renkli ve karışık arka planlı veri eksik → bu arka planlarla veri eklenecek.**
- *Çözüm (sıradaki):* Tarayıcı sayfasındaki **Kaydet** ile farklı ışık ve zeminlerde yeni fotoğraf toplayıp modeli yeniden eğitmek.

**Hata 19: Hızlı hareket eden top takip edilemiyor.**
- **Çıkarım 5: ESP32'de model ~0,8 sn/kare (saniyede ~1 kare) → hızlı harekette top takip edilemiyor → daha küçük FOMO (0.1) denenecek.** Top yavaş hareket edince sorun olmadan yakalanıyor.
- Tarayıcıdaki görüntü bunun üstüne JPEG sıkıştırma ve Wi-Fi yüzünden daha da yavaş. Son sistemde görüntü gönderilmeyecek, sadece merkez STM32'ye gidecek.

**Kamerayı pan-tilt'e takma:** Yeni veriyi son sistemin bakış açısıyla toplamak için ESP32-CAM'i elde tutmak yerine brakete taktım. Kit içindeki küçük siyah tutucu tilt servonun gövdesine geçirildi, kamera da tutucunun düz ayağına (mercek dışarı) bantlandı. Böylece tilt servo dönünce kamera da yukarı aşağı eğilecek (servolu test henüz yapılmadı). Şimdilik bantla geçici; çift taraflı köpük bant ve kablo bağıyla sağlamlaştırılacak.

<img src="adim17-06-kamera-montaj.jpg" alt="ESP32-CAM pan-tilt braketinde" width="420">

> ℹ️ **Bilgi kutusu: Montajda dikkat.** Kit metal olduğu için kartın altındaki pinler brakete değmemeli (araya bant). Kablolar gevşek bırakılmalı. Kamera yönü veri toplanmadan önce sabitlenmeli, çünkü model o yönde görmeyi öğrenecek.

---

## 18. Şu anki durum ve sıradakiler

| Adım | Durum |
|---|---|
| UART paket protokolü | ✅ |
| CubeMX iskeleti (FreeRTOS, TIM3 PWM, USART1/2, DMA) | ✅ |
| PWM servosuz doğrulama | ✅ |
| UART'tan paket alma + CRC | ✅ |
| PID döngüsü (servosuz) | ✅ |
| Servoları harici 5V ile sürme | ✅ |
| Pan-tilt montajı | 🟡 Kamera tilt servoya geçici olarak bantlandı, kalıcı sabitleme yapılacak |
| ESP32-CAM ortam + bağlantı | ✅ |
| ESP32-CAM'e kod yükleme | ✅ |
| İlk görüntü | ✅ |
| Görüntüyü tarayıcıda görmek (Wi-Fi) | ✅ |
| Veri toplama aracı | ✅ |
| Hedef fotoğraflarını toplama (167 fotoğraf) | ✅ |
| Etiketleme (renk kuralı + elle kontrol, 21 düzeltme) | ✅ |
| Edge Impulse projesi + impulse (96x96 RGB, FOMO) | ✅ |
| Edge Impulse FOMO eğitimi (test int8 %94,1) | ✅ İlk eğitim |
| Modeli ESP32-CAM'e gömme (~0,8 sn/kare) | ✅ Çalışıyor, canlı testte hatalar var |
| Farklı ışık ve arka planlarla ek veri + yeniden eğitim | ⏳ Sıradaki |
| Hız iyileştirmesi (FOMO 0.1) ve pozlama ayarı | ⏳ |
| ESP32-CAM → STM32 UART paketi | ⏳ |
| İki kartı birleştirme | ⏳ |
| Servolarla PID ayarı | ⏳ |
| Python yer istasyonu | ⏳ |
| Ölçümler (FPS, gecikme, takip hatası) | ⏳ |
| Demo + rapor | ⏳ |
| *(Bonus)* MPU6050 stabilizasyon | ⏳ |

---

## 19. Hata özet tablosu

| # | Hata | Sebep | Çözüm |
|---|---|---|---|
| 1 | CubeIDE'de CubeMX seçeneği yok | CubeIDE 2.x'te CubeMX ayrı uygulama | Ayrı CubeMX + IDE'ye import |
| 2 | "Unable To Launch" | İlk çalıştırma kaydı yok | Debug Configurations'tan elle başlatma |
| 3 | USB-TTL yok | Malzeme eksikliği | ST-Link sanal COM (USART2) + `LINK_UART` |
| 4 | freertos.c birleştirme hataları | Yanlış/çift `USER CODE` blokları | Tam dosya kontrolü |
| 5 | Docklight'a tepki yok | Paket ASCII gönderildi | HEX modunda gönderme |
| 6 | Harici güç kaynağı yok | Listede unutulmuş | Kesilmiş USB kablo + şarj aleti + 470 µF |
| 7 | Breadboard kısa devre riski | a–e deliklerinin bağlı olduğu bilinmiyordu | Güç kablolarını raylara taşıma |
| 8 | Disk servo kolu yok | Kitte yok | Çarpı/çift kol kullanma |
| 9 | Vida kola girmiyor | Sivri vida döndürülerek girer | Bastırıp döndürme |
| 10 | Montajlı servolar vızıldadı | Menteşe çok sıkı | Somunu gevşetme, elle çevirmeme |
| — | Tilt gövdesi dönüyor | Gövde sabit değil | **Açık:** gövde brakete sabitlenecek |
| 11 | FTDI COM portu yok | Sadece şarj eden kablo | Veri kablosu |
| 12 | Yükleme 0xFF hatası | Uçtaki "GND" pini bağlantısız | FTDI GND'yi − raya taşıma |
| 12b | 0x65 hatası | Bağlantı sonrası ikinci RST | RST'ye tek basma |
| 12c | %7'de kopma | Kalabalık bağlantı / kablo oynaması | Servoları ve Nucleo'yu sökerek sade bağlantı |
| 13 | FTDI aşırı ısındı | Taşınan kablonun 5V'a değmesi (muhtemel) | Loopback testiyle sağlam olduğu görüldü; gözetimli, kısa kullanım |
| 14 | ESP32 Wi-Fi'a bağlanamadı | iPhone hotspot'u 5 GHz'de ("Uyumluluk" kapalı) | Uyumluluk açık + ağ taraması + Türkçe harf önlemi |
| 15 | Kayıt sayfası zaman aşımı | Canlı akış tek işli web sunucusunu kilitledi | Ana sayfa = tek tek fotoğraf isteyen kayıt sayfası |
| — | Dosya "Yol yok" | Göreli yol yazıldı | Tam yol |
| — | Ortak ağa bağlanılamadı | Captive portal + istemci izolasyonu | Telefon hotspot'u |
| — | "waiting for download" | IO0 köprüsü takılıyken RST | Köprüyü çıkarıp RST |
| — | Veri setinde dosya adı çakışması ve kopya | Turlar aynı adla başladı | Küçük görüntü karşılaştırmasıyla ayıklama, çıkarılanları silmeden taşıma |
| 16 | Renk kuralı beyazlaşan topu bulamadı (21 hatalı kutu) | Aşırı ışıkta topun rengi kayboluyor, beyaz piksel renge bakarak ayırt edilemiyor | İki tur elle kontrol, toplam 21 kutunun elle düzeltilmesi; ileride kamera pozlamasını düşürme |
| 17 | int8 model 2 test fotoğrafında hata yaptı | Beyazlaşan top + int8 dönüşümündeki küçük kayıp | Pozlama düşürme, veri ekleme, güven eşiği |
| 18 | Canlı testte top yeni ışıkta/arka planda bulunamıyor | Model topun rengine bağlı kaldı; veri tek ışık ve az arka planla toplanmıştı | Farklı ışık ve arka planlarla ek veri + yeniden eğitim |
| 19 | Hızlı hareket eden top kaçıyor | Model ~0,8 sn/kare (saniyede ~1 kare) | Daha küçük FOMO (0.1) denemesi, görüntü göndermeme |
