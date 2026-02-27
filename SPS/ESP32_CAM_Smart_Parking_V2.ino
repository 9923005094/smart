/*
  ================================================================================
  Smart Parking System - ESP32-CAM v2.0
  ================================================================================
  
  Complete redesign with proper image upload and approval workflow:
  
  WORKFLOW:
  1. Capture JPEG image with esp_camera_fb_get()
  2. Upload image via multipart/form-data to /upload-image
  3. Receive unique image_id from Flask
  4. Wait for approval by polling /status/{image_id} endpoint
  5. When approved, open gate ONCE
  6. Wait 5 seconds, then close gate
  7. Clear state and wait before next capture
  
  KEY FEATURES:
  - Proper JPEG upload (not hex)
  - Unique image_id for each upload
  - Single-use approvals (no repeated opens)
  - Timeout after 15 seconds of waiting
  - LED status indicators
  - NO serial dependency (works with VCC+GND only)
  
  Date: 2026-02-27
  Version: 2.0
  ================================================================================
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>

// ==================== WIFI CONFIGURATION ====================
const char* ssid = "YOUR_WIFI_SSID";        // CHANGE THIS
const char* password = "YOUR_WIFI_PASSWORD"; // CHANGE THIS

// ==================== SERVER CONFIGURATION ====================
const char* serverUrl = "http://10.11.91.109:5000"; // CHANGE IF NEEDED
const char* uploadImageEndpoint = "/upload-image";
const char* statusEndpoint = "/status";

// ==================== HARDWARE PINS ====================
#define SERVO_PIN         2
#define STATUS_LED_PIN    33

// Camera pins (AI-Thinker ESP32-CAM)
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
#define VSYNC_GPIO_NUM    4
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ==================== HARDWARE OBJECTS ====================
Servo gateServo;
camera_config_t config;

// ==================== STATE VARIABLES ====================
String currentImageId = "";
bool waitingForApproval = false;
unsigned long approvalStartTime = 0;
unsigned long approvalTimeoutMs = 15000;  // 15 second timeout
bool gateOpened = false;

// ==================== DEBUG MODE ====================
#define DEBUG_MODE 0  // Set to 1 for serial output (requires USB)

void debug(const char* msg) {
  if (DEBUG_MODE) Serial.println(msg);
}

void debugf(const char* fmt, ...) {
  if (DEBUG_MODE) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Serial.println(buf);
  }
}

// ==================== LED FUNCTIONS ====================
void ledBlink(int count, int delayMs) {
  for (int i = 0; i < count; i++) {
    digitalWrite(STATUS_LED_PIN, HIGH);
    delay(delayMs);
    digitalWrite(STATUS_LED_PIN, LOW);
    delay(delayMs);
  }
}

void ledPulse() {
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(500);
  digitalWrite(STATUS_LED_PIN, LOW);
}

void ledError() {
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(100);
  digitalWrite(STATUS_LED_PIN, LOW);
  delay(100);
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(100);
  digitalWrite(STATUS_LED_PIN, LOW);
}

// ==================== CAMERA INITIALIZATION ====================
void initCamera() {
  debug("[CAM] Initializing camera...");
  
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.jpeg_quality = 10;
  config.fb_count = 1;
  config.frame_size = FRAMESIZE_SVGA;      // 800x600
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    debugf("[ERR] Camera init failed: 0x%x", err);
    ledError();
    return;
  }
  
  // Adjust camera settings
  sensor_t * s = esp_camera_sensor_get();
  s->set_brightness(s, 0);
  s->set_contrast(s, 0);
  s->set_saturation(s, 0);
  s->set_special_effect(s, 0);
  s->set_whitebal(s, 1);
  s->set_awb_gain(s, 1);
  s->set_exposure_ctrl(s, 1);
  s->set_aec_value(s, 300);
  s->set_gain_ctrl(s, 1);
  s->set_agc_gain(s, 0);
  s->set_gainceiling(s, (gainceiling_t)0);
  s->set_bpc(s, 0);
  s->set_wpc(s, 1);
  s->set_raw_gma(s, 1);
  s->set_lenc(s, 1);
  s->set_dcw(s, 1);
  s->set_colorbar(s, 0);
  
  debug("[OK] Camera initialized!");
  ledBlink(1, 200);
}

// ==================== SERVO INITIALIZATION ====================
void initServo() {
  debug("[SERVO] Initializing servo...");
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  gateServo.setPeriodHertz(50);
  gateServo.attach(SERVO_PIN, 500, 2400);
  gateServo.write(0);  // Start closed
  delay(500);
  debug("[OK] Servo initialized!");
  ledBlink(2, 150);
}

// ==================== WIFI CONNECTION ====================
bool connectToWiFi() {
  debug("[WiFi] Connecting...");
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    if (DEBUG_MODE) Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    if (DEBUG_MODE) Serial.println();
    debugf("[OK] WiFi connected! IP: %s", WiFi.localIP().toString().c_str());
    ledPulse();
    return true;
  } else {
    if (DEBUG_MODE) Serial.println();
    debug("[ERR] WiFi failed!");
    ledError();
    return false;
  }
}

// ==================== CAPTURE IMAGE ====================
// Returns true if image was captured successfully
bool captureAndUploadImage() {
  debug("[IMG] Capturing image...");
  
  camera_fb_t * fb = esp_camera_fb_get();
  if (!fb) {
    debug("[ERR] Frame buffer failed!");
    ledError();
    return false;
  }
  
  debugf("[IMG] Size: %d bytes", fb->len);
  
  // Upload image
  HTTPClient http;
  String fullUrl = String(serverUrl) + uploadImageEndpoint;
  
  debug("[HTTP] Uploading image...");
  http.begin(fullUrl);
  
  // Build multipart/form-data
  String boundary = "----WebKitFormBoundary7MA4YWxkTrZu0gW";
  String contentType = "multipart/form-data; boundary=" + boundary;
  
  // Create body
  uint8_t *postData = new uint8_t[fb->len + 512];
  int postDataLen = 0;
  
  // Add boundary and file part
  String header = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"image\"; filename=\"image.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
  memcpy(postData + postDataLen, header.c_str(), header.length());
  postDataLen += header.length();
  
  // Copy image data
  memcpy(postData + postDataLen, fb->buf, fb->len);
  postDataLen += fb->len;
  
  // Add end boundary
  String footer = "\r\n--" + boundary + "--\r\n";
  memcpy(postData + postDataLen, footer.c_str(), footer.length());
  postDataLen += footer.length();
  
  // Set header and send
  http.addHeader("Content-Type", contentType);
  int httpCode = http.POST(postData, postDataLen);
  String response = http.getString();
  
  debugf("[HTTP] Response: %d", httpCode);
  
  esp_camera_fb_return(fb);
  delete[] postData;
  http.end();
  
  if (httpCode == 200 || httpCode == 201) {
    // Parse response to get image_id
    StaticJsonDocument<256> doc;
    deserializeJson(doc, response);
    
    if (doc.containsKey("image_id")) {
      currentImageId = doc["image_id"].as<String>();
      debugf("[OK] Image uploaded! ID: %s", currentImageId.c_str());
      ledBlink(1, 300);
      return true;
    } else {
      debug("[ERR] No image_id in response!");
      ledError();
      return false;
    }
  } else {
    debugf("[ERR] HTTP error: %d", httpCode);
    ledError();
    return false;
  }
}

// ==================== CHECK APPROVAL STATUS ====================
// Returns: 0 = pending, 1 = approved, -1 = rejected/timeout
int checkApprovalStatus() {
  if (currentImageId.isEmpty()) {
    return -1;
  }
  
  HTTPClient http;
  String fullUrl = String(serverUrl) + statusEndpoint + "/" + currentImageId;
  
  debug("[CHECK] Polling approval status...");
  http.begin(fullUrl);
  int httpCode = http.GET();
  String response = http.getString();
  
  http.end();
  
  if (httpCode == 200) {
    StaticJsonDocument<256> doc;
    deserializeJson(doc, response);
    
    String status = doc["status"] | "pending";
    
    debugf("[STATUS] %s", status.c_str());
    
    if (status == "approved") {
      debug("[APPROVED] Opening gate!");
      return 1;  // APPROVED
    } else if (status == "rejected") {
      debug("[REJECTED] Gate stays closed!");
      return -1;  // REJECTED
    } else {
      return 0;  // PENDING
    }
  } else {
    debug("[ERR] Failed to check status!");
    return -1;
  }
}

// ==================== GATE CONTROL ====================
void openGate() {
  debug("[SERVO] Opening gate...");
  for (int angle = 0; angle <= 90; angle += 10) {
    gateServo.write(angle);
    delay(50);
  }
  gateOpened = true;
  ledBlink(3, 200);
  debug("[OK] Gate open!");
}

void closeGate() {
  debug("[SERVO] Closing gate...");
  for (int angle = 90; angle >= 0; angle -= 10) {
    gateServo.write(angle);
    delay(50);
  }
  gateOpened = false;
  debug("[OK] Gate closed!");
}

// ==================== SETUP ====================
void setup() {
  // Initialize LED
  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  delay(100);
  ledBlink(1, 500);  // Startup indicator
  
  // Optional: Serial for debugging
  if (DEBUG_MODE) {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n\n[STARTUP] Smart Parking ESP32-CAM v2.0");
  }
  
  debug("[INIT] Starting initialization...");
  
  // Initialize hardware
  delay(1000);
  initCamera();
  initServo();
  
  // Connect to WiFi
  debug("[INIT] Connecting to WiFi...");
  if (!connectToWiFi()) {
    debug("[WARN] WiFi connection failed - will retry...");
  }
  
  debug("[INIT] Initialization complete!");
  ledBlink(2, 300);  // Ready indicator
}

// ==================== MAIN LOOP ====================
void loop() {
  // Check WiFi connection
  if (!WiFi.isConnected()) {
    debug("[WARN] WiFi disconnected - reconnecting...");
    ledError();
    connectToWiFi();
    delay(5000);
    return;
  }
  
  // WAITING FOR APPROVAL
  if (waitingForApproval) {
    // Check timeout
    if (millis() - approvalStartTime > approvalTimeoutMs) {
      debug("[TIMEOUT] Approval timeout - gate stays closed!");
      waitingForApproval = false;
      gateOpened = false;
      currentImageId = "";
      ledError();
      delay(2000);
      return;
    }
    
    // Poll approval status
    int status = checkApprovalStatus();
    
    if (status == 1) {
      // APPROVED
      if (!gateOpened) {
        openGate();
        delay(5000);  // Keep gate open for 5 seconds
        closeGate();
      }
      // Don't wait for next status check, just move on
      waitingForApproval = false;
      gateOpened = false;
      currentImageId = "";
      debug("[CYCLE] Waiting 10 seconds before next image...");
      delay(10000);
    } else if (status == -1) {
      // REJECTED or ERROR
      debug("[REJECTED] Entry rejected - gate stays closed!");
      waitingForApproval = false;
      gateOpened = false;
      currentImageId = "";
      ledError();
      delay(2000);
    } else {
      // PENDING - wait before next check
      delay(1000);
    }
  } else {
    // NOT WAITING - Capture new image
    debug("\n[CYCLE] Starting new image capture cycle...");
    
    if (captureAndUploadImage()) {
      // Image uploaded successfully
      waitingForApproval = true;
      approvalStartTime = millis();
      gateOpened = false;
      debug("[WAIT] Waiting for admin approval (15 sec timeout)...");
    } else {
      // Upload failed
      debug("[ERROR] Upload failed - retrying in 5 seconds...");
      ledError();
      delay(5000);
    }
  }
}
