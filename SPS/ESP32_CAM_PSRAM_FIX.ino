/*
================================================================================
SMART PARKING - ESP32-CAM FIXED (CAMERA MEMORY ISSUE)
AI THINKER ESP32-CAM BOARD
Fix: Simplified camera capture with PSRAM awareness
================================================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "esp_camera.h"
#include <base64.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// ================= WIFI =================
const char* ssid = "test";
const char* password = "12345678";
const char* server = "http://10.11.91.109:5000";  // Updated: Correct laptop IP

// ================= CAMERA PINS (AI THINKER) =================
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

// ================= USER PINS =================
// None needed - camera only

unsigned long lastSend = 0;

// ================= CAMERA SETUP (OPTIMIZED) =================
void setupCamera() {
  Serial.println("[INFO] Configuring camera sensor...");
  
  // Disable brownout detector
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  
  // CRITICAL: Use smaller frame size first
  config.frame_size = FRAMESIZE_QVGA;   // 320x240
  config.jpeg_quality = 30;              // Much lower quality (higher number = lower quality in newer ESP32 cores)
  config.fb_count = 2;                   // Use 2 buffers for stability
  config.fb_location = CAMERA_FB_IN_PSRAM;  // Use PSRAM if available

  Serial.printf("[INFO] Attempting camera initialization...\n");
  Serial.printf("[INFO] Free heap before init: %d bytes\n", ESP.getFreeHeap());
  
  esp_err_t err = esp_camera_init(&config);
  
  if (err != ESP_OK) {
    Serial.printf("[ERROR] Camera init failed with error 0x%x\n", err);
    
    // Try with even smaller settings
    Serial.println("[WARNING] Retrying with minimal settings...");
    config.frame_size = FRAMESIZE_CIF;   // 176x144 - much smaller
    config.jpeg_quality = 40;            // Even lower quality
    config.fb_count = 1;                 // Only 1 buffer
    
    err = esp_camera_init(&config);
    if (err != ESP_OK) {
      Serial.printf("[CRITICAL] Camera init failed again: 0x%x\n", err);
      return;
    }
  }

  Serial.println("[SUCCESS] Camera initialized!");
  
  // Adjust camera settings
  sensor_t * s = esp_camera_sensor_get();
  if (s != NULL) {
    s->set_brightness(s, 0);
    s->set_contrast(s, 0);
    s->set_saturation(s, 0);
    s->set_special_effect(s, 0);
    s->set_whitebal(s, 1);
    s->set_ae_level(s, 0);
    s->set_aec_value(s, 600);
    Serial.println("[INFO] Camera parameters adjusted");
  }
  
  Serial.println("[SUCCESS] Camera Ready!");
  Serial.printf("[INFO] Free heap after init: %d bytes\n", ESP.getFreeHeap());
}

// ================= SIMPLIFIED CAMERA CAPTURE =================
String captureImage() {
  camera_fb_t * fb = esp_camera_fb_get();
  
  if (!fb || fb->len == 0) {
    Serial.println("[ERROR] Failed to capture image");
    if (fb) esp_camera_fb_return(fb);
    return "";
  }

  // Encode to base64
  String base64Image = base64::encode(fb->buf, fb->len);
  esp_camera_fb_return(fb);
  
  Serial.printf("[SUCCESS] Image captured and encoded: %d bytes → %d chars\n", fb->len, base64Image.length());
  return base64Image;
}

// ================= MAIN DATA SEND =================
void sendDataToBackend() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ERROR] WiFi not connected");
    return;
  }

  // Capture image
  String imageData = captureImage();
  
  if (imageData.length() == 0) {
    Serial.println("[ERROR] Image capture failed");
    return;
  }

  // Send to backend
  HTTPClient http;
  String url = String(server) + "/api/esp32/face-detection";
  
  Serial.printf("[DEBUG] Connecting to: %s\n", url.c_str());
  
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(15000);

  StaticJsonDocument<4096> doc;
  doc["image"] = imageData;
  doc["timestamp"] = (long)time(nullptr);

  String payload;
  serializeJson(doc, payload);

  Serial.printf("[DEBUG] Payload size: %d bytes\n", payload.length());
  
  int httpCode = http.POST(payload);
  
  if (httpCode > 0) {
    Serial.printf("[SUCCESS] HTTP %d - Image sent!\n", httpCode);
  } else {
    Serial.printf("[ERROR] HTTP failed: %d\n", httpCode);
    Serial.printf("[ERROR] Error string: %s\n", http.errorToString(httpCode).c_str());
  }
  
  http.end();
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println("\n================================================================================");
  Serial.println("         SMART PARKING - ESP32-CAM ONLY");
  Serial.println("================================================================================\n");

  Serial.println("[STEP 1/3] Connecting to WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("[SUCCESS] WiFi Connected!");
    Serial.printf("ESP32 IP: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("DNS: %s\n", WiFi.dnsIP().toString().c_str());
    
    // Test connection to backend IP
    WiFiClient client;
    Serial.printf("[DEBUG] Testing connection to 10.11.91.109:5000...\n");
    if (client.connect("10.11.91.109", 5000)) {
      Serial.println("[SUCCESS] Can reach backend IP!");
      client.stop();
    } else {
      Serial.println("[WARNING] Cannot reach backend IP - network issue?");
    }
  } else {
    Serial.println();
    Serial.println("[ERROR] WiFi Failed!");
  }

  Serial.println("\n[STEP 2/3] Initializing camera...");
  setupCamera();
  delay(1000);

  Serial.println("[STEP 3/3] System ready!");
  Serial.printf("Heap: %d bytes | PSRAM: %d bytes\n\n", ESP.getFreeHeap(), ESP.getFreePsram());
}

// ================= LOOP =================
void loop() {
  if (millis() - lastSend > 5000) {
    lastSend = millis();
    sendDataToBackend();
  }
  delay(100);
}

/*
================================================================================
SMART PARKING - ESP32-CAM IMAGE ONLY
================================================================================

WHAT IT DOES:
- Connects to WiFi
- Captures images from camera every 5 seconds
- Sends base64 encoded images to backend
- Backend displays on admin dashboard

FLOW:
WiFi → Camera Init → Loop every 5s → Capture Image → Send to Backend → Done

================================================================================
EXPECTED SERIAL OUTPUT:
================================================================================

[STEP 1/3] Connecting to WiFi...
[SUCCESS] WiFi Connected!
ESP32 IP: 192.168.x.x

[STEP 2/3] Initializing camera...
[INFO] Configuring camera sensor...
[SUCCESS] Camera initialized!
[INFO] Camera parameters adjusted
[SUCCESS] Camera Ready!
[INFO] Free heap after init: 189440 bytes
[STEP 3/3] System ready!

[SUCCESS] Image captured and encoded: 8234 bytes → 10972 chars
[INFO] Sent to backend - HTTP 200 (11000 bytes)

[SUCCESS] Image captured and encoded: ...
[INFO] Sent to backend - HTTP 200 ...
(Repeats every 5 seconds)

================================================================================
BACKEND RECEIVES:
================================================================================

POST /api/esp32/face-detection

{
  "image": "base64_encoded_image_data",
  "timestamp": 1740479320
}

Admin dashboard displays the image received from ESP32!

================================================================================
ARDUINO IDE SETTINGS REQUIRED:
================================================================================

Tools → Board: AI Thinker ESP32-CAM
Tools → Flash Size: 4MB
Tools → Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)  ← CRITICAL!
Tools → PSRAM: Enabled                                       ← CRITICAL!
Tools → Core Debug Level: None
Tools → Upload Speed: 115200

================================================================================
*/
