/*
  Smart Parking System - ESP32-CAM Image Capture & Entry Gate Control
  
  Features:
  - Captures images from OV2640 camera
  - Sends images to Flask backend for admin verification
  - Receives approval/rejection responses
  - Controls servo motor for gate entry/exit
  - Works with ONLY VCC and GND connections (after USB upload)
  
  Hardware Setup (MINIMAL):
  - ESP32-CAM (AI-Thinker with PSRAM)
  - Servo motor on GPIO 2 (needs 5V power supply)
  - VCC connected to power supply positive
  - GND connected to power supply negative
  - GND also connected to servo GND
  
  Connections:
  - Power: VCC + GND only
  - Servo Signal: GPIO 2
  - Servo Power: 5V (external power supply - NOT from ESP32!)
  - Servo GND: Connected to ESP32 GND
  
  Note: Serial output disabled for standalone operation
  Use LED (GPIO 33) blink patterns for status indication
  
  Date: 2026-02-26
  Board: AI-Thinker ESP32-CAM
  Mode: VCC+GND Only (Standalone)
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>
#include <esp_timer.h>

// ==================== WIFI CONFIGURATION ====================
const char* ssid = "YourSSID";              // Change to your WiFi SSID
const char* password = "YourPassword";      // Change to your WiFi password

// ==================== FLASK SERVER CONFIGURATION ====================
const char* serverUrl = "http://10.11.91.109:5000";
const char* imageEndpoint = "/api/esp32/face-detection";
const char* approvalEndpoint = "/api/esp32/approval";

// ==================== HARDWARE PIN CONFIGURATION ====================
// Camera pins (AI-Thinker ESP32-CAM defaults)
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
#define VSYNC_GPIO_NUM    25  // Note: This overlaps with IR1 - will use GPIO 4 for VS
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ==================== HARDWARE PIN CONFIGURATION ====================
// Camera pins (AI-Thinker ESP32-CAM defaults)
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
#define VSYNC_GPIO_NUM    4   // GPIO 4 for VSYNC
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// Servo motor control
#define SERVO_PIN         2
Servo gateServo;
int servoAngleOpen = 90;    // Servo angle for open gate
int servoAngleClosed = 0;   // Servo angle for closed gate

// Status LED (built-in flash LED on GPIO 33)
#define STATUS_LED_PIN    33

// ==================== DEBUG MODE (Set to 0 for standalone operation, 1 for serial debugging) ====================
#define DEBUG_MODE 0  // Change to 1 if you want serial output for debugging

// ==================== STATUS VARIABLES ====================
String deviceId = "ESP32CAM_001";
String lastImageBase64 = "";
bool waitingForApproval = false;
unsigned long lastImageTime = 0;
unsigned long approvalTimeout = 15000;  // 15 second timeout for approval
int failureCount = 0;
int successCount = 0;

// ==================== DEBUG HELPER FUNCTION ====================
void debug(const char* message) {
  if (DEBUG_MODE) {
    Serial.println(message);
  }
}

void debugf(const char* format, ...) {
  if (DEBUG_MODE) {
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    Serial.println(buffer);
  }
}

// ==================== LED STATUS FUNCTIONS ====================
void ledBlink(int count, int delayMs) {
  for (int i = 0; i < count; i++) {
    digitalWrite(STATUS_LED_PIN, HIGH);
    delay(delayMs);
    digitalWrite(STATUS_LED_PIN, LOW);
    delay(delayMs);
  }
}

void ledPulse() {  // Long blink = okay
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(500);
  digitalWrite(STATUS_LED_PIN, LOW);
}

void ledError() {  // Quick double blink = error
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(100);
  digitalWrite(STATUS_LED_PIN, LOW);
  delay(100);
  digitalWrite(STATUS_LED_PIN, HIGH);
  delay(100);
  digitalWrite(STATUS_LED_PIN, LOW);
}

// ==================== CAMERA CONFIGURATION ====================
camera_config_t config;

void initCamera() {
  debug("[CAMERA] Initializing OV2640 camera...");
  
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
  config.pin_vsync = 4;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.jpeg_quality = 10;
  config.fb_count = 1;
  config.frame_size = FRAMESIZE_XGA;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    debugf("[ERROR] Camera init failed with error 0x%x\n", err);
    ledError();
    return;
  }
  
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
  
  debug("[✓] Camera initialized successfully!");
  ledBlink(1, 200);
}

void initServo() {
  debug("[SERVO] Initializing servo motor on GPIO 2...");
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  gateServo.setPeriodHertz(50);
  gateServo.attach(SERVO_PIN, 500, 2400);
  gateServo.write(servoAngleClosed);
  delay(500);
  debug("[✓] Servo motor initialized!");
  ledBlink(2, 150);
}

bool connectToWiFi() {
  debug("[WiFi] Connecting to WiFi network...");
  debugf("[WiFi] SSID: %s\n", ssid);
  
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
    debug("[✓] WiFi connected!");
    debugf("[WiFi] IP Address: %s\n", WiFi.localIP().toString().c_str());
    debugf("[WiFi] RSSI: %d dBm\n", WiFi.RSSI());
    ledPulse();
    return true;
  } else {
    if (DEBUG_MODE) Serial.println();
    debug("[✗] WiFi connection failed!");
    ledError();
    return false;
  }
}

String captureImage() {
  debug("[CAMERA] Capturing image...");
  
  camera_fb_t * fb = esp_camera_fb_get();
  if (!fb) {
    debug("[✗] Camera frame buffer failed!");
    ledError();
    return "";
  }
  
  debugf("[CAMERA] Image size: %d bytes\n", fb->len);
  
  // Convert to hex string
  String imageHex = "";
  char buffer[3];
  for (size_t i = 0; i < fb->len; i++) {
    byte nib1 = (fb->buf[i] >> 4) & 0x0F;
    byte nib2 = (fb->buf[i]) & 0x0F;
    buffer[0] = nib1 < 10 ? char(48 + nib1) : char(65 + nib1 - 10);
    buffer[1] = nib2 < 10 ? char(48 + nib2) : char(65 + nib2 - 10);
    imageHex += buffer[0];
    imageHex += buffer[1];
  }
  
  esp_camera_fb_return(fb);
  debug("[✓] Image captured and encoded!");
  return imageHex.substring(0, 8000);  // Limit size for transmission
}

bool sendImageToServer(String imageData) {
  if (!WiFi.isConnected()) {
    debug("[✗] WiFi not connected!");
    ledError();
    return false;
  }
  
  HTTPClient http;
  String fullUrl = String(serverUrl) + imageEndpoint;
  
  debugf("[HTTP] POST to: %s\n", fullUrl.c_str());
  
  http.begin(fullUrl);
  http.addHeader("Content-Type", "application/json");
  
  // Create JSON payload
  StaticJsonDocument<512> doc;
  doc["device_id"] = deviceId;
  doc["timestamp"] = millis();
  doc["image_data"] = imageData.substring(0, 5000);
  doc["image_size"] = imageData.length();
  doc["rssi"] = WiFi.RSSI();
  
  String jsonString;
  serializeJson(doc, jsonString);
  
  debugf("[JSON] Payload size: %d bytes\n", jsonString.length());
  
  int httpResponseCode = http.POST(jsonString);
  String response = http.getString();
  
  debugf("[HTTP] Response code: %d\n", httpResponseCode);
  
  http.end();
  
  if (httpResponseCode == 200 || httpResponseCode == 201) {
    debug("[✓] Image sent successfully!");
    ledBlink(1, 300);
    successCount++;
    lastImageTime = millis();
    return true;
  } else {
    debugf("[✗] HTTP error: %d\n", httpResponseCode);
    ledError();
    failureCount++;
    return false;
  }
}

bool checkApprovalStatus() {
  if (!WiFi.isConnected()) {
    return false;
  }
  
  HTTPClient http;
  String fullUrl = String(serverUrl) + approvalEndpoint + "?device_id=" + deviceId;
  
  debugf("[HTTP] GET from: %s\n", fullUrl.c_str());
  
  http.begin(fullUrl);
  int httpResponseCode = http.GET();
  String response = http.getString();
  
  debugf("[HTTP] Approval response: %d\n", httpResponseCode);
  
  if (httpResponseCode == 200) {
    // Parse JSON response
    StaticJsonDocument<256> doc;
    deserializeJson(doc, response);
    
    String status = doc["status"] | "pending";
    bool approved = doc["approved"] | false;
    
    debugf("[APPROVAL] Status: %s, Approved: %s\n", 
           status.c_str(), approved ? "YES" : "NO");
    
    http.end();
    
    if (approved) {
      debug("[✓] Entry approved! Opening gate...");
      openGate();
      delay(5000);  // Keep gate open for 5 seconds
      closeGate();
      ledBlink(3, 200);
      return true;
    }
  }
  
  http.end();
  return false;
}

void openGate() {
  debug("[SERVO] Opening gate...");
  for (int angle = servoAngleClosed; angle <= servoAngleOpen; angle += 10) {
    gateServo.write(angle);
    delay(50);
  }
  debug("[✓] Gate open!");
}

void closeGate() {
  debug("[SERVO] Closing gate...");
  for (int angle = servoAngleOpen; angle >= servoAngleClosed; angle -= 10) {
    gateServo.write(angle);
    delay(50);
  }
  debug("[✓] Gate closed!");
}

void setup() {
  // Initialize LED
  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  delay(100);
  ledBlink(1, 500);  // Startup signal
  
  // Initialize serial (optional for debugging)
  if (DEBUG_MODE) {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n\n========================================");
    Serial.println("  SMART PARKING - ESP32-CAM STARTUP");
    Serial.println("========================================");
  }
  
  debug("[STARTUP] Initializing hardware...");
  
  // Initialize hardware
  delay(1000);
  initCamera();
  initServo();
  
  // Connect to WiFi
  debug("[STARTUP] Connecting to WiFi...");
  if (!connectToWiFi()) {
    debug("[!] WiFi connection failed. System will retry...");
  }
  
  debug("[✓] System initialization complete!");
  debug("System ready for operation...");
  ledBlink(2, 300);  // Ready signal
}

void loop() {
  // Check WiFi connection
  if (!WiFi.isConnected()) {
    debug("[!] WiFi disconnected, attempting reconnect...");
    ledError();
    connectToWiFi();
    delay(5000);
    return;
  }
  
  // If waiting for approval, check status every second
  if (waitingForApproval) {
    if (millis() - lastImageTime > approvalTimeout) {
      debug("[✗] Approval timeout - gate remains closed");
      waitingForApproval = false;
      ledError();
    } else {
      if (checkApprovalStatus()) {
        waitingForApproval = false;
      }
    }
    delay(1000);
  } else {
    // Capture and send image every 10 seconds
    debug("\n[CAPTURE] Taking new image...");
    String imageData = captureImage();
    
    if (imageData != "") {
      if (sendImageToServer(imageData)) {
        waitingForApproval = true;
        debug("[WAIT] Waiting for admin approval...");
      } else {
        debug("[ERROR] Failed to send image");
      }
    } else {
      debug("[ERROR] Image capture failed");
      ledError();
    }
    
    delay(8000);  // Wait before next image
  }
}
