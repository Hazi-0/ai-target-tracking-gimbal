// Adim 9 - ESP32-CAM uzerinde FOMO modeli (yesil top tespiti)
// Kamera kare alir -> 96x96'ya sikistirilir (egitimdeki "squash" gibi) -> model calisir
// -> topun merkezi, guven skoru ve sure Serial Monitor'e (115200) yazilir.
// Kart: AI Thinker ESP32-CAM, kamera GC2145 (RGB565, donanimsal JPEG yok).
// Gerekli kutuphane: gimbal_top_ye_il_inferencing (Edge Impulse'tan indirilen .zip)
#include <gimbal_top_ye_il_inferencing.h>
#include "esp_camera.h"
#include "img_converters.h"

// AI Thinker pinleri (esp32cam_test ile ayni)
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

static uint8_t *rgb_buf = nullptr;   // 320x240x3 tam kare (PSRAM)
static uint8_t *small_buf = nullptr; // 96x96x3 modele giren kare

// Model ozellikleri buradan okur: her piksel tek sayi = 0xRRGGBB
static int get_data(size_t offset, size_t length, float *out) {
  size_t ix = offset * 3;
  for (size_t i = 0; i < length; i++, ix += 3) {
    // fmt2rgb888 ciktisi B,G,R sirasinda
    out[i] = (float)((small_buf[ix + 2] << 16) | (small_buf[ix + 1] << 8) | small_buf[ix]);
  }
  return 0;
}

// 320x240 -> 96x96 "squash" (oran korunmaz, kare kesilmez), cift dogrusal (bilinear)
static void squash_resize() {
  const int W = EI_CLASSIFIER_INPUT_WIDTH, H = EI_CLASSIFIER_INPUT_HEIGHT;
  for (int y = 0; y < H; y++) {
    float sy = (y + 0.5f) * CAM_H / H - 0.5f; if (sy < 0) sy = 0;
    int y0 = (int)sy; int y1 = y0 + 1 < CAM_H ? y0 + 1 : y0; float fy = sy - y0;
    for (int x = 0; x < W; x++) {
      float sx = (x + 0.5f) * CAM_W / W - 0.5f; if (sx < 0) sx = 0;
      int x0 = (int)sx; int x1 = x0 + 1 < CAM_W ? x0 + 1 : x0; float fx = sx - x0;
      for (int c = 0; c < 3; c++) {
        float a = rgb_buf[(y0 * CAM_W + x0) * 3 + c], b = rgb_buf[(y0 * CAM_W + x1) * 3 + c];
        float d = rgb_buf[(y1 * CAM_W + x0) * 3 + c], e = rgb_buf[(y1 * CAM_W + x1) * 3 + c];
        float v = (a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy;
        small_buf[(y * W + x) * 3 + c] = (uint8_t)(v + 0.5f);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== ESP32-CAM FOMO testi ===");
  Serial.printf("PSRAM: %s (%u bayt)\n", psramFound() ? "VAR" : "YOK", (unsigned)ESP.getPsramSize());

  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0; c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM; c.pin_d1 = Y3_GPIO_NUM; c.pin_d2 = Y4_GPIO_NUM; c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM; c.pin_d5 = Y7_GPIO_NUM; c.pin_d6 = Y8_GPIO_NUM; c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM; c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM; c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_RGB565;   // veri toplarken kullanilan ayarin aynisi
  c.frame_size   = FRAMESIZE_QVGA;     // 320x240
  c.fb_count     = 1;
  c.fb_location  = CAMERA_FB_IN_PSRAM;
  c.grab_mode    = CAMERA_GRAB_LATEST;  // her seferinde en yeni kare

  if (esp_camera_init(&c) != ESP_OK) { Serial.println("HATA: kamera baslatilamadi"); while (1) delay(1000); }

  rgb_buf = (uint8_t *)ps_malloc(CAM_W * CAM_H * 3);
  small_buf = (uint8_t *)malloc(EI_CLASSIFIER_INPUT_WIDTH * EI_CLASSIFIER_INPUT_HEIGHT * 3);
  if (!rgb_buf || !small_buf) { Serial.println("HATA: bellek ayrilamadi (PSRAM acik mi?)"); while (1) delay(1000); }

  Serial.printf("Model girisi: %dx%d, esik: %.2f\n", EI_CLASSIFIER_INPUT_WIDTH, EI_CLASSIFIER_INPUT_HEIGHT,
                (float)EI_CLASSIFIER_OBJECT_DETECTION_THRESHOLD);
  Serial.println("Hazir. Topu kameranin onunde gezdir.");
}

void loop() {
  uint32_t t0 = millis();
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { Serial.println("HATA: kare alinamadi"); delay(200); return; }
  bool ok = fmt2rgb888(fb->buf, fb->len, PIXFORMAT_RGB565, rgb_buf);
  esp_camera_fb_return(fb);
  if (!ok) { Serial.println("HATA: renk donusumu"); return; }
  squash_resize();
  uint32_t t1 = millis();

  signal_t signal;
  signal.total_length = EI_CLASSIFIER_INPUT_WIDTH * EI_CLASSIFIER_INPUT_HEIGHT;
  signal.get_data = &get_data;
  ei_impulse_result_t result = {0};
  EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
  uint32_t t2 = millis();
  if (err != EI_IMPULSE_OK) { Serial.printf("HATA: run_classifier %d\n", err); return; }

  // En guvenli tespiti sec. FOMO kutu degil merkez verir: merkez = x + w/2, y + h/2 (96x96 pikselde)
  int best = -1; float best_v = 0;
  for (uint32_t i = 0; i < result.bounding_boxes_count; i++) {
    if (result.bounding_boxes[i].value > best_v) { best_v = result.bounding_boxes[i].value; best = i; }
  }
  if (best >= 0) {
    auto &bb = result.bounding_boxes[best];
    int cx = bb.x + bb.width / 2, cy = bb.y + bb.height / 2;
    Serial.printf("TOP  merkez=(%2d,%2d)/96  guven=%.2f  tespit=%u  | kamera+kucultme %lu ms, model %lu ms (dsp %d, nn %d)\n",
                  cx, cy, bb.value, (unsigned)result.bounding_boxes_count,
                  (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), result.timing.dsp, result.timing.classification);
  } else {
    Serial.printf("YOK  | kamera+kucultme %lu ms, model %lu ms (dsp %d, nn %d)\n",
                  (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), result.timing.dsp, result.timing.classification);
  }
}
