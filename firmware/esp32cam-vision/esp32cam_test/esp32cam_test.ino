// Adim 6c - ESP32-CAM ilk test
// Amac: (1) kod yuklenebiliyor mu, (2) kamera (RHYX M21-45 = GC2145) taniniyor mu,
//       (3) bir kare alinabiliyor mu. Sonuclar Serial Monitor'e (115200) yazilir.
// Kart: AI Thinker ESP32-CAM pin dizilimi.
#include "esp_camera.h"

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
#define FLASH_LED_GPIO     4

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("=== ESP32-CAM test basladi ===");
  Serial.printf("PSRAM var mi: %s (%u bayt)\n", psramFound() ? "EVET" : "HAYIR", (unsigned)ESP.getPsramSize());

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
  c.pixel_format = PIXFORMAT_RGB565;   // GC2145 donanimsal JPEG yapmaz
  c.frame_size   = FRAMESIZE_QVGA;     // 320x240
  c.fb_count     = 1;
  c.fb_location  = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("HATA: kamera baslatilamadi, kod 0x%x\n", err);
    Serial.println("Kontrol: kamera seridi tam takili ve kilitli mi? 5V gucu var mi?");
    return;
  }
  sensor_t *s = esp_camera_sensor_get();
  Serial.printf("Kamera bulundu. Sensor PID = 0x%04X %s\n", s->id.PID,
                s->id.PID == 0x2145 ? "(GC2145, beklenen)" :
                s->id.PID == 0x26   ? "(OV2640)" : "(bilinmeyen)");

  pinMode(FLASH_LED_GPIO, OUTPUT);
}

void loop() {
  static uint32_t n = 0;
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("HATA: kare alinamadi");
  } else {
    // Ortadaki pikselin degerini yaz: elinle kamerayi kapatinca degismeli
    uint16_t *px = (uint16_t *)fb->buf;
    uint16_t mid = px[(fb->height / 2) * fb->width + fb->width / 2];
    Serial.printf("Kare %lu: %ux%u, %u bayt, orta piksel=0x%04X\n",
                  (unsigned long)++n, fb->width, fb->height, (unsigned)fb->len, mid);
    esp_camera_fb_return(fb);
  }
  delay(1000);
}
