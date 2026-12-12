// Adim 9c - FOMO sonucunu tarayicida canli gormek
// ESP32-CAM Wi-Fi'a baglanir. Tarayicida Serial Monitor'deki adres acilinca:
//  - solda kameranin gordugu kare (320x240) + modelin buldugu top merkezi (kirmizi daire, guven skoru)
//  - sagda modele giren 96x96 kucultulmus goruntu (model tam olarak bunu goruyor)
// Kart: AI Thinker ESP32-CAM, kamera GC2145 (RGB565).
#include <gimbal_top_ye_il_inferencing.h>
#include "esp_camera.h"
#include "img_converters.h"
#include <WiFi.h>
#include <WebServer.h>

const char *WIFI_ADI   = "WIFI_ADI_BURAYA";
const char *WIFI_SIFRE = "WIFI_SIFRE_BURAYA";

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

#define CAM_W 320
#define CAM_H 240
#define IN_W EI_CLASSIFIER_INPUT_WIDTH
#define IN_H EI_CLASSIFIER_INPUT_HEIGHT

WebServer server(80);
static uint8_t *rgb_buf = nullptr;    // 320x240x3 (B,G,R sirasinda)
static uint8_t *small_buf = nullptr;  // 96x96x3 modele giren kare
static uint8_t *kare_jpg = nullptr;  static size_t kare_len = 0;   // son kare (JPEG)
static uint8_t *girdi_jpg = nullptr; static size_t girdi_len = 0;  // son model girdisi (JPEG)

static int get_data(size_t offset, size_t length, float *out) {
  size_t ix = offset * 3;
  for (size_t i = 0; i < length; i++, ix += 3)
    out[i] = (float)((small_buf[ix + 2] << 16) | (small_buf[ix + 1] << 8) | small_buf[ix]);
  return 0;
}

// 320x240 -> 96x96 "squash" (egitimdeki gibi, kirpma yok), bilinear
static void squash_resize() {
  for (int y = 0; y < IN_H; y++) {
    float sy = (y + 0.5f) * CAM_H / IN_H - 0.5f; if (sy < 0) sy = 0;
    int y0 = (int)sy; int y1 = y0 + 1 < CAM_H ? y0 + 1 : y0; float fy = sy - y0;
    for (int x = 0; x < IN_W; x++) {
      float sx = (x + 0.5f) * CAM_W / IN_W - 0.5f; if (sx < 0) sx = 0;
      int x0 = (int)sx; int x1 = x0 + 1 < CAM_W ? x0 + 1 : x0; float fx = sx - x0;
      for (int c = 0; c < 3; c++) {
        float a = rgb_buf[(y0 * CAM_W + x0) * 3 + c], b = rgb_buf[(y0 * CAM_W + x1) * 3 + c];
        float d = rgb_buf[(y1 * CAM_W + x0) * 3 + c], e = rgb_buf[(y1 * CAM_W + x1) * 3 + c];
        float v = (a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy;
        small_buf[(y * IN_W + x) * 3 + c] = (uint8_t)(v + 0.5f);
      }
    }
  }
}

bool kameraBaslat() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0; c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM; c.pin_d1 = Y3_GPIO_NUM; c.pin_d2 = Y4_GPIO_NUM; c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM; c.pin_d5 = Y7_GPIO_NUM; c.pin_d6 = Y8_GPIO_NUM; c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM; c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM; c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_RGB565;   // veri toplamadaki ayarin aynisi
  c.frame_size   = FRAMESIZE_QVGA;
  c.fb_count     = 1;
  c.fb_location  = CAMERA_FB_IN_PSRAM;
  c.grab_mode    = CAMERA_GRAB_LATEST;
  return esp_camera_init(&c) == ESP_OK;
}

// Bir kare al, modeli calistir, sonucu JSON olarak dondur. Kare ve girdi JPEG'leri saklanir.
void tahmin() {
  uint32_t t0 = millis();
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { server.send(500, "text/plain", "kare alinamadi"); return; }
  if (kare_jpg) { free(kare_jpg); kare_jpg = nullptr; }
  frame2jpg(fb, 80, &kare_jpg, &kare_len);                        // tarayici icin
  bool ok = fmt2rgb888(fb->buf, fb->len, PIXFORMAT_RGB565, rgb_buf); // model icin
  esp_camera_fb_return(fb);
  if (!ok) { server.send(500, "text/plain", "renk donusumu"); return; }
  squash_resize();
  if (girdi_jpg) { free(girdi_jpg); girdi_jpg = nullptr; }
  fmt2jpg(small_buf, IN_W * IN_H * 3, IN_W, IN_H, PIXFORMAT_RGB888, 90, &girdi_jpg, &girdi_len);
  uint32_t t1 = millis();

  signal_t signal;
  signal.total_length = IN_W * IN_H;
  signal.get_data = &get_data;
  ei_impulse_result_t r = {0};
  EI_IMPULSE_ERROR err = run_classifier(&signal, &r, false);
  uint32_t t2 = millis();
  if (err != EI_IMPULSE_OK) { server.send(500, "text/plain", "run_classifier hatasi"); return; }

  String j = "{\"kamera_ms\":" + String(t1 - t0) + ",\"model_ms\":" + String(t2 - t1) + ",\"tespitler\":[";
  for (uint32_t i = 0; i < r.bounding_boxes_count; i++) {
    auto &bb = r.bounding_boxes[i];
    if (bb.value <= 0) continue;
    if (j.endsWith("}")) j += ",";
    j += "{\"cx\":" + String(bb.x + bb.width / 2.0f) + ",\"cy\":" + String(bb.y + bb.height / 2.0f) +
         ",\"guven\":" + String(bb.value, 2) + "}";
    Serial.printf("TOP merkez=(%d,%d)/96 guven=%.2f\n", bb.x + bb.width / 2, bb.y + bb.height / 2, bb.value);
  }
  j += "]}";
  if (r.bounding_boxes_count == 0) Serial.printf("YOK (model %lu ms)\n", (unsigned long)(t2 - t1));
  server.send(200, "application/json", j);
}

void jpgGonder(uint8_t *buf, size_t len) {
  if (!buf) { server.send(404, "text/plain", "henuz kare yok"); return; }
  server.setContentLength(len);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char *)buf, len);
}

void anaSayfa() {
  server.send(200, "text/html", R"rawliteral(
<html><head><meta name=viewport content='width=device-width'><title>FOMO canli</title></head>
<body style='background:#222;color:#eee;font-family:sans-serif;text-align:center'>
<h3>FOMO canli tespit (yesil top)</h3>
<div style='display:flex;gap:16px;justify-content:center;flex-wrap:wrap'>
 <div><canvas id=k width=320 height=240 style='width:480px;background:#000'></canvas><br>Kamera + tahmin</div>
 <div><canvas id=g width=96 height=96 style='width:240px;image-rendering:pixelated;background:#000'></canvas><br>Modelin gordugu (96x96)</div>
</div>
<h2 id=s>...</h2><p id=h style='color:#aaa'></p>
<button id=b style='font-size:20px;padding:8px 30px'>Kaydet (bosluk tusu)</button> <span id=n>Kaydedilen: 0</span>
<p style='color:#aaa'>Kaydet: soldaki 320x240 kareyi bilgisayara yeni_001.jpg, yeni_002.jpg... diye indirir (yeni veri toplamak icin).</p>
<script>
const k=document.getElementById('k').getContext('2d'), g=document.getElementById('g').getContext('2d');
let son=null, n=0;
function resim(u){return new Promise(r=>{const i=new Image();i.onload=()=>r(i);i.onerror=()=>r(null);i.src=u;});}
async function kareAl(){const bl=await (await fetch('/kare.jpg?t='+Date.now())).blob(); if(son) URL.revokeObjectURL(son.url); son={blob:bl,url:URL.createObjectURL(bl)}; return resim(son.url);}
function kaydet(){ if(!son) return; n++; const a=document.createElement('a'); a.href=URL.createObjectURL(son.blob);
  a.download='yeni_'+String(n).padStart(3,'0')+'.jpg'; a.click(); document.getElementById('n').textContent='Kaydedilen: '+n; }
document.getElementById('b').onclick=kaydet;
document.addEventListener('keydown',e=>{if(e.code==='Space'){e.preventDefault();kaydet();}});
async function dongu(){
  try{
    const j=await (await fetch('/tahmin?t='+Date.now())).json();
    const [a,b]=await Promise.all([kareAl(),resim('/girdi.jpg?t='+Date.now())]);
    if(a) k.drawImage(a,0,0,320,240);
    if(b) g.drawImage(b,0,0,96,96);
    let en=null;
    for(const t of j.tespitler){
      const x=t.cx*320/96, y=t.cy*240/96;
      k.lineWidth=3; k.strokeStyle='red'; k.beginPath(); k.arc(x,y,14,0,7); k.stroke();
      k.fillStyle='red'; k.font='bold 16px sans-serif'; k.fillText('top '+t.guven.toFixed(2),x+16,y-8);
      g.fillStyle='red'; g.fillRect(t.cx-2,t.cy-2,4,4);
      if(!en||t.guven>en.guven) en=t;
    }
    document.getElementById('s').textContent = en ? 'TOP  guven '+en.guven.toFixed(2)+'  merkez ('+en.cx.toFixed(0)+', '+en.cy.toFixed(0)+')/96' : 'YOK';
    document.getElementById('s').style.color = en ? '#f66' : '#aaa';
    document.getElementById('h').textContent='kamera+kucultme '+j.kamera_ms+' ms, model '+j.model_ms+' ms';
  }catch(e){}
  setTimeout(dongu,20);
}
dongu();
</script></body></html>
)rawliteral");
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== ESP32-CAM FOMO + Wi-Fi ===");
  if (!kameraBaslat()) { Serial.println("HATA: kamera baslatilamadi"); while (1) delay(1000); }
  rgb_buf = (uint8_t *)ps_malloc(CAM_W * CAM_H * 3);
  small_buf = (uint8_t *)malloc(IN_W * IN_H * 3);
  if (!rgb_buf || !small_buf) { Serial.println("HATA: bellek"); while (1) delay(1000); }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  // Ag adindaki Turkce harfler farkli baytlarla gelebilir: taramada ASCII kismi ayni olan agi bul
  String hedef = WIFI_ADI;
  int ag = WiFi.scanNetworks();
  auto ascii = [](const String &a) { String b; for (unsigned i = 0; i < a.length(); i++) if ((uint8_t)a[i] < 0x80) b += (char)toupper(a[i]); return b; };
  for (int i = 0; i < ag; i++) if (ascii(WiFi.SSID(i)) == ascii(WIFI_ADI)) hedef = WiFi.SSID(i);
  WiFi.begin(hedef.c_str(), WIFI_SIFRE);
  Serial.print("Wi-Fi'a baglaniyor");
  uint32_t bas = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
    if (millis() - bas > 20000) { Serial.printf("\nHATA: Wi-Fi (durum %d). Telefonda hotspot acik mi?\n", WiFi.status()); break; }
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nBaglandi! Tarayiciya bunu yaz:  http://");
    Serial.println(WiFi.localIP());
  }
  server.on("/", anaSayfa);
  server.on("/tahmin", tahmin);
  server.on("/kare.jpg", []() { jpgGonder(kare_jpg, kare_len); });
  server.on("/girdi.jpg", []() { jpgGonder(girdi_jpg, girdi_len); });
  server.begin();
}

void loop() {
  server.handleClient();
}
