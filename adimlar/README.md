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
9. [ESP32-CAM'e ilk kod yükleme denemeleri](#9-esp32-came-ilk-kod-yükleme-denemeleri)
10. [Şu anki durum ve sıradakiler](#10-şu-anki-durum-ve-sıradakiler)
11. [Hata özet tablosu](#11-hata-özet-tablosu)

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

![Nucleo üzerinde yanıp sönen LD2](adim3a-led-kanit.jpeg)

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

![Kablo hazırlığı](adim3b-02-kablo-duzeltildi.jpeg)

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
- Mod 2: Pan kolu iki yana yaklaşık eşit açıyla gidip geliyor. [Video](adim3b-12-pan-supurme.MOV)
- Mod 3: Tilt süpürüyor, pan 1500'de sabit. İki servo aynı 5V'tan çalışırken Nucleo resetlenmedi. [Video](adim3b-14-tilt-supurme.MOV)

![Servo kolu](adim3b-11-servo-kol.jpeg)

| Pan süpürme (kareler) | Tilt süpürme (kareler) |
|---|---|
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

![Genel düzen](adim3b-25-genel-duzen.jpeg)

**Hata 10: Montajlı hâlde servolar hareket etmedi, vızıldadı.**
- *Sebep:* Menteşe cıvatası çok sıkıydı. Servo çerçeveyi döndüremeyip zorlanıyordu.
- *Çözüm:* Menteşe somununu gevşettim. Servoları elle çevirmedim, hareketi kodla yaptırdım. Servoyu elle çevirmek dişlileri zorlar.
- Mod 4 ile montajlı test başarılı: Önce bütün çerçeve pan ekseninde dönüyor, sonra iç U braket menteşe etrafında eğiliyor. [Video](adim3b-30-mod4-test.MOV)

![Mod 4 montajlı test](adim3b-31-mod4-test-kareler.jpg)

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

![Kamera takıldı](adim6b-03-kamera-takildi.jpeg)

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

![ESP32-CAM tarafı](adim6b-08-kablolama-esp32.jpeg)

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

**Hata 13: FT232RL aşırı ısınıp bozuldu.**
Bir sonraki denemede FTDI çok ısındı. Pinlerine hiçbir kablo takılı değilken bile, USB'ye takıldığı anda ısınmaya devam etti. Yani FTDI içten hasar gördü ve kullanım dışı kaldı.
- *Muhtemel sebep:* GND kablosu breadboard'a taşınırken bir an **+ rayına (5V)** değdi ya da yanlış sütuna girdi.
- *Ders:* Kablo taşırken **her şeyin fişi çekili** olmalı ve kablonun girdiği sütun (kırmızı + / mavi −) mutlaka kontrol edilmeli. Bunun için bir **multimetre** şart.

**Bundan sonraki çözüm:** Kablolu bağlantıdaki riskleri ortadan kaldırmak için **ESP32-CAM-MB** (CH340C'li USB programlama alt kartı) kullanılacak. ESP32-CAM bu kartın üstüne oturuyor, tek bir USB kablosuyla hem besleniyor hem programlanıyor. Üstündeki IO0 düğmesi köprüye de gerek bırakmıyor. Ayrıca bir multimetre alınacak.

---

## 10. Şu anki durum ve sıradakiler

| Adım | Durum |
|---|---|
| UART paket protokolü | ✅ |
| CubeMX iskeleti (FreeRTOS, TIM3 PWM, USART1/2, DMA) | ✅ |
| PWM servosuz doğrulama | ✅ |
| UART'tan paket alma + CRC | ✅ |
| PID döngüsü (servosuz) | ✅ |
| Servoları harici 5V ile sürme | ✅ |
| Pan-tilt montajı | 🟡 Pan tamam, tilt gövdesi sabitlenecek |
| ESP32-CAM ortam + bağlantı | ✅ |
| ESP32-CAM'e kod yükleme | 🟡 Kart tanındı, yükleme ESP32-CAM-MB ile tamamlanacak |
| İlk görüntü | ⏳ |
| Veri toplama ve etiketleme | ⏳ |
| Edge Impulse FOMO eğitimi | ⏳ |
| Modeli ESP32-CAM'e gömme | ⏳ |
| ESP32-CAM → STM32 UART paketi | ⏳ |
| İki kartı birleştirme | ⏳ |
| Servolarla PID ayarı | ⏳ |
| Python yer istasyonu | ⏳ |
| Ölçümler (FPS, gecikme, takip hatası) | ⏳ |
| Demo + rapor | ⏳ |
| *(Bonus)* MPU6050 stabilizasyon | ⏳ |

---

## 11. Hata özet tablosu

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
| 12c | %7'de kopma | Anlık gerilim düşmesi / kablo oynaması | ESP32-CAM-MB ile yükleme |
| 13 | FTDI bozuldu | Taşınan kablonun 5V'a değmesi | Fişler çekiliyken çalışma, multimetre |
