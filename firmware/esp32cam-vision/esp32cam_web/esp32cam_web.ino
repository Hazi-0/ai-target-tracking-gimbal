// Adim 7 - ESP32-CAM goruntusunu tarayicida gormek (Wi-Fi)
// ESP32-CAM ev Wi-Fi'ina baglanir, kucuk bir web sunucusu acar.
// Bilgisayarda/telefonda tarayiciya Serial Monitor'de yazan adresi yazinca
// canli goruntu gorunur.
// GC2145 donanimsal JPEG yapmaz: kare RGB565 alinir, yazilimla JPEG'e cevrilir (frame2jpg).
#include "esp_camera.h"
#include "img_converters.h"
#include <WiFi.h>
#include <WebServer.h>

const char *WIFI_ADI   = "AG_ADINI_YAZ";
const char *WIFI_SIFRE = "SIFREYI_YAZ";

#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

WebServer server(80);

bool kameraBaslat() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer   = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM; c.pin_d1 = Y3_GPIO_NUM; c.pin_d2 = Y4_GPIO_NUM; c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM; c.pin_d5 = Y7_GPIO_NUM; c.pin_d6 = Y8_GPIO_NUM; c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM; c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM; c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size   = FRAMESIZE_QVGA;     // 320x240
  c.fb_count     = 1;
  c.fb_location  = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode    = CAMERA_GRAB_LATEST;
  return esp_camera_init(&c) == ESP_OK;
}

// Ana sayfa: icinde canli goruntu olan basit bir HTML
void anaSayfa() {
  server.send(200, "text/html",
    "<html><head><meta name=viewport content='width=device-width'>"
    "<title>Gimbal Kamera</title></head>"
    "<body style='background:#222;color:#eee;font-family:sans-serif;text-align:center'>"
    "<h3>ESP32-CAM canli goruntu</h3>"
    "<img src='/stream' style='width:100%;max-width:640px'>"
    "<p><a style='color:#8cf' href='/foto'>Tek fotograf</a> | "
    "<a style='color:#8cf' href='/kayit'>Veri toplama (Kaydet)</a></p>"
    "</body></html>");
}

// Veri toplama sayfasi: canli akis yerine /foto'yu tekrar tekrar ister
// (sunucu ayni anda tek is yapabildigi icin akis acikken /foto cevaplanamaz).
// "Kaydet" butonu ekrandaki kareyi bilgisayara hedef_001.jpg, hedef_002.jpg... diye indirir.
void kayitSayfasi() {
  server.send(200, "text/html", R"rawliteral(
<html><head><meta name=viewport content='width=device-width'><title>Veri Toplama</title></head>
<body style='background:#222;color:#eee;font-family:sans-serif;text-align:center'>
<h3>Veri toplama</h3>
<img id=g style='width:100%;max-width:640px;background:#000'><br><br>
<button id=b style='font-size:22px;padding:10px 40px'>Kaydet</button>
<p id=d>Kaydedilen: 0</p>
<p style='color:#aaa'>Klavyede bosluk tusu da Kaydet yapar. Fotograflar Indirilenler klasorune iner.</p>
<script>
let n=0, son=null;
async function dongu(){
  try{
    const r=await fetch('/foto?t='+Date.now());
    const blob=await r.blob();
    if(son) URL.revokeObjectURL(son.url);
    son={blob:blob,url:URL.createObjectURL(blob)};
    document.getElementById('g').src=son.url;
  }catch(e){}
  setTimeout(dongu,50);
}
function kaydet(){
  if(!son) return;
  n++;
  const a=document.createElement('a');
  a.href=URL.createObjectURL(son.blob);
  a.download='hedef_'+String(n).padStart(3,'0')+'.jpg';
  a.click();
  document.getElementById('d').textContent='Kaydedilen: '+n;
}
document.getElementById('b').onclick=kaydet;
document.addEventListener('keydown',e=>{if(e.code==='Space'){e.preventDefault();kaydet();}});
dongu();
</script></body></html>
)rawliteral");
}

// Tek kare JPEG
void tekFoto() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { server.send(500, "text/plain", "kare alinamadi"); return; }
  uint8_t *jpg = nullptr; size_t jpgLen = 0;
  bool ok = frame2jpg(fb, 80, &jpg, &jpgLen);
  esp_camera_fb_return(fb);
  if (!ok) { server.send(500, "text/plain", "jpeg cevrilemedi"); return; }
  server.sendHeader("Content-Disposition", "inline; filename=foto.jpg");
  server.setContentLength(jpgLen);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char *)jpg, jpgLen);
  free(jpg);
}

// Canli akis (MJPEG): art arda JPEG'ler gonderilir, tarayici video gibi gosterir
void akis() {
  WiFiClient client = server.client();
  client.print("HTTP/1.1 200 OK\r\n"
               "Content-Type: multipart/x-mixed-replace; boundary=kare\r\n\r\n");
  uint32_t sayac = 0, t0 = millis();
  while (client.connected()) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) { delay(10); continue; }
    uint8_t *jpg = nullptr; size_t jpgLen = 0;
    bool ok = frame2jpg(fb, 70, &jpg, &jpgLen);
    esp_camera_fb_return(fb);
    if (!ok) continue;
    client.printf("--kare\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)jpgLen);
    size_t yazilan = client.write(jpg, jpgLen);
    client.print("\r\n");
    free(jpg);
    if (yazilan < jpgLen) break;   // tarayici gitti: donguden cik, sunucu serbest kalsin
    if (++sayac % 20 == 0) {
      Serial.printf("Akis: %.1f kare/sn\n", 20000.0f / (millis() - t0));
      t0 = millis();
    }
  }
  Serial.println("Tarayici baglantiyi kapatti");
}

// Ag adindaki ASCII olmayan baytlari (Turkce harfler) atip buyuk harfe cevirir
String sadeceAscii(const String &a) {
  String b;
  for (unsigned i = 0; i < a.length(); i++) {
    char ch = a[i];
    if ((uint8_t)ch < 0x80) b += (char)toupper(ch);
  }
  return b;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== ESP32-CAM Wi-Fi goruntu ===");
  if (!kameraBaslat()) { Serial.println("HATA: kamera baslatilamadi"); return; }
  Serial.println("Kamera hazir");

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  // Teshis: etraftaki 2.4 GHz aglari listele (ESP32 hangi aglari goruyor?)
  Serial.println("Ag taraniyor...");
  int ag = WiFi.scanNetworks();
  for (int i = 0; i < ag; i++) {
    Serial.printf("  %d) [%s]  sinyal %d dBm  kanal %d%s\n", i + 1, WiFi.SSID(i).c_str(),
                  WiFi.RSSI(i), WiFi.channel(i), WiFi.SSID(i) == WIFI_ADI ? "  <-- BU" : "");
  }
  Serial.printf("Aranan ag adi: [%s] (%u bayt)\n", WIFI_ADI, (unsigned)strlen(WIFI_ADI));
  // Turkce harfler (Ç, Ş...) telefonda farkli baytlarla yazilmis olabilir.
  // Bu yuzden Turkce harfleri yok sayarak karsilastirip, taramadaki adi birebir kullaniyoruz.
  String hedef = WIFI_ADI;
  for (int i = 0; i < ag; i++) {
    if (WiFi.SSID(i) != WIFI_ADI && sadeceAscii(WiFi.SSID(i)) == sadeceAscii(WIFI_ADI)) {
      hedef = WiFi.SSID(i);
      Serial.printf("Benzer ad bulundu, onu kullaniyorum: [%s]\n", hedef.c_str());
    }
  }
  WiFi.begin(hedef.c_str(), WIFI_SIFRE);
  Serial.print("Wi-Fi'a baglaniyor");
  uint32_t bas = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
    if (millis() - bas > 20000) {
      Serial.printf("\nHATA: Wi-Fi'a baglanamadi (durum kodu %d). Ag adi/sifre dogru mu? Ag 2.4 GHz mi?\n", WiFi.status());
      Serial.println("Durum kodlari: 1=ag bulunamadi, 4=baglanti reddedildi (sifre?), 6=baglanti yok");
      return;
    }
  }
  Serial.println("\nBaglandi!");
  Serial.print("Tarayiciya bunu yaz:  http://");
  Serial.println(WiFi.localIP());

  server.on("/", kayitSayfasi);      // ana sayfa = kayit sayfasi (akis sunucuyu kilitlemesin)
  server.on("/eski", anaSayfa);      // eski MJPEG sayfasi (gerekirse)
  server.on("/foto", tekFoto);
  server.on("/stream", akis);
  server.on("/kayit", kayitSayfasi);
  server.begin();
}

void loop() {
  server.handleClient();
}
