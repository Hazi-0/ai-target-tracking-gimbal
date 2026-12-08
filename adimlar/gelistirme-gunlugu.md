# Geliştirme Günlüğü: Yapay Zekâ Destekli Hedef Takip Gimbalı

Bu dosya her adımda ne yapıldığını, sorulan soruları, karşılaşılan sorunları ve çözümleri tutar. Projenin sonunda "şunu yaptım, şu problemle karşılaştım, şöyle çözdüm" raporu buradan yazılacak.

Çalışma şekli: Her adımda ne yapılacağı ve kısaca nedeni anlatılır. Hazal "geç" dediğinde sonraki adıma geçilir. Fotoğraflar bu klasörde, düzenli anlatım [README.md](README.md) dosyasında.

---

## 2026-12-01: Başlangıç

**Durum:** Depo sadece iskeletten oluşuyor (README'ler + taslak protokol). Kod, CubeMX projesi, veri seti ve model yok.

**Hazal'ın planı (kendi sözleriyle):**
> malzemeler elimde olacak kodları birlikte yapıcaz her adımda ne yapmam gerektiğini anlatcaksın ve kısaca nedenini ben her adımda sana geç diyicem o zaman diğer adıma geçeceksin arada adımlarda yaptığım şeylerin fotoğrafını da atıcam ... benim her adımda yaptığım şeylerin ve yaşadığım sorunların hepsini not al

---

## Adım 1: UART paket protokolünü netleştirme

**Ne:** ESP32-CAM → STM32 arasındaki paket formatını kesinleştirmek.
**Neden:** İki kartın kodu da bu formata bağlı. Önce bu kilitlenirse STM32 tarafı kamera hazır olmadan PC'den sahte paketlerle test edilebilir.

**Önerilen format (12 bayt, little-endian):**

| Bayt | Alan | Tip | Değer |
|---|---|---|---|
| 0–1 | Preamble | 2 × uint8 | `0xAA 0x55` |
| 2 | Mesaj tipi | uint8 | `0x01` = hedef verisi |
| 3 | Uzunluk | uint8 | `6` (veri alanı) |
| 4–5 | x | uint16 | 0–1000 (görüntü genişliğine göre) |
| 6–7 | y | uint16 | 0–1000 (görüntü yüksekliğine göre) |
| 8 | Güven | uint8 | 0–100 (%) ; `0` = hedef yok |
| 9 | Kare sayacı | uint8 | her pakette +1, 255'ten sonra 0 |
| 10–11 | CRC | uint16 | CRC-16/CCITT-FALSE, bayt 2–9 üzerinden |

Baud: 115200 (paket ≈ 1 ms sürer).

**Kararların gerekçesi:**
- Preamble: bayt kayarsa paket başını yeniden bulmak için.
- Uzunluk alanı: ileride yeni mesaj tipleri (durum, hata) eklenebilsin diye.
- CRC-16: CRC-8'e göre servo kablolarından gelen gürültüdeki çoklu bit hatalarını çok daha iyi yakalar, maliyeti sadece 1 bayt.
- 0–1000 ölçeği: kamera çözünürlüğü değişse de STM32 kodu değişmesin diye.
- Güven = 0 ile "hedef yok": STM32 bu durumda servoları son konumda tutar, ayrı mesaj tipine gerek kalmaz.
- Kare sayacı: kayıp paketi ve donmuş görüntüyü (aynı sayaç tekrar ederse) fark etmek için.

**Hazal'ın kararı:** Önerilen format olduğu gibi onaylandı ("ok", 21:19).

---

## Adım 2: STM32 CubeMX iskeleti

**Ne:** NUCLEO-F401RE için STM32CubeIDE projesi; saat 84 MHz, TIM3 50 Hz PWM (PA6/PA7), USART1 + DMA (PA9/PA10), USART2 (ST-Link VCP), FreeRTOS (CMSIS_V2).
**Neden:** Tüm donanım ayarları baştan doğru yapılırsa sonraki adımlarda sadece uygulama koduna odaklanılır.

**Önemli ayar gerekçeleri:**
- TIM3: 84 MHz / (Prescaler 84) = 1 MHz → 1 tick = 1 µs. Period 20000 → 20 ms = 50 Hz. Pulse değeri doğrudan mikro saniye cinsinden servo darbesi olur (1000–2000, orta 1500).
- SYS Timebase = TIM1: FreeRTOS SysTick'i kendisi kullanır; HAL de SysTick'te kalırsa CubeMX uyarı verir ve zamanlama sorunları çıkabilir.
- USART1 RX DMA Circular + IDLE kesmesi: paket uzunluğu sabit olsa da bayt kayması olabilir; dairesel tampon + IDLE ile CPU'yu bayt bayt meşgul etmeden paketler alınır.

**Sorun 1 (21:27):** Proje IDE'nin sihirbazından açıldığında `.ioc` dosyası, `Core/` ve `Drivers/` klasörleri olmadan, sadece `main.c`, `syscalls.c`, `sysmem.c` ile oluştu. Yani "Empty" proje tipi seçilmiş; CubeMX yapılandırma ekranı hiç açılmadı.
Hazal'ın notu: "ben normalde cubemxten board oluşturup ideye atıyordum".
**Çözüm:** Hazal'ın alışık olduğu yol seçildi: ayarlar bağımsız STM32CubeMX'te yapılıp Toolchain = STM32CubeIDE ile üretilecek, sonra IDE'ye *Import → Existing Projects into Workspace* ile alınacak. **Kök neden (21:28):** Kurulu STM32CubeIDE sürümünün yeni proje sihirbazında CubeMX tabanlı proje seçeneği yok; sadece Empty / C / C++ / CMake var. Yeni CubeIDE sürümlerinde (2.x) CubeMX artık IDE'ye gömülü değil, ayrı uygulama olarak kullanılıyor. Bu yüzden ayrı CubeMX + IDE'de *Import STM32 Project → STM32CubeMX/STM32CubeIDE Project* yolu zorunlu.

**CubeMX ayarları kontrolü (21:42):** Hazal ayarları CubeMX'te yaptı ve "doğru mudur" diye sordu. Proje adı `gimbal_1`, konum `Desktop\gimbal`.
- Doğru: 84 MHz (PLL kaynağı HSI, /16 ×336 /4), APB1 42 / APB1 timer 84 MHz, Timebase TIM1, TIM3 CH1/CH2 PWM PA6/PA7 (PSC 83, ARR 19999, Pulse 1500), USART1 115200 PA9/PA10, USART1_RX DMA2 Stream2 Circular, USART1 kesmesi açık, .c/.h ayrı dosya, Toolchain STM32CubeIDE.
- Eksik/düzeltilecek:
  1. FreeRTOS (CMSIS_V2) görüntülerde yok; açılmalı.
  2. USART1 ve DMA2 Stream2 kesme önceliği 0. FreeRTOS API'si çağıran kesmeler 5 veya daha büyük (sayıca) öncelikte olmalı (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5); yoksa `configASSERT` ile kilitlenir. → 5 yapılacak.
  3. Project Manager → Thread-safe Settings → "Enable multi-threaded support" işaretlenmeli (FreeRTOS ile printf/malloc güvenli olsun diye).
  4. USART2 baud 115200 olduğu doğrulanacak.

**Durum:** _(düzeltmeler yapılıyor)_

**Sonuç (21:52):** Hazal düzeltmeleri yaptı ve "tamam diğer adıma geç" dedi. (Build sonucu ekran görüntüsü gelmedi; derlemenin hatasız olduğu varsayıldı.)

---

## Adım 3: Servoları elle sürüp montajı test etmek

**Ne:** Pan (PA6 / D12) ve tilt (PA7 / D11) servolarını harici 5V ile beslemek, PWM'i başlatmak, önce 1500 µs'de ortalayıp pan-tilt braketini takmak, sonra 1000–1500–2000 µs arasında süpürerek hareketi test etmek.
**Neden:** Kontrol döngüsünü yazmadan önce PWM'in, kablolamanın ve mekanik sınırların doğru olduğunu ayrı ayrı görmek. Servo ortadayken braket takılırsa iki yönde eşit hareket alanı olur.

**Önemli noktalar:**
- Servo beslemesi Nucleo'nun 5V'undan değil, harici 5V 2A'dan; GND'ler ortak. MG90S kilitlenince ~0.7 A çekebilir; USB'den beslenirse kart resetlenir.
- MG90S kablo renkleri: kahverengi = GND, kırmızı = 5V, turuncu = sinyal.
- Kod: `HAL_TIM_PWM_Start` iki kanal için, `servo_set_us()` yardımcı fonksiyonu 1000–2000 µs ile sınırlıyor (mekanik sınıra çarpıp zorlanmasın diye), test döngüsü `StartDefaultTask` içinde `osDelay(1000)` ile.

**Soru (21:55):** Hazal: "pan ve tilt sinyali ve servo ne"
**Cevap:** Servo = gelen PWM sinyaline göre belirli bir açıya dönen küçük motor (MG90S, 3 kablo). Pan = sağ-sol dönüş (alttaki servo, sinyali PA6). Tilt = yukarı-aşağı eğilme (üstteki servo, sinyali PA7). Sinyal = turuncu kablo; 20 ms'de bir gelen darbenin genişliği açıyı belirler (1000 µs ≈ bir uç, 1500 µs = orta, 2000 µs ≈ diğer uç).
**Not:** Bundan sonra her adımda yeni terimler bir cümleyle açıklanacak.

**Soru (21:56):** Hazal: "pwm ve pid ne"
**Cevap:** PWM (darbe genişlik modülasyonu) = 20 ms'de bir gönderilen 1–2 ms'lik darbe; darbenin uzunluğu servonun açısını belirler, STM32'de TIM3 üretiyor. PID = hedefin görüntü merkezinden uzaklığından (hata) servonun ne kadar döneceğini hesaplayan kontrol yöntemi: P hatayla orantılı döndürür, I kalıcı küçük hatayı kapatır, D hızlı değişimi frenleyip salınımı azaltır. Akış: kamera → hata → PID hesap → PWM → servo.

**Soru (22:04):** Hazal: "start default task main.c içinde değil freertos.c dosyası içinde di mi"
**Cevap:** Evet; "Advanced" uygulama yapısıyla CubeMX `StartDefaultTask`'ı `Core/Src/freertos.c` içine koyuyor. Yerleşim: `#include "tim.h"` → `USER CODE BEGIN Includes`; `servo_set_us()` → `USER CODE BEGIN FunctionPrototypes` (task'tan önce tanımlı olsun diye); süpürme döngüsü → `StartDefaultTask` içindeki `USER CODE BEGIN StartDefaultTask`. `HAL_TIM_PWM_Start` çağrıları `main.c`'deki `USER CODE BEGIN 2`'de kalıyor (scheduler başlamadan önce çalışsın diye).

**Soru (22:06):** Hazal: "bu kısımları da freertos içine mi yazmalıyım" (servo_set_us ve HAL_TIM_PWM_Start için)
**Cevap:** `servo_set_us` → freertos.c (kullanan task orada); `HAL_TIM_PWM_Start` → main.c `USER CODE BEGIN 2` (PWM bir kez açılır, scheduler'dan önce). Ders: kod parçası, onu kullanan fonksiyonla aynı dosyada olmalı; başlangıç ayarları main'de kalır.

**Durum değişikliği (22:09):** Hazal: "elimde servolar şu anda yok sadece kod kısmını yazmaya çalışıyorum kodu karta buildleyebilirim"
**Karar:** Adım 3 ikiye bölündü: 3a = servosuz doğrulama (şimdi), 3b = servolar gelince kablolama + montaj + süpürme testi.
3a doğrulama yöntemi:
- Döngüye `HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin)` eklendi: yeşil LED saniyede bir yanıp sönerse FreeRTOS task'ı çalışıyor demek.
- Debug modunda *Live Expressions*'a `htim3.Instance->CCR1` ve `CCR2` eklenip 1500 → 1000 → 1500 → 2000 değişimi izlenecek: PWM darbe genişliği yazmacı doğru güncelleniyor demek.
- (Opsiyonel) Multimetreyle PA6–GND ortalama gerilim: ≈0,16 V (1000 µs), ≈0,25 V (1500 µs), ≈0,33 V (2000 µs).

**Sorun 2 (22:13):** Debug/Run'a basınca "Unable To Launch – The selection cannot be launched, and there are no recent launches" hatası. Hazal Run Configurations'ı açtı; `gimbal_1 Debug` yapılandırması zaten var, `Debug/gimbal_1.elf` seçili.
**Neden:** Projeyi CubeMX'ten import edince IDE'de henüz "son çalıştırma" kaydı yok; araç çubuğundaki ▶/🐞 düğmesi seçili olan şeyden (bir .c dosyası) ne başlatacağını bilemiyor.
**Çözüm:** İlk sefer yapılandırmayı elle başlatmak: *Run → Debug Configurations → STM32 C/C++ Application → gimbal_1 Debug → Debug*. (Debugger sekmesi: ST-LINK GDB server, SWD.) Sonraki seferlerde araç çubuğu düğmesi son yapılandırmayı hatırlıyor.

**Sonuç 3a (22:18):** Debug yapılandırması elle başlatıldıktan sonra Hazal: "okey her şey düzgün". Proje derlendi, karta yüklendi, servosuz doğrulama başarılı (LED + CCR değerleri). Kanıt: Nucleo üzerinde yeşil LD2 yanıp sönüyor (`adim3a-led-kanit.jpeg`, 22:36).

**Durum:** 3a tamam. 3b (servolarla kablolama, montaj ve süpürme testi) servolar gelince yapılacak.

**Not (22:37):** Hazal: "servolar gelince yapacaklarımız aklında kalsın şu an servosuz kısımdan devam edelim". 3b ertelendi, Adım 4'e geçildi.

---

## Adım 4: STM32'nin UART'tan paket alması (servosuz)

İki parçaya bölündü:
- **4a:** CubeMX'e `commTask` eklemek, `protocol.c/.h` ayrıştırıcısını projeye koymak, USART1 DMA + IDLE alımını yazmak, derlemek.
- **4b:** FTDI (USB-TTL) ile PC'yi USART1'e bağlayıp Python betiğiyle sahte paket göndermek, sonuçları ST-Link sanal seri portundan (USART2) izlemek.

**Neden:** Kamera ve model hazır olmadan haberleşme zincirinin STM32 tarafını tek başına doğrulamak. Ayrıştırıcı bozuk CRC'yi reddetmeli, kaymış baytlardan sonra kendini toparlamalı.

**Tasarım kararları:**
- Ayrıştırıcı bayt bayt çalışan bir durum makinesi (SYNC1 → SYNC2 → TİP → UZUNLUK → VERİ → CRC). Bayt kayarsa bir sonraki `AA 55`'te kendini toparlar.
- DMA dairesel tampon (64 bayt) + `HAL_UARTEx_ReceiveToIdle_DMA`: CPU her baytta kesilmez; kesme sadece commTask'ı uyandırır (`osThreadFlagsSet`), ayrıştırma task'ta yapılır. Bu yüzden Adım 2'de USART1/DMA kesme önceliği 5 yapılmıştı.
- UART hatasında (`HAL_UART_ErrorCallback`) alım yeniden başlatılır; yoksa tek bir gürültü baytı alımı kalıcı durdurabilir.

**Masaüstü testi (22:45):** `protocol.c` PC'de gcc ile derlenip Python betiğinin ürettiği paketlerle beslendi.
- CRC-16/CCITT-FALSE "123456789" kontrol değeri C ve Python'da aynı: `0x29B1` ✔
- Başta çöp bayt, araya fazladan `AA`, bilerek bozulmuş CRC: 12 paketten 11'i doğru okundu, bozuk olan reddedildi ✔
- Bilinen sınır: yarım kalmış (kesilmiş) bir paket, arkasından gelen tam paketi de bozar (1 paket ek kayıp), sonra toparlanır. 10 Hz akışta kabul edilebilir.

**Dosyalar:** `code/stm32/protocol.h`, `code/stm32/protocol.c`, `code/stm32/freertos_adim4_eklemeler.c`, `code/pc/send_packets.py`

**Soru (23:11):** Hazal: "dosyaları projeye nasıl ekliycem"
**Cevap:** İki yol: (1) Dosyaları indirip Windows Gezgini'nde `gimbal_1\Core\Inc` (protocol.h) ve `gimbal_1\Core\Src` (protocol.c) klasörlerine kopyalamak, sonra IDE'de projeye sağ tık → Refresh (F5). (2) IDE'de `Core/Src`'ye sağ tık → New → Source File (`protocol.c`), `Core/Inc`'e sağ tık → New → Header File (`protocol.h`), içerikleri yapıştırmak. `Core/Src` zaten derlenen klasör olduğu için ek ayar gerekmez.

**Sonuç 4a (23:19):** Hazal: "devam et". Kod eklendi; derlemenin hatasız olduğu varsayıldı (Console çıktısı gelmedi).

### 4b: FTDI ile PC'den paket gönderme
- Bağlantı: FTDI jumper **3.3V**; FTDI **TX → PA10 (D2)**, FTDI **GND → Nucleo GND**. (FTDI RX → PA9 (D8) opsiyonel.)
- PC'de iki COM port: ST-Link sanal seri port (USART2, sonuçları okumak için) ve FTDI (USART1'e paket göndermek için). Aygıt Yöneticisi → Bağlantı Noktaları'ndan numaraları bulunur.
- ST-Link COM portu 115200 ile bir seri terminalde açılır; `pip install pyserial` ve `python send_packets.py COMx` (FTDI portu) çalıştırılır.
- Beklenen: terminalde saniyede ~9 satır, `seq` 9, 19, 29... atlanıyor, `crc_hata` her 10 pakette 1 artıyor.

**Sorun 3 (23:28):** Hazal: "usb ttl şu an elimde yok stlink kullansam olur mu"
**Çözüm:** Evet. Nucleo'daki ST-Link'in sanal seri portu (USART2, PA2/PA3) zaten USB üzerinden PC'ye bağlı. Test için paketler USART2'den alınacak:
- CubeMX: USART2'ye `USART2_RX` DMA (DMA1 Stream5, Circular) eklendi; NVIC'te USART2 global interrupt açılıp DMA1 Stream5 ile birlikte önceliği 5 yapıldı.
- Kod: `#define LINK_UART huart2` ile alım yapılan UART tek satırdan seçilir hale getirildi. ESP32-CAM bağlanınca `huart1` yapılacak.
- Windows'ta bir COM portu aynı anda tek program açabildiği için PuTTY kullanılmıyor; `send_packets.py` hem paket gönderiyor hem STM32'nin cevaplarını `STM32>` ön ekiyle yazıyor.
- Ders: test donanımı eksik olunca, mevcut bir arayüzü geçici olarak kullanıp kodu tek bir `#define` ile değiştirilebilir yazmak.

**Kontrol (23:34):** Hazal freertos.c'yi gönderip son halini istedi. Bulunan hatalar:
1. `RX_DMA_SIZE` hem PTD hem PD bloğunda tanımlı (çift tanım).
2. `/* USER CODE BEGIN FunctionPrototypes */` satırı iki kez yazılmış; CubeMX yeniden üretirken blokları karıştırabilir.
3. `StartCommTask` içi boş kalmış (CubeMX'in `osDelay(1)` döngüsü duruyor) → paketler hiç okunmazdı.
4. Callback'ler hâlâ `USART1`/`huart1` kullanıyor → USART2'den gelen veri task'ı uyandırmazdı.
Düzeltilmiş tam dosya: `code/stm32/freertos.c`. Ders: şablondan parça yapıştırırken her parçanın doğru bloğa ve bir kez gittiğini kontrol etmek; tam dosyayı karşılaştırmak hataları hızlı gösteriyor.

**Soru (23:39):** Hazal: "docklight kullanmak istiyorum com5 seçtim baud rate 115200 ayarladım ama ekranda bir şey görmüyorum".
**Açıklama:** Bu beklenen davranış: STM32 sadece geçerli bir paket aldığında cevap yazıyor; Docklight hiçbir şey göndermediği için ekran boş. Paketleri Docklight'tan elle göndermek için *Send Sequences* tablosuna HEX dizileri eklendi:
- `AA 55 01 06 F4 01 F4 01 5A 00 7C 69` → x=500 y=500 güven=90 seq=0
- `AA 55 01 06 64 00 84 03 4B 01 FF 01` → x=100 y=900 güven=75 seq=1
- `AA 55 01 06 E8 03 00 00 00 02 22 9F` → x=1000 y=0 güven=0 (hedef yok) seq=2
- Bozuk CRC testi: ilk paketin son baytı `69` yerine `00`.
(Değerler Python betiğindeki `build_packet` ile hesaplandı.)

**Soru (23:41):** Hazal: "o zaman şu an uart2den sadece paket geldi mi kontrolü yapıyor ama paket gönderen yok docklighttan yazınca ben göndermiş olucam"
**Cevap:** Evet. STM32 USART2'yi dinliyor, CRC'yi doğruluyor ve geçerli pakette cevap yazıyor. Docklight şimdilik ESP32-CAM'in rolünü üstleniyor; kamera gelince paketler USART1'den gelecek ve `LINK_UART` `huart1` yapılacak.

**Sonuç 4b (23:43):** Hazal: "okey ekran doğru sonucu verdi dinleme hattı usart2 doğru çalışıyor" (`adim4b-02-docklight-sonuc.png`). Docklight kaydına göre:
- `merkez` → `seq=0 x=500 y=500 guven=90 | ok=1 crc_hata=0` ✔
- `bozuk` (CRC yanlış) → cevap yok ✔ (reddedildi)
- `hedef_yok` → `seq=2 x=1000 y=0 guven=0 | ok=2 crc_hata=1` ✔ (hata sayacı bozuk paketi saymış)
- `sol_alt` → `seq=1 x=100 y=900 guven=75 | ok=3 crc_hata=1` ✔
- Ek gözlem: İlk denemede dizi ASCII metin olarak (`AA 55 ...` karakterleri) gönderildi; içinde `0xAA` baytı olmadığı için ayrıştırıcı hiç tepki vermedi ve hata sayacını da artırmadı. Doğru: HEX modunda girmek.
Gecikme: TX → RX arası ~10–15 ms (Docklight zaman damgaları).

**Durum:** Adım 4 tamamlandı. STM32 paket alma + CRC doğrulama çalışıyor.

---

## Adım 5: PID kontrol döngüsü (servosuz) — hazırlık

**Soru (23:45):** Hazal: "adım 5 te yapacağımızı biraz daha detaylı anlat pid kısmı üzerinde dur"
**Cevap (özet):**
- Hata: `hata_x = x − 500`, `hata_y = y − 500` (500 = görüntü merkezi, 0–1000 ölçeğinde).
- Pan ve tilt için ayrı birer PID.
  - P: hatayla orantılı düzeltme (ana etki).
  - I: küçük ama kalıcı hatayı zamanla kapatır; birikip taşmasın diye sınırlı (anti-windup).
  - D: hızlı değişimi frenler, salınımı azaltır; kamera verisi gürültülü olduğu için küçük tutulur.
- Servo komutu artımlı: `yeni_açı = eski_açı + düzeltme`, sonuç 1000–2000 µs ile sınırlı.
- Kod: `pid.c/pid.h` + 50 Hz çalışan `controlTask`.
- Güven = 0 (hedef yok): servo yerinde kalır, I terimi sıfırlanır.
- Servosuz test: Docklight'tan x=800 → CCR1 bir yöne kaymaya devam eder; x=500 → durur.
- Kazanç ayarı (tuning) servolar gelince gerçek hareketle yapılacak.

**Başlangıç (23:50):** Hazal "geç" dedi.

**Kod:** `code/stm32/pid.c`, `pid.h` ve güncel `freertos.c`.
- `controlTask` (osPriorityNormal, 512 word, 50 Hz, `osDelayUntil` ile sabit periyot).
- commTask artık yazdırmıyor; son hedefi kritik bölgede (`taskENTER_CRITICAL`) ortak değişkene yazıyor. controlTask aynı şekilde kopyalıyor. *Neden:* iki task aynı anda aynı struct'a erişince yarım güncellenmiş veri okunmasın; USART2'ye de tek bir task yazsın ki satırlar karışmasın.
- defaultTask'taki servo süpürme kaldırıldı (iki task aynı servoya yazmasın), sadece 500 ms LED "kalp atışı" kaldı.
- Ölü bölge (deadband) ±15: merkeze çok yakınken servo titremesin.
- `PAN_DIR`/`TILT_DIR` ±1: servo ters dönerse tek satırla çevrilir.
- `TARGET_TIMEOUT_MS = 0` (Docklight testi için kapalı); kamerayla 500 ms yapılacak.
- Başlangıç kazançları: kp=0.02, ki=0, kd=0.005, adım sınırı 20 µs.

**Tasarım notu (rapor için önemli):** Servo komutu artımlı (`yeni = eski + düzeltme`) olduğu için P terimi tek başına konumu biriktiriyor; yani kalıcı hatayı zaten sıfırlıyor. Bu yüzden I başlangıçta 0; kod içinde hazır, servolarla gerekirse açılacak.

**Simülasyon (PC'de):** Kamera 10 Hz, 1 kare gecikmeli, hedef servo=1800 µs konumunda.
- x: 800 → 677 (0,5 s) → 562 (1,5 s) → 514 (3 s'de ölü bölge içinde durdu). Salınım/aşma yok, biraz yavaş; servolarla kp artırılabilir.
- Sabit x=800 (geri besleme yok, Docklight testi): pan her 200 ms'de +60 µs, 1,8 s'de 2000'e dayanıyor.

**Test planı (Docklight):** Her 200 ms'de `hedef=... err_x err_y pan tilt` satırı. `merkez` → pan/tilt 1500'de kalır. Yeni dizi `sag` = `AA 55 01 06 20 03 F4 01 5A 03 89 BF` (x=800) → pan artar. `hedef_yok` → olduğu yerde durur. `sol_alt` → pan azalır, tilt artar.

**Sonuç 5 (00:00, 2 Aralık):** Hazal: "tamamdır çalışıyor" (`adim5-01-pid-docklight.png`).
- `hedef_yok` sonrası: `hedef=YOK ... pan=1500 tilt=1500` sürekli, servolar yerinde ✔
- `sol_alt` (x=100, y=900) gönderilince: `err_x=-400 err_y=400`; pan her satırda 80 azaldı, tilt 80 arttı (0,02 × 400 = 8 µs/adım × 10 adım) ✔ — hesapla birebir aynı.
- Pan 1000'de, tilt 2000'de sınırda durdu ✔ (servoyu mekanik sınıra zorlamıyor)
- Paket geldikten ~60 ms sonra ilk tepki (pan=1468) görüldü.

**Durum:** Adım 5 tamamlandı (servosuz). Kazanç ayarı ve yön (PAN_DIR/TILT_DIR) servolar takılınca yapılacak.

**Not (00:01):** Hazal: "gerek yok esp32cam gelince her şey baştan yazılacağı için bunlar şimdilik deneme kalsın. Bir de bu şekilde çalışmayla ne kadar sürer bu proje"
- Karar: Kodlar şimdilik depoya konmuyor, proje dosyalarında deneme olarak kalıyor.
- Süre tahmini: kalan iş ~8–11 oturum (oturum başı 2–3 saat), yaklaşık 20–30 saat. Haftada 3 akşamla ~3–4 hafta; malzemelerin geliş tarihine bağlı.

**Soru (00:02):** Hazal: "toplam kaç adım var"
**Plan (15 adım + bonus):** 1 protokol ✔ · 2 CubeMX iskeleti ✔ · 3a PWM servosuz ✔ / 3b servo montajı (servolar gelince) · 4 UART paket alma ✔ · 5 PID ✔ · 6 ESP32-CAM kurulum + ilk görüntü · 7 Veri toplama + etiketleme · 8 Edge Impulse FOMO eğitimi · 9 Modeli ESP32-CAM'e gömme · 10 ESP32-CAM'den UART paketi gönderme · 11 İki kartı birleştirme · 12 Servolarla PID ayarı, kararlı takip · 13 Python yer istasyonu · 14 Ölçümler (FPS, gecikme, takip hatası) · 15 Demo video + rapor · Bonus: MPU6050 stabilizasyon.

**Not (00:04):** Hazal: "dosya kopyalama düzeltme ve debug gibi sıkıntı gördüğüm kısımlarda gimbal dosyasına tamamen erişim veriyorum sana bundan sonra bana oluşturduğun dosyaları ben kopyalamayacağım olay sende ben adım adım ilerleyeceğim"
→ Bundan sonra kod değişiklikleri doğrudan `Desktop\gimbal` klasöründeki projede yapılacak; CubeMX "Generate" adımları ayrıca yapılacak.

---

## Adım 3b: Servolarla montaj ve hareket testi (3 Aralık)

**Başlangıç (17:03):** Hazal: "servo motorlar elimde o adıma geçelim ... proje erişimi sana tamamen açık idede ve mxte dosyaları kontrol edebilirsin kod kısımlarını ekleyebilirsin"

**Projede yapılan değişiklik:** `Core/Src/freertos.c`'ye `SERVO_TEST_MODE` eklendi (doğrudan Hazal'ın projesine yazıldı, CRLF satır sonları korundu; yedek alındı).
- 0 = normal PID, 1 = iki servo ortada (1500 µs), 2 = sadece pan süpürme, 3 = sadece tilt süpürme (1500 → 1000 → 1500 → 2000, 1,5 s arayla).
- Test kodu `controlTask` içinde PID çıktısını eziyor; böylece iki ayrı task aynı servoya yazmıyor ve normal moda dönmek tek rakam.
- Neden eksenler ayrı süpürülüyor: hangi servonun hangi yöne döndüğünü karıştırmadan görmek ve `PAN_DIR`/`TILT_DIR` işaretini belirlemek.
- Kontrol: projenin `.ioc`'unda TIM3 ayarları (PSC 83, ARR 19999, PA6/PA7) doğru; `main.c`'de `HAL_TIM_PWM_Start` çağrıları yerinde.

**Durum:** _(Hazal kabloluyor, mod 1 ile ortalayıp montaj yapacak)_

**Rapor için:** NUCLEO-F401RE pin diyagramı eklendi (`nucleo-f401re-pinout.png`, kaynak: ST kullanıcı kılavuzu Figure 17). Kullanılan pinler: D12 = PA6 (CN5-5, pan), D11 = PA7 (CN5-4, tilt), GND = CN5-7 (D13'ün yanındaki GND) veya CN6-6/7.

**Soru (17:13):** Hazal: "harici 5v ve harici gnd ne demek oluyor"
**Cevap:** Harici besleme = Nucleo'dan bağımsız ayrı bir 5V güç kaynağı (5V 2A adaptör, breadboard güç modülü ya da kesilmiş USB kablosu/powerbank). Harici 5V = o kaynağın + ucu, harici GND = − ucu. Servoların kırmızısı + uca, kahverengisi − uca gider; − uç ayrıca Nucleo'nun bir GND pinine bağlanır (ortak referans). Neden: iki servo hareket ederken birlikte 0,5–1 A çekebilir; Nucleo'nun 5V'u USB'den gelir ve bu akımda gerilim düşüp kart resetlenebilir.

**Soru (17:14):** Hazal: "bu harici olayını adım adım nasıl yapıcam onu anlat elimde breadboard var"
**Cevap (özet):** Breadboard'un kenarındaki güç rayları kullanılır: kırmızı (+) ray = harici 5V, mavi (−) ray = harici GND. Kaynak (MB102 breadboard güç modülü jumper'ı 5V'ta / 5V adaptör / USB şarj aleti) raylara bağlanır, multimetreyle 5V ölçülür; servolar erkek-erkek jumper ile raylara (kahverengi → −, kırmızı → +), sinyaller D12/D11'e; − ray bir jumper ile Nucleo GND'ye. + ray Nucleo'ya bağlanmaz. Sıra: önce kart USB'de ve programlı, sonra harici besleme açılır.

**Soru (17:16):** Hazal: "harici güç kaynağı ne olabilir bana böyle ciddi detaylı anlatman lazım her şeyi mb102 ne onu da bilmiyorum"
**Not:** Bundan sonra donanım adımlarında parçanın ne olduğu, neye benzediği ve kablo kablo bağlantı ayrıntılı anlatılacak.
**Cevap (özet):** Harici güç kaynağı seçenekleri: (1) 4'lü AA pil yatağı (4 × 1,5 V ≈ 6 V, MG90S'in 4,8–6 V aralığında; en kolay), (2) telefon şarj aleti + ucu kesilmiş USB kablosu (kırmızı +5V, siyah GND), (3) MB102 breadboard güç modülü (breadboard'a takılan, USB veya 6,5–12 V adaptörle beslenen, jumper ile 5V/3,3V seçilen küçük kart), (4) 5V 2A adaptör + DC jak–klemens dönüştürücü. Geçici çözüm: yüksüz kısa test için Nucleo'nun +5V pini.

**Sorun 4 (17:19): Harici güç kaynağı malzeme listesinde yoktu.** Hazal: "elimde olan tüm malzemeler bunlar çünkü bunları al dedin sadece başka bir şeye ihtiyacım olduğunu söylemedin yani elimde mb102 yok keşke söyleseydin neyse şarj kablosu işini yapalım artık adım adım"
Eldeki malzemeler: 500'lü elektrolitik kondansatör seti, Mini USB güç aktarım kablosu 50 cm, Mini USB kablo 150 cm, FTDI (3,3/5 V), ESP32-CAM, 2 × MG90S, pan-tilt kit, 2 × 400 pin breadboard, MPU6050, NUCLEO-F401RE, M-M / M-F / F-F jumper.
Ders: Malzeme listesi çıkarılırken servoların besleme kaynağı unutulmuş; README'de "5V 2A harici besleme" yazıyordu ama alışverişe girmemiş. Sonraki adımlar için malzeme kontrolü baştan yapılacak.
**Çözüm:** Yedek olan 50 cm'lik Mini USB güç kablosunun küçük ucu kesilip kırmızı (+5V) / siyah (GND) telleri breadboard güç raylarına bağlanacak; kaynak olarak telefon şarj aleti (5V ≥1A). 150 cm'lik kablo Nucleo için ayrılıyor. Servo ani akımları için raylar arasına setten 470–1000 µF / ≥10 V elektrolitik kondansatör konacak.

**Kablo hazırlığı (17:25):** Hazal elindeki eski bir USB kablosunun (USB-A ucu sağlam) diğer ucunu kesip soydu. İçinden 4 tel çıktı: kırmızı, siyah, beyaz, sarı (yeşil yerine). Kontrolde görülenler:
- Kırmızı: ~2 cm soyulmuş, ince teller dağınık → bükülüp ~1 cm'e kısaltılacak (dağınık tel ucu komşu tele değip kısa devre yapabilir).
- Siyah: kılıfının ortasında çentik/hasar var, ucu da çok az soyulmuş → çentiğin altından kesilip temiz şekilde ~1 cm soyulacak.
- Beyaz ve sarı: veri telleri, kullanılmayacak → ayrı ayrı bantlanacak.

**Kablo düzeltme (17:31):** (`adim3b-02-kablo-duzeltildi.jpeg`) Beyaz ve sarı teller ayrı ayrı bantlandı ✔. Siyah teldeki çentik kesilmek yerine bantla kapatıldı (kabul edilebilir: çentik tamamen yalıtıldı). Kalan: kırmızının bükülmüş bakırı ~2,5 cm (1 cm'e kısaltılacak), siyahın soyulu ucu ~2 mm (1 cm'e açılacak) — iki ucun boyu eşit ve kısa olunca jumper'a sarmak ve kısa devreden korumak kolaylaşıyor.

**Güç rayına bağlantı (00:37, 4 Aralık):** (`adim3b-03-breadboard-guc.jpeg`) Kırmızı ve siyah teller erkek-erkek jumper'lara sarılıp bantlandı; jumper'lar breadboard'un sağ kenarındaki güç raylarına, 30. sıra hizasında takıldı. Fotoğrafta siyah jumper mavi (−) çizgili sütunda, kırmızı jumper kenardaki kırmızı (+) çizgili sütunda görünüyor; Hazal'dan teyit istendi. Bantlı beyaz veri telinin ucu breadboard deliğine girmiş → çıkarılması istendi (yanlışlıkla bir sıraya temas etmesin).

**Multimetre (00:38):** Hazal'da multimetre yok. Gerilim ölçülemediği için USB kablo renk standardına (kırmızı = VBUS +5V, siyah = GND) güveniliyor; risk azaltmak için önce tek servo (pan) bağlanıp denenecek, sorun yoksa tilt eklenecek. Not: ileride ucuz bir multimetre almak önerildi.

**Sorun 5 (00:49): Breadboard'da raylar ile ana ızgara karıştırıldı.**
- Servonun kahverengi (GND) jumper'ı ve bir siyah jumper, güç rayı yerine ana ızgaradaki harfli/numaralı deliklere (a–e) takılmış. Ana ızgaradaki delikler raylarla bağlı değil → bu kablolar hiçbir yere bağlanmamış oluyordu.
- Kondansatörün bir bacağı rayda, diğeri ızgarada görünüyor.
- Sarı (ortak GND) jumper'ın breadboard ucu kırmızı (+) raya yakın görünüyor. Eğer + raydaysa Nucleo GND'si ile şarj aletinin +5V'u kısa devre olur → mutlaka − raya alınmalı.
- Nucleo'da turuncu D13/D12, sarı AVDD/GND hizasında; D12 ve GND olduğu teyit edilecek.
**Çözüm:** Breadboard'un iç yapısı açıklandı (raylar boydan boya bağlı; a–e ve f–j sütunları 5'erli dikey gruplar, raylarla bağlı değil). Bütün kablolar sökülüp sadece üstteki ray çiftine yeniden takılacak: + ray: şarj kırmızı, servo kırmızı, kondansatör uzun bacak; − ray: şarj siyah, servo kahverengi, kondansatör kısa bacak, sarı (Nucleo GND). Harfli deliklere hiçbir şey takılmayacak.
Ders: breadboard'da "aynı satırda/yakında olmak" bağlı olmak demek değil; hangi deliklerin içeriden bağlı olduğunu bilmek gerekiyor.

**Sorun 6 (00:58): Kısa devre riski — harf ve numara karıştı.** Hazal'ın kurduğu düzen: + raydan a30'a, − raydan b30'a jumper ("a sütununu artı, b sütununu GND yaptım"); kondansatör uzun bacak a25, kısa bacak b25; servo kırmızı a24, kahverengi b24; ortak GND sağdaki − raydan, sinyal D12.
**Sorun:** Breadboard'da aynı NUMARADAKİ a–b–c–d–e delikleri içeriden birbirine bağlı (harfler ayrı grup değil). Yani a30–b30 aynı nokta → +5V ile GND doğrudan kısa devre; a25–b25 kondansatörün iki bacağını, a24–b24 servonun + ve −'sini kısa devre ediyor. Şarj aleti takılmadan fark edildi.
**Çözüm:** a/b deliklerindeki her şey sökülüp doğrudan raylara takılacak (kırmızılar + raya, siyah/kahverengi − raya). Ders: breadboard'da bağlı grup "numara"dır; iki farklı sinyal asla aynı numaralı satırın a–e deliklerine takılmaz.

**Düzeltilmiş bağlantı (01:02):** Ortadaki harfli deliklerde artık hiçbir şey yok ✔; güç jumper'ları, servo kırmızı/kahverengi ve kondansatör üst kenardaki rayların 28–30 hizasında, sarı ortak GND jumper'ı rayda ~20 hizasında. Fotoğraf açısı nedeniyle kesin teyit edilemeyenler: kondansatörün iki bacağının iki FARKLI rayda olması, sarının mavi (−) rayda olması, Nucleo'da sarının GND / turuncunun D12 pininde olması. Hazal'dan göz kontrolü + tepeden fotoğraf istendi; güç verme onayı bu kontrole bağlandı.

**Onay (01:04):** Hazal üç noktayı (kondansatör bacakları farklı raylarda, sarı − rayda, Nucleo'da sarı GND / turuncu D12) gözle kontrol etti: "kontrol ettim". Güç verme adımına geçildi.

**Soru (01:11):** Hazal: "servo motorun üzerine şu şeyi takayım di mi" (`adim3b-11-servo-kol.jpeg`, düz çift kollu servo kolu milde vidalı).
**Cevap:** Bu "servo kolu" (horn): servonun dişli miline geçen, hareketi dışarı aktaran parça. Şimdilik dönmeyi gözle görmek için takılı kalabilir. Doğru hizalama: servo güç altında 1500 µs'de (ortada) dururken vida sökülüp kol servo gövdesine dik/paralel düz olacak şekilde yeniden takılır; pan-tilt kit montajında kitin kendi kol/plakası aynı şekilde ortada takılır. Güç testinin sonucu soruldu.

**Sonuç — ilk güç (01:14):** Hazal: "servo kısa hareket edip durdu". Harici 5V (telefon şarj aleti + kesilmiş USB kablosu) ile pan servosu mod 1'de ortaya gelip durdu; ısınma/koku/vızıltı yok ✔. Güç devresi doğru çalışıyor.
**Sonraki:** Kol ortada düz hizalanacak; projede `SERVO_TEST_MODE` 2'ye alındı (pan süpürme: 1500 → 1000 → 1500 → 2000, 1,5 s arayla). Gözlenecek: 1000 ve 2000'de kol hangi yöne dönüyor (sağ/sol), uçlarda vızıltı var mı.

### Adım 3b — Pan süpürme testi (SERVO_TEST_MODE 2) — 3 Ara 2026
- Kod: freertos.c'de `SERVO_TEST_MODE 2`, pan servo 1.5 sn arayla 1500 → 1000 → 1500 → 2000 µs dolaşıyor, tilt 1500'de sabit.
- hazal servoyu elinde tutup videoya çekti: `adim3b-12-pan-supurme.gif`, kareler: `adim3b-13-pan-supurme-kareler.jpg`.
- Sonuç: kol ortadan bir yana, ortaya, diğer yana gidiyor; iki yöndeki açı gözle yaklaşık eşit. Pan servo, PWM sinyali ve harici 5V devresi doğru çalışıyor.
- Sırada: tilt servoyu D11'e bağlayıp `SERVO_TEST_MODE 3` ile aynı testi yapmak.

### Adım 3b — Tilt servo bağlantısı ve süpürme testi (SERVO_TEST_MODE 3) — 3 Ara 2026
- Tilt servo bağlandı: kahverengi → − rayı, kırmızı → + rayı, turuncu → D11 (PA7). Kod mod 3'e çevrildi ve Build → Run yapıldı.
- hazal iki servoyu elinde tutup videoya çekti: `adim3b-14-tilt-supurme.gif`, kareler: `adim3b-15-tilt-supurme-kareler.jpg`.
- Sonuç: bir servo (tilt) orta → yan → orta → diğer yan dolaşıyor, diğeri (pan) 1500 µs'de sabit duruyor. İki servo aynı 5V hattından birlikte çalışıyor, Nucleo resetlenmedi (LED'ler yanık kaldı).
- Sırada: pan-tilt kit montajı (iki servo 1500 µs ortadayken kollar takılacak).

**hazal'ın sorusu (4 Ara 2026, 01:27):** "devam edelim ama bana buradan kodlara yaptığın eklenti ve burdaki servo motorların pan ve tilt olaylarını kodda ne yazdık amaç ne motorların olayı ne falan detaylı bir şekilde açıkla ve devam et"
- Servo/PWM ilişkisi, pan/tilt eksenleri, freertos.c'deki ayarlar (SERVO_MIN/MAX, PAN_DIR/TILT_DIR, DEADBAND), controlTask'ın 6 adımı ve SERVO_TEST_MODE eklentisi detaylı incelendi.
- Montaja hazırlık: kod `SERVO_TEST_MODE 1`'e (iki servo ortada) çevrildi; kollar bu konumda takılacak.

### Adım 3b — Pan-tilt kit montajı başlangıcı — 4 Ara 2026, 01:36
- hazal kitin parçalarını dizdi: `adim3b-16-pan-tilt-kit-parcalar.jpeg`. Metal (siyah) kit: 1 kısa U braket (ortası yıldız delikli), 1 uzun U braket, 1 küçük L braket (kamera tutucu), vida/somun/pul poşeti, küçük tornavida, 2 MG90S.
- Plan: altta pan servo dik durur → kolu U brakete bağlanır → üstünde tilt servo → tilt koluna L braket (ESP32-CAM buraya gelecek).
- İlk iş: servolar mod 1'de (1500 µs) ortadayken kolları çıkarıp hangi kol tiplerinin (yuvarlak disk / çarpı / tek kol) olduğunu görmek; braketlerin yıldız delikleri yuvarlak kola göre.

**hazal (4 Ara, 01:52):** "İki tane u braketi birleştirdim ama tilt servoyu nereye takıcam ve nasıl takıcam ve ne kullanıcam takarken"
- Fotoğraflar: `adim3b-17-u-braketler-birlesik.jpeg`, `adim3b-18-tilt-servo-ve-cerceve.jpeg`.
- Durum: iki U braket kollarından üst üste bindirilip bir tarafta cıvata+somunla birleştirilmiş (dikdörtgen çerçeve). Pan servo küçük tutucu brakette (ayaklı parça) duruyor.
- Montaj notu: cıvatalı birleşim tilt ekseninin "menteşesi" (pivot). Tilt servo karşı taraftaki cıvatasız birleşime gelir; mili cıvatayla aynı çizgide olmalı. Servo gövdesi kulaklarından kısa U'nun koluna sivri vidalarla, servo kolu uzun U'nun koluna vidalanır. Pivot somunu sıkı ama dönmeye izin verecek kadar olmalı, metal-metal arasına pul.
- Vidalar: sivri uçlu küçük vidalar = plastiğe (servo kulakları, servo kolu); düz uçlu cıvata + somun = metal-metal birleşim (pivot); pul = sürtünmeyi azaltır.

**hazal (4 Ara, 01:58):** "ben anlamadım bu konuda izleyebileceğim bir video falan var mı benimle aynı ekipmanları kullanan birinden"
- İnternette arandı: aynı metal kitin (siyah metal kısa U + uzun U + ayaklı servo tutucu, MG90S) doğrulanmış montaj videosu bulunamadı; bulunan sayfalar plastik/3D baskı kitlerdi. YouTube'da farklı arama kelimeleriyle bakıldı, sonunda fotoğraflı/çizimli adım adım ilerlendi.

**hazal (4 Ara, 02:02):** Kendisi benzer kitin montaj videosunu buldu (Proto-Pic / HotSolder kanalı). Soru: "elinde beyaz yuvarlak plastik bir şey var braketin içine koyuyor, o bende yok sıkıntı olur mu"
- Cevap: o parça yuvarlak (disk) servo kolu; servonun kendi kol poşetinden çıkar. Yoksa çarpı (+) ya da çift kol da olur, braketteki yıldız deliklere iki vidayla tutturulur. Sorun değil.

#### Sorun 7: Montaj videolarındaki beyaz disk servo kolu hazal'da yok (4 Ara, 02:24)
- hazal: "birkaç video izledim hepsinde beyaz diskle monte ediyorlar bende o yok ve asla birleştiremedim elimde olan şeylerle"
- Çözüm önerisi: (1) disk yerine elindeki çarpı/çift/tek kolu braketin yıldız deliklerine 2 sivri vidayla bağlamak; (2) olmazsa SG90/MG90S servo kol seti (disk dahil) çok ucuz, ayrıca alınabilir. Önce elindeki kolların fotoğrafı istendi. Gece geç olduğu için montaj ertesi güne bırakıldı.

**hazal (4 Ara, 02:26):** küçük siyah parçanın fotoğrafı: "Bu ne"
- Düzeltme: önce "L braket / kamera tutucu" denmişti; daha yakından bakınca bu parça **servo tutucu (taban) braketi**: ortadaki dikdörtgen pencere + kenar, servo gövdesini tutar; uzun delikli ayak kısmı bir tabana (tahta/masa) vidalanır. İlk fotoğraflarda da bir servo bu parçanın içinde duruyordu. Muhtemel kullanım: pan servoyu dik tutan taban. Fotoğrafın köşesinde siyah çift/çarpı servo kolu görünüyor, yani diske alternatif kol mevcut.

#### Sorun 8: Servo kolunun küçük deliklerinden vida geçmiyor (4 Ara, 02:32)
- hazal: "Ama bu kolların yanlardaki küçük deliklerinden hiçbir vida geçmiyo".
- Neden: kol delikleri kasten vidadan dar (aslında tel/bağlantı çubuğu için); sivri (kendinden kılavuzlu) vida itilerek değil **döndürülerek** plastiğe kendi dişini açar.
- Çözüm: vida metal braketin deliğinden geçer, ucu kol deliğine bastırılıp tornavidayla sıkıca döndürülür. Çok zorlanırsa delik, vidanın ucuyla ya da ısıtılmış iğneyle hafifçe genişletilir. Kolun merkeze simetrik iki deliği kullanılır.

**hazal (4 Ara, 02:38):** "yok asla yapamıyorum ağlamak üzereyim direkt yapıştırsam olmuyor mu becermedim"
- Karar: Prototip için kol braketin metaline **yapıştırılabilir** (Japon yapıştırıcı / sıcak silikon; alternatif kelepçe/plastik bağ). Kural: yapıştırıcı sadece kol ile metal arasına; servo miline, dişlilerine veya gövdedeki boşluklara asla değmemeli. Kol yine mile bastırılıp ortadaki küçük vidayla tutturulur, böylece servo gerekirse çıkarılabilir.
- Gece 02:38, montaj ertesi güne bırakıldı.

**hazal (4 Ara, 02:53):** "başka adıma geçelim bunu yapamadım"
- Karar: Kit montajı ertelendi (yapıştırıcı çözümüyle sonra yapılacak). Servolar montajsız da çalıştığı için ESP32-CAM tarafı bağımsız ilerleyebilir. PID ayarı (yön/kazanç) montajdan sonra yapılacak.

## Adım 6 — ESP32-CAM'i çalıştırma (başladı 4 Ara 2026)
- 6a: Bilgisayara Arduino IDE 2 + ESP32 kart paketi (Espressif) kurulumu.
- Arduino IDE 2.3.11 kuruldu, Preferences'a ESP32 board URL'si doğru girildi. Sırada: OK → Boards Manager'dan "esp32 by Espressif Systems" kurulumu.
- ✅ 6a tamam (4 Ara, 03:07): "esp32 by Espressif Systems" 4.0.0 kuruldu.
- Not (ileride): Edge Impulse Arduino kütüphanesi bazı ESP32 çekirdek sürümleriyle sorun çıkarabiliyor; Adım 9'da derleme hatası olursa çekirdek sürümünü düşürmek bir çözüm adayı.

### Adım 6b — ESP32-CAM'i FTDI ile bağlama (4 Ara, 03:08)
- hazal: "Elimde bunlar var" (`adim6b-01-esp32cam-ftdi-kamera.jpeg`): ESP32-CAM (ESP-32S modül, MB alt kartı yok), ayrı kamera modülü **RHYX M21-45** (şerit kablolu, takılı değil), kırmızı FTDI FT232RL (mini-USB, 3.3V/5V jumper, pinler: DTR RX TX VCC CTS GND).
- Önemli not: RHYX M21-45 = **GC2145** sensörlü kamera (yaygın OV2640 değil). GC2145 donanımsal JPEG yapmaz (RGB565/YUV verir). esp32-camera sürücüsü destekliyor; web sunucu örneğinde görüntü yazılımla JPEG'e çevrilir (daha yavaş). Edge Impulse zaten RGB kullandığı için sorun değil ama örnek kodlarda kamera modeli/ayarları buna göre seçilecek.
- Bağlantı planı (güvenli yol): FTDI jumper **3.3V** (ESP32 pinleri 5V'a dayanıklı değil). ESP32-CAM gücü FTDI'dan değil breadboard'daki harici 5V rayından (FTDI'ın 3.3V çıkışı kamera+WiFi için zayıf, "brownout" resetleri yapar).
  - FTDI GND → ESP32-CAM GND; FTDI TX → U0R; FTDI RX → U0T (çapraz)
  - ESP32-CAM 5V → + rayı, GND → − rayı
  - Programlama modu: IO0 → GND (yükleme bitince çıkarılır)
- hazal: "MB kartı ne oluyor bilmiyorum ama siyah kartın arkası böyle" (`adim6b-02-esp32cam-kamera-yuzu.jpeg`). MB = ESP32-CAM'in altına takılan, micro-USB'li programlama kartı (sende yok, FTDI onun işini görecek).
- Bu yüz: kamera konnektörü, microSD yuvası, flaş LED'i ve **pin yazıları** burada. Pin sıraları (standart ESP32-CAM): bir sıra 5V, GND, IO12, IO13, IO15, IO14, IO2, IO4; diğer sıra 3V3, IO16, IO0, GND, VCC, U0R, U0T, GND. Kameranın takılacağı konnektör de bu yüzde (düzeltme: önceki mesajda "üstünde" denmişti).

**hazal (4 Ara, 03:13):** "bağlantıyı ve kalanları yarın yapıcam braketler ve servoları da o zaman birleştiririm sonrasına bakarız. kamera ve braket işi de olunca geriye ne kalıyor"
- Gün sonu durumu: 1, 2, 3a, 4, 5 ✔; 3b servolar bağlı+test ✔, montaj yarına; 6a ✔, 6b bağlantı yarına. Kalanlar: 6c ilk görüntü, 7 veri toplama/etiketleme, 8 Edge Impulse FOMO, 9 modeli ESP32-CAM'e gömme, 10 ESP32'den UART paketi, 11 iki kartı birleştirme, 12 PID ayarı, 13 Python yer istasyonu, 14 ölçümler, 15 demo + rapor, bonus MPU6050.

### Adım 3b — Pan-tilt kit montajı tamamlandı (4 Ara 2026, akşam)
- hazal: "Kabloların yeri doğru mu bir de pan tilt kit doğru kurmuş muyum" (fotoğraflar: `adim3b-23-nucleo-pinler.jpeg`, `adim3b-24-breadboard-guc.jpeg`, `adim3b-25-genel-duzen.jpeg`, `adim3b-26-pan-tilt-monte.jpeg`).
- Önceki gece yapamadığı montajı kendi başına bitirdi (Sorun 7–8'in çözümü: ertesi gün dinlenmiş kafayla tekrar denedi).
- Kontrol: Nucleo'da turuncu sinyaller D11 ve D12'de, sarı kablo D13'ün altındaki GND'de → doğru. Breadboard'da kondansatör ve güç kabloları raylarda; düzen dünkü başarılı testle aynı.
- Kit: üst servo (pan) kolu U çerçevenin düz yüzüne vidalı; içteki servo (tilt) mili bir yan kola, karşı kolda cıvatalı menteşe; yıldız delikli plaka kamera tarafı. Yapı doğru. Fotoğraf ters tutulmuş: kullanımda pan servo altta olacak (küçük tutucu braketle tabana), tilt çerçevesi üstte.
- Sırada: kod mod 1 (ikisi ortada) ile güç verip kamera plakasının düz ve ileri baktığını kontrol; sonra mod 2/3 süpürme testleri montajlı halde.
- hazal: "güç adaptörünü takınca bir şey olmadı zaten ortadalardı, modu değiştirip hareket ediyorlar mı diye bakayım" → montaj servolar ortadayken yapılmış, ortalama doğru.
- freertos.c'ye **mod 4** eklendi: 6 sn pan süpürme, sonra 6 sn tilt süpürme, sırayla (montajlı halde iki ekseni tek yüklemede görmek için). Kod mod 4'e çevrildi.

#### Sorun 9: Montajlı halde servolar hareket etmedi, garip ses çıkardı (5 Ara, 01:31)
- hazal: "ben prize takınca hareket edemediler böyle garip sesler çıktı, prizden çıkartınca da garip birkaç ses çıktı"
- Olası nedenler: (1) mod 4 kodu henüz yüklenmemiş olabilir (mod 1'de servolar zaten durur; ses = yük altında konum tutma), (2) mekanik sıkışma: menteşe cıvatası çok sıkı ya da kol/çerçeve bir yere değiyor → servo zorlanıp vızıldar (uzun sürerse yanar), (3) telefon adaptörü yük altında iki servoya yetmiyor.
- Teşhis planı: adaptör çekili kalsın; mod 4 yüklendi mi kontrol; menteşe somunu gevşetilip uzun U'nun serbest sallanması kontrolü; tek servo ile ayrı ayrı test.
- hazal (01:36): "Bu tilt servosundaki çivilerin birisi içte birisi dışta bu sıkıntı yaratıyor olabilir mi, bir de pan ve tilti farklı yere monte etmiş, ikisini karıştırmış olabilirim. U braketler biraz sıkıydı şimdi onları gevşettim"
- Değerlendirme: kol braketin içinde, iki vida dışarıdan metalden kola girmiş → doğru bağlantı. Vida yönü tek başına sorun değil; sorun ancak içeri taşan vida ucu dönen servo gövdesine/çerçeveye sürtünürse olur. Pan/tilt karışması mekanik hasar yaratmaz: sadece hangi servonun hangi hareketi yaptığı değişir, D11/D12 turuncu kabloları yer değiştirilerek düzeltilir. U braket menteşesini gevşetmek sıkışmayı gidermek için doğru adım.
- hazal (01:38): "Şu an elimle çevirince böyle oluyor" — 28 sn video, elle çerçeveyi çeviriyor. Kareler: menteşe gevşetildikten sonra tilt çerçevesi pivot etrafında dönebiliyor.
- Uyarı: servoyu elle çevirmek (özellikle güç varken) dişlileri zorlar/kırabilir; test elle değil, mod 4 koduyla ve dokunmadan yapılmalı.
- ✅ Montajlı test (mod 4) başarılı (5 Ara, 01:41): `adim3b-30-mod4-test.gif`, kareler `adim3b-31-mod4-test-kareler.jpg`. hazal alttaki pan servoyu elinde tuttu; karelerde önce bütün çerçeve pan ekseni etrafında dönüyor, sonra iç U braket menteşe etrafında eğiliyor. Sorun 9'un çözümü: menteşe somunu gevşetildi + servolar elle zorlanmadı, hareket kod ile yaptırıldı.

#### Sorun 10: Tilt servo braketi döndürmek yerine kendi gövdesi dönüyor (5 Ara, 01:46)
- hazal: "Dıştaki pan servo gayet iyi dönüyor ama içteki tilt U braketleri döndürmek yerine kendisi dönüyor". Önceki "3b bitti" değerlendirmesi erkendi; karelerden tilt'in gövdesinin serbest olduğu fark edilmemişti.
- Neden: servo mili gövdeye göre döner. Tilt servonun sadece kolu (uzun U'ya) bağlı, gövdesi hiçbir yere sabit değil → yük olan çerçeve yerine hafif olan gövde dönüyor (matkabın gövdesini tutmazsan matkabın kendisinin dönmesi gibi).
- Kural: her servonun gövdesi "alttaki/sabit" parçaya, kolu "üstteki/hareket eden" parçaya bağlanır. Tilt: gövde → pan koluna bağlı kısa U'nun yan koluna (kulak deliklerinden 2 vida, ya da kelepçe/yapıştırıcı), kol → uzun U.
- hazal (5 Ara, 02:24): "tamam bu oldu diye düşünelim geç bu aşamayı sıradaki yere gel" → Tilt gövde sabitlemesi AÇIK İŞ olarak bırakıldı (Adım 12 PID ayarından önce mutlaka yapılmalı). Adım 6b'ye geçildi.

### Adım 6b — ESP32-CAM'i FTDI ile bağlama (5 Ara, 02:24)
- Servo adaptörü çekili; servolar breadboard'da kalabilir. ESP32-CAM 5V'u aynı + rayından alacak.
- hazal (5 Ara, 23:14): kamera şeridini takma adımının daha detaylı açıklanmasını istedi. Parçalar (FPC konnektör, kilit kapağı, şerit, temas çizgileri, siyah takviye) tek tek incelenip adım adım takıldı.
- hazal (5 Ara, 23:20): kamera şeridini taktı (`adim6b-03-kamera-takildi.jpeg`). Fotoğraf yandan/açılı: şerit konnektöre girmiş görünüyor, lens dışarı bakıyor; kilidin kapalı olduğu bu açıdan net seçilemedi → çekme testi + üstten fotoğraf istendi.
- ✅ hazal (23:21): "tamam oldu bu adım testten geçti" → kamera şeridi çekme testini geçti. Sırada FTDI jumper 3.3V + kablolar.
- ✅ hazal (23:23): FTDI jumper 3.3V'a alındı. Sırada FTDI ↔ ESP32-CAM kabloları (GND, TX→U0R, RX→U0T).
- hazal (23:24): "GND'yi CN11'den alabilir miyim" → Nucleo CN11'deki GND'ler de ortak toprağa bağlı, çalışır; ama FTDI GND'yi doğrudan ESP32-CAM GND'ye bağlamak önerildi (sinyalin referansı en kısa yoldan, kablo karmaşası az). ESP32-CAM'de 3 GND var: biri FTDI, biri IO0 köprüsü, 5V yanındaki de breadboard − rayı için.
- hazal (23:28): pinout görseliyle "CN6 no 8 alsam" → **DİKKAT:** CN6 pin 8 = **VIN** (GND değil). CN6'da GND pin 6 ve 7. Görselde işaretlediği CN10 pin 20 ve CN7 pin 8 de GND. Yanlış pin (VIN) GND yerine kullanılırsa kısa devre/hasar riski → düzeltildi.
- hazal (23:29): FTDI GND → Nucleo CN7 pin 8 (GND). Geçerli, çünkü Nucleo GND, breadboard − rayı (sarı kablo) ve ESP32-CAM GND'si (adım 4'te − rayına gidecek) ortak toprakta birleşiyor. Not: ESP32-CAM GND'sinin − rayına bağlanması bu yüzden şart.
- hazal (23:30) Nucleo pinout görselinde bağlanacak yerlerin işaretlenmesini istedi → işaretli görsel hazırlandı: `adim6b-04-nucleo-baglanti-isaretli.png`.
- hazal (23:34): USB-TTL için takılacak yerlerin çizilmesini istedi → bağlantı şeması çizildi: `adim6b-05-ftdi-esp32cam-baglanti.png` (①TX→U0R ②RX→U0T ③GND ④5V→+ray ⑤GND→−ray ⑥IO0↔GND).
- hazal (23:44): FTDI–ESP32-CAM kablolama fotoğrafları. FTDI başlığında 6 pinden 3'ü dolu: uçtaki siyah (GND), 4. yeşil (TX), 5. mavi (RX); CTS/VCC/DTR boş → plana uygun görünüyor. Jumper 3 pinin bir ucunda; 3.3V tarafı olduğu yazıdan teyit istendi. ESP32-CAM fotoğrafları modül (anten) yüzünden çekildiği için pin yazıları görünmüyor → renk-pin eşleşmesi hazal'dan istendi.
- hazal (23:46): ESP32-CAM güç kablolarını kartın ucundaki '5V' ve 'GND' yazan pinlerden aldı (breadboard'a). Kalan teyit: + / − ray yönü, jumper 3.3V, U0R/U0T renkleri, IO0 köprüsü.
- ✅ 6b bağlantı tamam (23:46, hazal "kontrol ettim").

### Adım 6c — İlk kod yükleme ve kamera testi (5 Ara, 23:47)
- Test kodu yazıldı: `Desktop\gimbal\esp32cam_test\esp32cam_test.ino` (kopya: `code/esp32/esp32cam_test/`). Kod: PSRAM var mı, kamera başlatılabiliyor mu (GC2145 için RGB565, QVGA), sensör kimliği (PID 0x2145 bekleniyor), saniyede 1 kare alıp boyut + orta piksel değeri yazar.
- Arduino ayarları: Board "AI Thinker ESP32-CAM", Port = FTDI'ın COM'u, Serial Monitor 115200. Yükleme: IO0-GND köprüsü takılı + RST; yükleme bitince köprü çıkarılıp RST.
- hazal (23:50): "Bu sağ uçtan bilgisayara takayım mı" → evet, FTDI mini-USB → bilgisayar (önce adaptör, sonra FTDI).
- hazal (23:55): "pan tilt servolar dönüyorken mi USB-TTL'yi bağlayayım" → Hayır: servolar aynı 5V rayından ani akım çekip voltajı düşürür, ESP32-CAM resetlenebilir (brownout) ve yükleme bozulabilir. Bu adımda Nucleo USB'si çıkarılarak servolar durduruldu. freertos.c mod 1'e (servolar ortada sabit) geri çevrildi; Nucleo'ya sonra yüklenecek.

#### Sorun 11: FTDI bilgisayarda COM portu olarak görünmüyor (6 Ara, 00:03)
- Arduino'da sadece COM3 ve COM4 var; FTDI çıkarılınca ikisi de kalıyor → bunlar bilgisayarın kendi portları, FTDI hiç tanınmamış.
- Olası nedenler: (1) sadece şarj eden (veri hattı olmayan) USB kablo, (2) FTDI sürücüsü yüklü değil, (3) FTDI'ın USB girişi tam oturmamış.
- Teşhis: FTDI'daki LED yanıyor mu, Nucleo'nun (veri taşıdığı bilinen) mini-USB kablosuyla dene, Aygıt Yöneticisi'nde "FT232R USB UART" / ünlemli aygıt var mı.
- Aygıt Yöneticisi: COM3/COM4 = Bluetooth seri portları. FTDI 'Bağlantı noktaları'nda yok; 'Diğer aygıtlar' başlığı var (sürücüsüz aygıt olabilir).
- ✅ Sorun 11 çözüldü (00:08): Nucleo'nun mini-USB kablosuyla FTDI COM6 olarak göründü → önceki kablo sadece şarj kablosuymuş (veri hattı yok, LED yine de yanıyordu).

#### Sorun 12: Yükleme hatası "Failed to connect to ESP32: Invalid head of packet (0xFF)" (6 Ara, 00:12)
- Derleme başarılı (397 KB, %12). esptool COM6'ya bağlandı ama ESP32'den anlamsız veri aldı.
- Anlamı: kart yükleme moduna girmemiş ya da hat gürültülü. Olası nedenler: yükleme hızı yüksek (varsayılan 460800), RST zamanlaması, IO0 köprüsü yanlış pinde, GND yolu uzun (FTDI GND Nucleo üzerinden dolaşıyor).
- Çözüm sırası: Tools → Upload Speed 115200; "Connecting..." noktaları akarken RST'ye bas-bırak; IO0 köprüsünü kontrol; FTDI GND'yi doğrudan ESP32-CAM GND'ye bağla.
- 00:14: aynı hata tekrarladı. Teşhis için Serial Monitor (115200) ile RST'de kartın açılış mesajı okunacak: 'DOWNLOAD_BOOT' görünürse yükleme modu + RX hattı sağlam; anlamsız karakterse GND/hız; hiçbir şey yoksa TX/RX ya da güç.
- 00:16: Serial Monitor 115200'de sürekli anlamsız karakter akıyor. Okunaklı açılış mesajı yok → büyük ihtimalle ortak GND / referans sorunu (FTDI GND Nucleo üzerinden dolaşıyor) ya da FTDI RX yanlış pinde. Öneri: FTDI GND'yi doğrudan ESP32-CAM GND'ye, RX'in U0T'de olduğunu teyit.
- 00:18: hazal: FTDI ile Nucleo arasında doğrudan bağlantı yok, FTDI GND zaten ESP32-CAM GND'de ('Nucleo üzerinden dolaşıyor' varsayımı yanlıştı). Sonraki teşhis: servoların kırmızı kablolarını + rayından ayırıp (güç gürültüsü/çekişi elensin) RST; pin yazılı yüzden kablo fotoğrafı istendi (kartın arka yüzünden bakınca pin sırası aynalanır, kayma riski).
- 00:23 pin fotoğrafları: flaş LED'li sıra, LED ucundan itibaren GND(siyah) · U0T(mavi) · U0R(yeşil) · VCC(boş) · GND+IO0(mor köprü) · IO16 · 3V3 → doğru. Karşı sıranın uzak ucunda 5V/GND (sarı/siyah) → doğru. Pin kayması yok.
- Yeni şüphe: ESP32-CAM'e hiç güç gelmiyor olabilir (beslenmeyen kartın TX'i boşta kalır, FTDI gürültüyü okur → sürekli anlamsız karakter ve 0xFF hatası). Breadboard'un iki kenarında ayrı ray çiftleri var; ESP32'nin 5V/GND'si şarj adaptörünün bağlı OLMADIĞI raylara takılmış olabilir.
- 00:25 hazal: "esp32 camda bir şey yanmıyor". Not: AI Thinker ESP32-CAM'de ayrı bir güç LED'i yok (arkadaki küçük kırmızı LED GPIO33'e bağlı, kod yakmadıkça sönük). Beyaz flaş LED'i RST'de ancak çok hafif kıpırdar. Yani LED'in yanmaması tek başına "güç yok" demek değil. Rayın beslendiğini doğrulamak için breadboard üstten fotoğrafı istendi.
- 00:27 breadboard fotoğrafları: tüm güç kabloları (adaptör kırmızı/siyah, kondansatör, servo kırmızı/kahverengi, ESP32 sarı/siyah) aynı kenardaki (a sütunu tarafı) ray çiftinde görünüyor → "yanlış ray çifti" şüphesi büyük ihtimalle elendi. Fotoğraf açısı yüzünden kabloların + (kırmızı çizgi, dış sütun) mı − (mavi çizgi, iç sütun) mı olduğu net görünmüyor. Sonraki kontrol: kutup (sarı ve adaptör kırmızısı + sütunda mı) ve adaptörün prizde olduğu; ardından Serial Monitor 115200 + RST ile açılış yazısı denemesi.
- 00:28 video: FTDI'nin kırmızı LED'leri yanıp sönüyor (bilgisayar↔FTDI tarafı çalışıyor). ESP32-CAM'de LED yok (bu kartta güç LED'i olmadığı için beklenen). Videonun üst kısmında kırmızı uçlu (kırmızı makaron/izole bant) kablo uçları boşta duruyor gibi görünüyor → adaptör kablosunun bir ucu ray yerine havada mı diye soruldu. Kesin test: Serial Monitor 115200 + RST.
- 00:30 hazal: "ben espde rst basınca kayan ok bir anda duruyor daha fazla garip mesaj gelmiyor". Tools ayarları: AI Thinker ESP32-CAM, COM6, Upload Speed 115200 → doğru. Sonuç: RST ekrandaki akışı etkiliyor → ESP32-CAM ELEKTRİK ALIYOR (güç şüphesi elendi). Garip akış büyük ihtimalle karttaki eski programın farklı hızda yazdığı çıktı ya da tekrar tekrar açılma. RST'den sonra (IO0 köprüsü takılıyken) kart yükleme modunda sessizce bekliyor olmalı → hemen Upload denemesi istendi.
- 00:32 Upload yine aynı hata: "Connecting......  Invalid head of packet (0xFF): Possible serial noise or corruption".
- Yeni (güçlü) şüphe: birçok ESP32-CAM kopyasında flaş LED'li sıranın EN UÇTAKİ "GND" pini (U0T'nin yanındaki) aslında toprağa BAĞLI DEĞİL (bazı kartlarda "GND/R" yazar). FTDI GND'si tam bu pine takılı → FTDI ile ESP32'nin ortak GND'si yok → hat gürültü okur (0xFF, anlamsız karakterler). Çözüm: FTDI GND kablosunu o pinden çıkarıp breadboard'un − rayına (ESP32'nin 5V yanındaki GND'sinin bağlı olduğu ray) taşı. Erkek-dişi jumper gerekir.
- 00:37 FTDI GND'si breadboard − rayına taşındı → İLERLEME: "Connected to ESP32 on COM6, Chip type ESP32-D0WDQ6 (rev v1.1), MAC fc:e8:c0:c0:b6:b8". Yani GND sorunu buydu (uçtaki GND pini bağlantısız). Sorun 12 kısmen çözüldü.
- Ama "Uploading stub flasher..." sırasında "Invalid head of packet (0x65)". 0x65 = 'e' harfi → büyük ihtimalle kart aktarım ortasında yeniden başladı ve açılış yazısı ("ets ...") geldi. Olası sebep: "Connecting..." sonrası RST'ye ikinci kez basmak ya da gerilim düşmesi. Tavsiye: bağlanınca RST'ye dokunma; servo kırmızıları raydaysa çıkar.
- 00:38 3. deneme (RST'ye ikinci kez basılmadı): bağlandı, stub çalıştı, bootloader + partitions + boot_app0 yazılıp doğrulandı. Ana program (esp32cam_test.ino.bin) yazılırken %7.2'de "No more data to read from the serial port" ile koptu. Yorum: flash yazımı sırasında kart yeniden başladı / bağlantı koptu → en olası sebep anlık güç düşmesi (telefon şarj adaptörü + breadboard + ince jumper'lar) ya da kabloya dokunma/oynama. Tavsiye: yükleme sırasında kablolara dokunma, servo kırmızıları raydaysa çıkar, tekrar dene; tekrarlarsa güç kaynağı değiştirilecek.
- 00:42 hazal: "ttl aşırı sıcak şu anda yakmış falan olabilir miyim". Hemen her şeyin (FTDI USB + adaptör) çıkarılması istendi. Şüphe: yeni taşınan FTDI GND kablosu yanlışlıkla + rayına (5V) girmiş olabilir → adaptörün 5V'u FTDI'nin GND'sine, oradan ESP32 üzerinden FTDI'nin TX/RX pinlerine akım yolu → ısınma (ve %7'de kopma). Soğuyunca kablo yeri fotoğrafı istendi.
- 00:44 hazal: "gözüküyo ama taktığım anda aşşşırı ısınıyor" (COM6 görünüyor ama FTDI takılır takılmaz çok ısınıyor). Hemen çıkarması istendi. Pinlerine hiç kablo takılı değilken de ısınıyorsa FTDI büyük ihtimalle içten hasar görmüş → kullanılmamalı. Yedek plan: Nucleo'nun ST-Link'ini USB-seri çevirici olarak kullanmak (F401'i RST'de tutup D0/D1 üzerinden) ya da yeni FTDI / ESP32-CAM-MB alt kartı.
- 00:47 hazal: "hiçbir kablo yokken de inanılmaz ısınıyor" → FTDI FT232RL İÇTEN BOZULDU (Sorun 13). Kullanım dışı. Muhtemel sebep: GND kablosu taşınırken + rayına (adaptör 5V) değmesi/girmesi. Ders: kablo taşırken her şeyin fişi çekili olmalı ve kablonun girdiği sütun (kırmızı +/mavi −) kontrol edilmeli.
- Yedek plan: Nucleo'nun ST-Link sanal COM portunu USB-seri çevirici olarak kullanmak. F401'i RESET'te tut (CN6 RESET → GND), ESP32 U0T → D1 (PA2, ST-Link RX'e gider), U0R → D0 (PA3, ST-Link TX'ten gelir), Nucleo GND → breadboard − rayı. Nucleo 5V raya BAĞLANMAZ. Öncesinde − rayın gerçekten − olduğu fotoğrafla doğrulanacak (Nucleo'yu korumak için).
- 00:50 hazal: "şu an bana adaptör kablosu zart zurt kullanmadan ucuz parçaların yedekleriyle almam gereken yeni her şeyin listesini robotistandan at". Robotistan alışveriş listesi verildi: FTDI programlama kartı x2, 5V 2A adaptör (5.5x2.1), klemensli DC jak x2, DT-830D multimetre, F-M/F-F/M-M jumper setleri, yedek MG90S, istersen yedek ESP32-CAM (RHYX M21-45). ESP32-CAM-MB alt kartı Robotistan'da bulunamadı.
- 00:55 hazal ESP32-CAM-MB alt kartını Türk sitelerinde bulmamı istedi. Sonuç: tek başına MB kartı satan stoklu bir Türk mağazası bulunamadı. direnc.net'te "ESP32-CAM + OV2640 + ESP-CAM-MB adaptör" seti var ama tükendi. Görsu Elektronik'te "ESP32-CAM-CH340 Development Board Test Board" (OV2640, ~287 TL + KDV) var; bu isim genelde ESP32-CAM + MB seti için kullanılıyor, fotoğraftan doğrulanmalı. Tek başına MB kartı için AliExpress önerildi.
- 00:57 hazal Robocombo linki buldu: "ESP32-CAM-MB USB Modül - CH340C - ESP21-CAM Adaptör" (stok 292, CH340C, sadece alt kart). Doğru ürün olarak onaylandı. Not: MB kartı ESP32-CAM'in 5V'unu USB'den verir → servoları ayrı adaptörle beslemeye devam.
- 01:00 hazal: "bunların olay ne" (5V 2A adaptör + klemensli DC jak). Ne oldukları ve breadboard'a nasıl bağlanacakları detaylı açıklandı.
- 01:03 hazal'ın Robocombo sepeti: ESP32-CAM-MB (74 TL) ✓, DT-830D multimetre (153.5 TL) ✓, PL2303 USB-TTL x4 (Windows'ta sahte PL2303HX sürücü sorunu riski → CP2102/CH340 önerildi, 1-2 adet yeter), "Klemens girişli ERKEK DC jak" ✗ (adaptör fişi erkek, DİŞİ jak gerekir; adaptör de sepette yok).

## 6 Aralık 2026

*Not: Bu notlardaki "Adım 6/7/8", adimlar/README.md sayfasında sırasıyla 9–10, 11 ve 12. bölümlere karşılık geliyor.*

- 13:28 hazal FTDI'ı test etti: TX ile RX'i birleştirip (loopback) Docklight'tan "deneme 1" gönderdi. Sonuç: 14:27:45.352 TX "deneme 1" → 14:27:45.364 RX "deneme 1" (12 ms) ✔; ama 5,5 sn sonra "General I/O error on COM6 – General error while accessing the communication port" ✗.
- hazal'ın sorusu: "usb ttl mantıken çalışıyor haksız mıyım"
- Değerlendirme: Kısmen haklı. USB tarafı ve FT232RL'in TX/RX hattı veri taşıyabiliyor. Ama port birkaç saniye sonra koptu ve kart kablosuzken de aşırı ısınıyordu. Bu, çipin içinde bir yerin (muhtemelen 3.3V regülatörü ya da bir pinin koruma diyotu) fazla akım çektiğini gösteriyor. Isınma → çip ya da bilgisayarın USB koruması bağlantıyı kesiyor → I/O hatası. Böyle bir kart ESP32-CAM'e bağlanırsa yükleme yarıda kopar (dünkü %7 kopmasıyla aynı belirti) ve ESP32'ye ya da USB portuna zarar verebilir. Kullanılmaması önerildi; Nucleo köprüsü ya da ESP32-CAM-MB.
- 13:32 Düzeltme (hazal): I/O hatası FTDI'dan değil, kabloyu kendisi çektiği için çıkmış. İkinci loopback testinde (`adim9-01-ftdi-loopback.png`) "aaaaaaaaaaaaaa" üç kez gönderildi, üçü de 8–17 ms içinde doğru geri geldi ✔. hazal: "usb ttl ısınıyor ama çalışıyor bence". Sonuç: FT232RL'in veri yolu sağlam, ama kablosuzken bile ısınması anormal akım çektiğini gösteriyor. Karar: gözetimli, kısa bir yükleme denemesi yapılabilir (ısı kontrolü + GND kablosunun − sütununda olduğunun fotoğrafla teyidi). Aynı yerde tekrar koparsa Nucleo köprüsüne geçilecek; köprü şeması hazırlandı.
- 13:34 hazal: "servo bağlantılarını direkt çıkartıyorum breadboard sadece esp32 cam kod yüklemesi için burada olacak". Servo kabloları (kırmızı/kahverengi/turuncu) ve Nucleo bağlantıları sökülüyor; breadboard'da yalnızca adaptör (+/−), 470 µF kondansatör, ESP32-CAM 5V/GND ve FTDI GND kalacak.
- 13:46 Sadeleştirilmiş breadboard (`adim9-02-sade-breadboard.jpeg`), adaptör etiketi ve kondansatör kutusu (kullanılan 470 µF 16V). Not: QC3.0 ancak telefon D+/D− hatlarından "pazarlık" yaparsa 9/12V'a çıkar; kesik kablonun veri telleri bantlı ve bağlantısız → çıkış 5V kalır. 16V kondansatör 5V için uygun. Fotoğraf eğik olduğu için kablo sütunları kesin seçilemedi; FTDI GND kablosu breadboard'da görünmüyor → tepeden fotoğraf ve FTDI GND'nin yeri soruldu.
- 13:53 Sade kablolama kontrolü (adim9-03/04). FTDI: kahverengi en sağdaki GND'de, yeşil TX, mavi RX, DTR/VCC/CTS boş, jumper 3.3V ✔. ESP32-CAM flaş-LED sırası: uçtaki bağlantısız GND boş ✔, U0T/U0R'de mavi/yeşil, GND+IO0 mor köprü ✔; karşı sırada 5V/GND sarı/siyah ✔. Breadboard: kahverengi FTDI GND mavi çizgili (−) sütunda görünüyor ✔. Fotoğraftan seçilemeyen: sarı/siyah ikili soketin yönü (sarı dış/kırmızı çizgili sütunda olmalı) ve kondansatör şeridinin − tarafta olması → hazal'dan gözle teyit istendi, sonra güç.

### 6 Ara 15:00 — Sadeleştirilmiş bağlantıyla derleme
- hazal: "şu an derlendi" — esp32cam_test derlendi: 397595 bayt (%12 program alanı), global değişkenler 35140 bayt (%10). FTDI takılmadan derlendi (FTDI'ın takılı kalma süresini kısaltmak için).
- Sonraki: adaptör → FTDI (COM6) → RST bir kez → Upload. Sonuç bekleniyor.

### 6 Ara 15:03 — ✅ ESP32-CAM'e ilk kod yüklendi
- Sadeleştirilmiş bağlantıyla (breadboard'da sadece şarj adaptörü, 470µF, ESP32 5V/GND, FTDI GND) yükleme %100 bitti: "Wrote 397744 bytes (228271 compressed) ... in 20.8 s", "Hash of data verified", "Hard resetting via RTS pin". Ekran: adim9-05-yukleme-basarili.png
- Sonuç: Sorun 12/13 sonrası FTDI ısınsa da çalışıyor; önceki %7 kopması büyük ihtimalle servolar/kalabalık bağlantı ve kablo oynamasıydı.
- Sonraki: IO0 köprüsü çıkar → Serial Monitor 115200 → RST → sensör PID 0x2145 ve kare satırları beklenir.

### 6 Ara 15:10 — ✅ Kamera çalışıyor (ilk kareler)
- IO0 köprüsü çıkarıldı, Serial Monitor 115200, RST. Çıktı: "Kare 6..10: 320x240, 153600 bayt, orta piksel=0x7AB5 / 0x9AB5 / 0x39B5 ..." Ekran: adim10-01-ilk-kareler.png
- 153600 = 320×240×2 → her piksel 2 bayt (RGB565), GC2145 beklendiği gibi ham görüntü veriyor. Orta piksel değeri değişiyor → sensör gerçekten ışık görüyor.
- Adım 6 (ESP32-CAM ortamı + ilk görüntü) TAMAM.

### 6 Ara 15:12 — Adım 7: Görüntüyü bilgisayarda görmek (Wi-Fi)
- hazal: "geç"
- Karar: Görüntüyü seri port yerine Wi-Fi ile göstermek. Neden: 115200 baud'da tek 320x240 kare (153600 bayt) ~13 sn sürer, FTDI de ısınıyor; Wi-Fi'da yükleme sonrası FTDI gerekmez, ESP32 breadboard'dan beslenir.
- Yeni kod: Desktop\gimbal\esp32cam_web\esp32cam_web.ino — Wi-Fi'a bağlanır, web sunucusu açar: "/" canlı görüntü sayfası, "/stream" MJPEG akışı, "/foto" tek JPEG. GC2145 donanımsal JPEG yapmadığı için RGB565 kare frame2jpg ile yazılımla JPEG'e çevriliyor.
- Wi-Fi adı/şifresi hazal tarafından dosyaya yazılacak (şifre sohbete/depoya konmaz).

### 6 Ara 15:45 — Adım 6 açıklaması istendi
- hazal: "şimdi u 6. adımda esp32yi bağlarken ne yaptık hangi protokol kullandık kod tam olarak ne yapıyor bunları açıkla bana detaylı ardından adım 7ye geç"
- Anlatılanlar: FTDI = USB↔UART tercümanı (COM6); UART (TX/RX çapraz, 115200 baud, başlangıç/8 veri/bitiş biti, 3.3V seviye, ortak GND şart); 5V'un breadboard'dan gelme nedeni (Wi-Fi'da 300 mA+, FTDI karşılayamaz) ve 470µF'ın görevi; ROM bootloader + IO0 LOW = indirme modu, RST; esptool adımları (0x1000 bootloader, 0x8000 bölüm tablosu, 0x10000 uygulama, hash doğrulama).
- Kodda 3 protokol: UART (PC), SCCB (kamera ayar/PID, I2C benzeri), DVP (8 bit paralel görüntü; XCLK/PCLK/VSYNC/HREF). Kod satır satır: kamera config (LEDC→XCLK, RGB565 5-6-5, QVGA, frame buffer PSRAM), esp_camera_init, PID, loop'ta fb_get → orta piksel (120*320+160) → fb_return.
- hazal: "> kimliğini (PID) okuyor. — anlamadım bu kısmı" → Açıklama: buradaki PID = Product ID (sensörün fabrikada yazılmış ürün numarası; GC2145=0x2145, OV2640=0x26), Adım 5'teki PID kontrolcüsüyle ilgisi yok. Kütüphane bu numarayla hangi kamera olduğunu anlayıp ayarları seçiyor.
- hazal: "yani biz şu anda saniye başı kare kare görüntüyü kameracadan sccb ile alıp uart ile pcye yolluyoruz ama daha ekranda görmüyoruz mu" → Düzeltme: görüntü DVP (8 paralel hat) ile gelir, SCCB sadece ayar; PC'ye kare değil sadece özet satırı (boyut, orta piksel) UART ile gidiyor. Ekranda görmek Adım 7'de Wi-Fi ile.
- hazal: "o zaman şu anda kamere bir resmi görüyor bunun piksellerini büyüklüğünü makinenin anlayabileceği birkaç satırda yazıp bunu esp32deki rame dvp ile yolluyor ... bundan sonraki adımda bu satır satır bilgiyi resme bşlgisayrda mı çeviricez" → Düzeltme: kamera tam ham resmi (153600 bayt) DVP ile PSRAM'e verir; özet satırını ESP32'deki kod yazar. Adım 7'de JPEG'e çevirmeyi ESP32 yapar, Wi-Fi ile gönderir, tarayıcı doğrudan gösterir.
- hazal: "o zaman şu andaki özet olayı sadece test içinde biz normalde uart ile özet değil wifi ile jpeg göndericez jpeg de sadece wifi ile gönderilebiliyor ondan wifi kullanıyoruz" → Özet sadece test, doğru. Ama JPEG UART ile de gider (~15 KB, 115200'de ~1,5 sn/kare); Wi-Fi hız + kablosuzluk + tarayıcı için. Son sistemde görüntü PC'ye gitmez: FOMO ESP32 içinde çalışır, STM32'ye UART ile sadece 12 baytlık koordinat paketi gider. Wi-Fi görüntüsü kontrol ve eğitim fotoğrafı toplamak için.
- hazal: "he o zman wifi ile resim gönderme oalyı sadece ben kendi pcmde göreyim diye normalde sistem bunu kullanamyacak" → Evet: Wi-Fi görüntüsü geliştirme aracı (fotoğraf toplama, model sonucunu kutuyla görme); son sistemde kapatılabilir.

### 6 Ara 16:10 — Adım 7: dosya açma ve ağ sorunu
- Sorun: File>Open'da "Desktop\gimbal\esp32cam_web\esp32cam_web.ino Yol yok" → göreli yol yazılmıştı; tam yol C:\Users\User\Desktop\gimbal\esp32cam_web\esp32cam_web.ino ile çözüldü.
- hazal: "şu an ortak ağdayım ve bağlanmka için tarayıcı açma gibi adımlar istiyor kendi ağıma girmem laım mı bunu kullanırken" → Captive portal'lı ortak ağa ESP32 giremez, ayrıca bu ağlar cihazların birbirini görmesini engeller. Çözüm: telefon hotspot'u (2.4 GHz; iPhone'da "Uyumluluğu En Üst Düzeye Çıkar"), ESP32 ve bilgisayar aynı hotspot'a bağlanır.
- hazal: "benim telefonumda 500 mb kalmış yeter mi buna" → Yeter: ESP32↔PC görüntü trafiği hotspot'un yerel ağında kalır, mobil veri harcamaz. Bilgisayarın kendi internet kullanımı harcar; Windows'ta hotspot bağlantısı "Tarifeli bağlantı" yapılacak.
- hazal: "Şu an kendi internetimi bilgisayara bağlayamıyorum gözükmğyor" → Hotspot laptopta görünmüyor. Öneriler: Wi-Fi listesi yenile, iPhone'da cihaz adını basitleştir / Uyumluluk, Android'de 2.4 GHz bant + gizli değil; olmazsa USB tethering (ESP32 hotspot'a Wi-Fi ile bağlanır).
- hazal: "Bağlanıyor diye sonu gelmiyo" → Laptop iPhone hotspot'u "HAZAL KONDAKÇI"da "Ağ gereksinimleri denetleniyor"da takılıyor. Uyumluluğu En Üst Düzeye Çıkar kapalıydı, adda Ç var. Çözüm önerisi: uyumluluğu aç, telefon adını "gimbal" yap, gerekirse eski ağı unut.
- 16:35 Laptop hotspot'a bağlandı ("Geldi int"; eski kayıt unutulup yeniden bağlanınca). esp32cam_web derlendi (FTDI takılı değilken), 16:43 yüklendi: 1109136 bayt (720376 sıkıştırılmış), 65.5 sn, hash doğrulandı. adim11-01-web-yukleme.png
- 16:45 Sorun 14: Serial Monitor: "Kamera hazir" ama "HATA: Wi-Fi'a baglanamadi" (20 sn). Olası nedenler: koddaki ağ adı telefondakiyle birebir değil (harf/Ç), ya da iPhone "Uyumluluğu En Üst Düzeye Çıkar" kapalı (5 GHz). Koda teşhis eklendi: bağlanmadan önce görülen ağları listeler (<-- BU işareti) ve hata durum kodunu yazar (1=ağ yok, 4=şifre). Yeniden yükleme bekleniyor.
- hazal: "İsmi değiştiremedim" / "Tekrar deneyim mi" → Ağ adı "HAZAL KONDAKÇI" kaldı; Uyumluluğu En Üst Düzeye Çıkar artık AÇIK (ilk denemede kapalıydı, muhtemel neden). Koda ek: Türkçe harfleri yok sayan karşılaştırma (sadeceAscii) ile taramadaki ağ adını birebir kullanma. Yeniden yükleme bekleniyor.
- 17:00 IO0 köprüsü takılıyken RST → "waiting for download" (hazal: "niye böyle duruyo") → köprü çıkarılıp RST ile çözüldü.
- 17:02 ✅ Sorun 14 çözüldü: ESP32 "HAZAL KONDAKÇI" hotspot'una bağlandı (IP 172.20.10.2). Asıl neden: iPhone "Uyumluluğu En Üst Düzeye Çıkar" kapalıydı (5 GHz). Tarama listesinde hotspot görünmedi (iPhone hotspot'u gizli/talep üzerine yayınlıyor) ama bağlantı oldu. adim11-02-wifi-baglandi.png
- 17:05 ✅ İLK CANLI GÖRÜNTÜ tarayıcıda (adim11-04-ilk-canli-goruntu.png). Görüntü pembe-beyaz ve bulanık: yakın nesne / lens filmi / renk sırası kontrol ediliyor.
- hazal: "görüntü net geliyor sace biraz yavaş" → Beklenen: GC2145'te JPEG yazılımla (frame2jpg) yapılıyor + hotspot gecikmesi. Son sistemde JPEG/Wi-Fi yok, FOMO küçük kareye bellekte bakar → etkilemez. Opsiyon: kalite düşür / 160x120. Renk ve yön kontrolü soruldu.
- hazal: "serial port da okey" → Akış 2.1–4.3 kare/sn (adim11-05-akis-hizi.png). Renk/yön kontrolü bekleniyor.
- hazal: "adım 7de ne yaptığımızı detaylıca açıkla tarayıcıya bağlanma olayını da açıkla" → Anlatıldı: 2.4/5 GHz, captive portal + istemci izolasyonu, yerel ağ/IP/DHCP (telefon 172.20.10.1, ESP32 172.20.10.2), port 80, HTTP GET /, HTML, /stream MJPEG (multipart/x-mixed-replace), http vs https uyarısı; kod parça parça (STA modu, setSleep, tarama, sadeceAscii, server.on yönlendirmeleri, frame2jpg kalite 80/70, free(jpg) bellek sızıntısı, fps ölçümü), hız sınırının frame2jpg'den gelmesi.
- 17:15 hazal: "bunları da adım adım yerine ileride koyacaksın sende kalsın" → İleride depodaki adimlar/README.md'ye (Adım 6c/7) eklenmek üzere saklandı: adim11-03-baglandi-ip.png (Baglandi! 172.20.10.2) ve adim11-06-canli-goruntu.gif (canlı akış ekran kaydı). Depo güncellenirken bunlar eklenecek.

### 6 Ara 17:16 — Adım 8 başlangıcı: veri toplama
- hazal: "devam et" (Adım 7 tamam kabul edildi).
- Adım 8 planı anlatıldı: Edge Impulse + FOMO; 60–100 fotoğraf → kutu etiketleme → eğitim → ESP32'ye gömme. Hedef seçimi soruldu (öneri: renkli top/küçük oyuncak). hazal'dan Edge Impulse hesabı açması istendi. Sonraki: Wi-Fi sayfasına "Kaydet" butonu.
- Karar: hedef = "Renkli top veya küçük oyuncak".
- esp32cam_web.ino'ya /kayit sayfası eklendi: /foto'yu JS ile sürekli çeker (WebServer tek iş yapar, akış açıkken /foto cevaplanamaz), "Kaydet" butonu / boşluk tuşu → hedef_001.jpg... İndirilenler'e. Deneme: 5 fotoğraf.
- Sorun 15: hazal: "veri topla diyince sol üstteki sekme dönüyor sadece hiçbir şey olmadı veri toplaya basınca biraz yavaşlıyor görüntü o da var" → /kayit ERR_CONNECTION_TIMED_OUT. Neden: WebServer tek iş yapar; ana sayfadaki MJPEG akışı (akis() döngüsü) sunucuyu kilitliyor, sekme değişince client.connected() hemen false olmuyor. Çözüm: "/" artık kayıt sayfası (polling /foto, kilitlemez), eski akış /eski'de; akis() içinde client.write eksik yazınca döngüden çıkılıyor. Yeniden yükleme bekleniyor.
- ✅ 17:46 Sorun 15 çözüldü: yeni kodla "/" = Veri toplama sayfası; Kaydet ile hedef_001..013.jpg (8–13 KB) İndirilenler'e indi (adim12-01-kaydet-calisiyor.png). Deneme fotoğrafları (gerçek hedef değil) eğitimde kullanılmayacak. Gerçek veri toplama evde, topla yapılacak.

## 7 Aralık 2026
- 12:46 PR #3 birleştirildi (6 Ara adımları depoda: bölüm 9b–12, hata 13–15).
- 12:48 Adım 8a başladı: veri toplama. Plan: kamera sabit, ~90 fotoğraf (yakın / orta / uzak / farklı arka plan-ışık / topsuz), boşluk tuşuyla kaydet, sonra `Desktop\gimbal\veri\top` klasörüne taşı.
- 14:42 1. tur: 112 fotoğraf (hepsi 320x240) incelendi.
  - Değerlendirme: yeşil top üç farklı arka planda (duvar, kot, mor kumaş) net ayrılıyor.
  - Eksik 1: neredeyse her karede el var. Model eli de öğrenebilir, elsiz (masa/yer) fotoğraf lazım.
  - Eksik 2: çok yakın karelerde top aşırı pozlanıp beyazlaşmış ya da kadrajdan taşmış (10, 11, 31, 32, 57, 60, 108 çıkarılacak).
  - Eksik 3: uzak çekim az.
  - Eksik 4: topsuz sahne yok.
- 14:50 2. tur: 54 fotoğraf. Elsiz top masada (farklı mesafe, konum, gölge) + gri zeminde uzak çekimler.
- 14:54 3. tur: 9 topsuz sahne. Kontrol:
  - Dosya adları çakışıyordu (hedef_031 ≠ hedef_031 (1)). Bozuk 7 fotoğraf küçük görüntü karşılaştırmasıyla bulundu.
  - hedef_054 (1) ile hedef_055 (1) aynı dosyaydı.
  - 7 bozuk + 1 kopya + 2 zip `veri\_cikarilanlar` klasörüne taşındı (silinmedi).
  - Kalan: 167 fotoğraf (157 toplu, 10 topsuz).
- 14:56 Son kontrol: 167 jpg, hepsi 320x240 açılıyor, kopya yok.
- 15:00 Edge Impulse projesi açıldı. Hedef cihaz Cortex-M4F'ten **Espressif ESP-EYE (ESP32 240MHz)**'ye çevrildi.
- 15:05 Edge Impulse API ile bağlantı: Dashboard → Keys'ten admin API anahtarı oluşturuldu, gizli ortam değişkenine (`EI_API_KEY`) konuldu. Anahtar sohbete, koda ve depoya yazılmadı.
- 15:10 Veri yükleme ve otomatik etiketleme:
  - Etiketleme yöntemi single_label → object_detection (kutu / nesne tespiti).
  - 167 fotoğraf yüklendi: 133 eğitim, 34 test (~%80/%20). Dosya adlarındaki boşluk/parantez sadeleştirildi ("hedef_001 (1).jpg" → "hedef_001_1").
  - Otomatik kutu, klasik görüntü işlemeyle (makine öğrenmesi değil): HSV renk eşiği (ton 38–95, doygunluk ≥ 22), en büyük leke. Aşırı pozlanan top için ek kural: G − R > 12.
  - Sonuç: 154/167 fotoğrafta kutu. Kontrol listesi: 012_1, 013_1, 029, 030, 033, 043, 051, 058, 059, 061, 065, 079–084.
  - Impulse: 96x96 squash, Image RGB, FOMO MobileNetV2 0.35. Eğitim henüz başlatılmadı.
- 15:25 Depo düzenlemeleri:
  - Canlı görüntü kaydı ve 3 servo videosu GIF yapılıp sayfaya gömüldü (GitHub .MOV/.mp4'ü sayfada oynatmıyor, sadece bağlantı olarak gösteriyor).
  - Telefon fotoğrafları EXIF döndürme bilgisine göre düz çevrilip 1280 piksele küçültüldü.

## 8 Aralık 2026
- 15:01 Edge Impulse'ta bütün kutular elle kontrol edildi, **11 hatalı kutu** bulundu (Hata 16):
  - Kutusu küçük ya da kayık: 061, 059, 051, 046, 034, 030, 028, 012_1.
  - Kutusu hiç yok: 058, 043, 033.
  - Sebep: aşırı ışıkta top beyaza kaymış, renk kuralı sadece yeşil kalan kenarı yakalamış ya da hiçbir şey bulamamış.
  - Çözüm: 11 kutu ızgaralı görüntüde ölçülerek elle yeniden çizildi ve güncellendi.
  - Önlem: kamera pozlamasını (AE seviyesi) düşürmek, ters ışıktan kaçınmak, parlaklık augmentation'ı.
- 15:07 Eğitim öncesi son kontrol: 167 fotoğrafın hepsi (test grubu dahil) kutularıyla tekrar incelendi. 10 hata daha: 013_1, 027, 029 (kutu yoktu), 045, 052, 064, 065, 079, 110, 056. Çoğu test grubunda. Sebep yine beyaza kayan top. Elle düzeltildi. Toplam 21 düzeltme. Son durum: 158 kutulu, 9 topsuz. Ayarlar doğru: object detection, 133/34, 96x96 squash + RGB + FOMO MobileNetV2 0.35, ESP-EYE. Eğitim onay bekliyor.
- 15:18 İlk FOMO eğitimi (60 tur, lr 0.001, int8). Doğrulama F1 %91,7. Test: int8 32/34 (hedef_065 bulunamadı, hedef_024'te parmakta yanlış tespit), float32 34/34. Edge Impulse tahmini ESP-EYE'da ~979 ms/kare.
- 15:42 Model Arduino kütüphanesi (int8, EON) olarak indirildi. `esp32cam_fomo.ino` yazıldı: kare eğitimdeki gibi "squash" ile 96x96'ya küçültülüyor (örnek kod ortadan kırpıyordu, eğitimle uyuşmazdı). esp32 core 4.0.0 ile ilk denemede derlendi (478 KB, %15).
- 23:52 Kod yüklendi. İlk çalışma: kamera+küçültme ~50 ms, model ~791 ms (~1,2 kare/sn). Top yokken "YOK".
- 23:56 Top kameranın önündeyken de "YOK" çıktı. Görmek için `esp32cam_fomo_web.ino` yazıldı: tarayıcıda kamera karesi + bulunan merkez + modele giren 96x96 görüntü.

## 9 Aralık 2026
- 00:45 Teşhis:
  - Aynı int8 model bilgisayarda tarayıcıdaki 96x96 görüntüyle çalıştırıldı: güven 0,17 (eşik 0,5). Eğitim fotoğraflarında 0,76–1,00. → ESP32 kodu doğru, sorun model.
  - Topun rengi: gündüz (eğitim) RGB ≈ (209, 233, 223) nane yeşili; akşam lambasında ≈ (219, 231, 162) sarı-yeşil. Model renge bağlı kalmış (Hata 18). Kırmızı kazak gibi arka planlar eğitimde yoktu.
  - Bej zeminde güven 0,9+, kırmızı kazak önünde çoğunlukla "YOK". Top dururken bile sonuç YOK ↔ TOP arasında gidip geliyor.
  - ~1 kare/sn'de hızlı hareket eden top kaçıyor, yavaş harekette yakalanıyor (Hata 19). Tarayıcı sürümünde JPEG + Wi-Fi yüzünden daha da yavaş.
- 01:00 Plan: önce farklı ışık (akşam lambası, loş, gündüz) ve arka planlarda (kırmızı, karışık, koyu, beyaz) yeni veri + topsuz sahneler, yeniden eğitim; sonra hız (FOMO 0.1 / daha küçük giriş). Web sayfasına yeni veri için "Kaydet" (boşluk tuşu) eklendi.
- 01:05 Kamerayı veri toplamadan önce pan-tilt'e takma kararı (veri son sistemin bakış açısıyla toplansın). Malzeme: bant var; çift taraflı bant ve kablo bağı yok, alınacak.
- 02:00 Kit içindeki küçük siyah tutucu tilt servonun gövdesine geçirildi, ESP32-CAM tutucunun ayağına bantla geçici olarak takıldı. Dikkat: kartın alt pinleri metale değmemeli, eğilirken kart U'nun alt çubuğuna çarpabilir (servolu testte küçük açıyla denenecek), kablolar gevşek.
- 02:02 Günün sonu. Sıradaki: tarayıcıda görüntü yönü kontrolü, ardından yeni veri toplama.
