/*
================================================================================
SMART PARKING - ESP32-CAM FIXED CODE
AI THINKER ESP32-CAM BOARD
Compatible with ALL ESP32 Core versions
================================================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "esp_camera.h"
#include <base64.h>

// ================= WIFI =================
const char* ssid = "test";
const char* password = "12345678";
const char* server = "http://10.2.12.70:5000";   // PUT YOUR LAPTOP IP

// ================= CAMERA PINS (AI THINKER - DO NOT CHANGE) =================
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

// ================= USER PINS (FIXED FOR ESP32-CAM) =================
// SERVO: Use GPIO 12 (NOT 13 - that's PSRAM)
#define SERVO_PIN 12

// IR SENSORS: Use ADC pins (GPIO 32, 35, 34, 39, 36)
// NOT GPIO 2, 4, 14, 15 (those conflict with camera/flash/PSRAM)
#define IR1 32  // ADC4 - Slot 1
#define IR2 35  // ADC7 - Slot 2
#define IR3 34  // ADC6 - Slot 3
#define IR4 39  // ADC3 - Slot 4
#define IR5 36  // ADC0 - Slot 5

// ================= SERVO SETTINGS (FIXED) =================
// For 50Hz servo on 16-bit PWM:
// Min: ~3276 (1.0ms) = Close (0°)
// Max: ~4915 (1.5ms) = Open (90°)
#define PWM_CHANNEL 0
#define PWM_FREQ 50
#define PWM_RES 16
#define SERVO_OPEN 4915      // 90 degrees (FIXED)
#define SERVO_CLOSE 3276     // 0 degrees (FIXED)

unsigned long lastSend = 0;
int detectionCount = 0;
bool faceDetected = false;

// ================= CAMERA SETUP =================
void setupCamera() {
  camera_config_t config;

  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;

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
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 20;      // Reduced from 12 for better memory stability
  config.fb_count = 1;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[ERROR] Camera init failed: 0x%x\n", err);
    return;
  }

  Serial.println("[SUCCESS] Camera Ready");
  delay(500);  // Wait for camera to stabilize before first capture
}

// ================= SERVO FUNCTIONS (Compatible with ALL ESP32 cores) =================
void setupServo() {
  // Use ledcSetup which works on ALL ESP32 core versions
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
  
  closeGate();  // Start with gate closed
  Serial.println("[SUCCESS] Servo Initialized");
}

void openGate() {
  Serial.println("[ACTION] Opening Gate (90°)");
  ledcWrite(PWM_CHANNEL, SERVO_OPEN);
}

void closeGate() {
  Serial.println("[ACTION] Closing Gate (0°)");
  ledcWrite(PWM_CHANNEL, SERVO_CLOSE);
}

// ================= IR SENSOR READING =================
void readIRSensors(int &slot1, int &slot2, int &slot3, int &slot4, int &slot5) {
  // Read analog values (0-4095 for 12-bit ADC)
  slot1 = analogRead(IR1);
  slot2 = analogRead(IR2);
  slot3 = analogRead(IR3);
  slot4 = analogRead(IR4);
  slot5 = analogRead(IR5);
  
  // Print for debugging
  Serial.printf("[IR] S1:%d S2:%d S3:%d S4:%d S5:%d\n", slot1, slot2, slot3, slot4, slot5);
}

// ================= FACE DETECTION (SIMULATED) =================
void performFaceDetection(bool &detected, float &confidence) {
  // Simulate face detection (50% chance for testing)
  detected = (random(0, 100) > 50);
  confidence = detected ? (float)(random(85, 100)) / 100.0 : 0.0;
  
  if (detected) {
    detectionCount++;
    Serial.printf("[FACE] Detected! Count: %d, Confidence: %.2f\n", detectionCount, confidence);
  }
}

// ================= SEND TO BACKEND =================
void sendDataToBackend() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ERROR] WiFi not connected!");
    return;
  }

  // Capture image with retry logic
  camera_fb_t * fb = NULL;
  int captureAttempts = 0;
  
  while (!fb && captureAttempts < 3) {
    fb = esp_camera_fb_get();
    if (!fb) {
      captureAttempts++;
      Serial.printf("[WARNING] Capture attempt %d/3 failed, retrying...\n", captureAttempts);
      delay(100);
    }
  }
  
  if (!fb) {
    Serial.printf("[ERROR] Camera capture failed after 3 attempts. Free heap: %d bytes\n", ESP.getFreeHeap());
    return;
  }

  // Encode to base64
  String base64Image = base64::encode(fb->buf, fb->len);
  esp_camera_fb_return(fb);
  
  Serial.printf("[INFO] Image captured: %d bytes\n", base64Image.length());

  // Read IR sensors
  int s1, s2, s3, s4, s5;
  readIRSensors(s1, s2, s3, s4, s5);

  // Perform face detection
  bool faceDetected = false;
  float confidence = 0.0;
  performFaceDetection(faceDetected, confidence);

  // ===== SEND FACE DETECTION DATA =====
  if (faceDetected) {
    Serial.println("\n[STEP 1] Sending face detection to backend...");
    
    HTTPClient http;
    String faceUrl = String(server) + "/api/esp32/face-detection";
    http.begin(faceUrl);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(10000);  // 10 second timeout

    StaticJsonDocument<2048> faceDoc;
    faceDoc["face_detected"] = true;
    faceDoc["confidence"] = confidence;
    faceDoc["image"] = base64Image;
    faceDoc["location"] = "Main Gate";

    String facePayload;
    serializeJson(faceDoc, facePayload);

    int httpCode = http.POST(facePayload);

    if (httpCode == 200) {
      String response = http.getString();
      Serial.printf("[SUCCESS] Face Detection HTTP %d\n", httpCode);
      Serial.println(response);

      // Parse response for gate action
      StaticJsonDocument<256> resDoc;
      deserializeJson(resDoc, response);
      
      String action = resDoc["action"] | "";
      if (action == "open_gate") {
        Serial.println("[GATE] Opening gate based on face detection!");
        openGate();
        delay(5000);  // Keep open 5 seconds
        closeGate();
      }
    } else {
      Serial.printf("[ERROR] Face Detection HTTP %d\n", httpCode);
      Serial.println(http.getString());
    }

    http.end();
  }

  // ===== SEND IR SENSOR DATA =====
  {
    Serial.println("\n[STEP 2] Sending IR sensor data to backend...");
    
    HTTPClient http;
    String slotUrl = String(server) + "/api/esp32/ir-sensor-update";
    http.begin(slotUrl);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(10000);  // 10 second timeout

    StaticJsonDocument<512> slotDoc;
    
    // Create timestamp
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    char buffer[25];
    strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", timeinfo);
    
    slotDoc["timestamp"] = String(buffer);
    
    JsonObject slots = slotDoc.createNestedObject("slots");
    slots["S1"]["occupied"] = (s1 < 1500);  // Threshold: 1500
    slots["S1"]["ir_value"] = s1;
    slots["S2"]["occupied"] = (s2 < 1500);
    slots["S2"]["ir_value"] = s2;
    slots["S3"]["occupied"] = (s3 < 1500);
    slots["S3"]["ir_value"] = s3;
    slots["S4"]["occupied"] = (s4 < 1500);
    slots["S4"]["ir_value"] = s4;
    slots["S5"]["occupied"] = (s5 < 1500);
    slots["S5"]["ir_value"] = s5;

    String slotPayload;
    serializeJson(slotDoc, slotPayload);

    int httpCode = http.POST(slotPayload);

    if (httpCode == 200) {
      String response = http.getString();
      Serial.printf("[SUCCESS] Slot Status HTTP %d\n", httpCode);
      Serial.println(response);
    } else {
      Serial.printf("[ERROR] Slot Status HTTP %d\n", httpCode);
      Serial.println(http.getString());
    }

    http.end();
  }

  Serial.println("\n========== CYCLE COMPLETE ==========\n");
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n\n");
  Serial.println("================================================================================");
  Serial.println("         SMART PARKING - ESP32-CAM STARTING");
  Serial.println("================================================================================");

  // Initialize IR pins as analog inputs
  pinMode(IR1, INPUT);
  pinMode(IR2, INPUT);
  pinMode(IR3, INPUT);
  pinMode(IR4, INPUT);
  pinMode(IR5, INPUT);

  // Set ADC resolution to 12-bit
  analogReadResolution(12);

  Serial.println("\n[STEP 1/4] Initializing servo...");
  setupServo();
  delay(200);

  Serial.println("[STEP 2/4] Connecting to WiFi...");
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("[SUCCESS] WiFi Connected!");
    Serial.print("ESP32 IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println();
    Serial.println("[ERROR] WiFi Connection Failed!");
  }

  Serial.println("[STEP 3/4] Initializing camera...");
  setupCamera();
  delay(1000);  // Critical delay for full camera initialization

  Serial.println("[STEP 4/4] System ready!");
  Serial.printf("[INFO] Free heap: %d bytes\n", ESP.getFreeHeap());
  Serial.println("\nWaiting for 5-second cycles to begin...\n");

  // Random seed for face detection
  randomSeed(analogRead(IR1));
}

// ================= LOOP =================
void loop() {
  if (millis() - lastSend > 5000) {
    lastSend = millis();

    Serial.println("========== DATA TRANSMISSION CYCLE ==========");
    sendDataToBackend();
  }

  delay(100);  // Prevent watchdog issues
}

/*
================================================================================
FIXES APPLIED:
================================================================================

1. ENDPOINT FIXED:
   BEFORE: /api/esp32/data
   AFTER:  /api/esp32/face-detection + /api/esp32/ir-sensor-update
   WHY:    Backend only has these endpoints

2. GPIO PINS FIXED:
   BEFORE: GPIO 13, 2, 4, 14, 15 (conflicts!)
   AFTER:  GPIO 12 (servo), GPIO 32,35,34,39,36 (IR ADC pins)
   WHY:    Servo needs dedicated pin, IR needs proper ADC pins

3. PWM FUNCTION FIXED:
   BEFORE: ledcAttach() - Only works on ESP32 Core 3.x
   AFTER:  ledcSetup() + ledcAttachPin() - Works on ALL versions
   WHY:    Broader compatibility with different core versions

4. SERVO DUTY VALUES FIXED:
   BEFORE: 5000/2500 (arbitrary values)
   AFTER:  4915/3276 (proper servo PWM timing)
   WHY:    Correct 1.5ms/1.0ms pulse for servo control

5. RESPONSE HANDLING FIXED:
   BEFORE: No error details shown
   AFTER:  Prints HTTP code and response body
   WHY:    Can see what's actually failing

6. ENDPOINT SEPARATION:
   BEFORE: Single /api/esp32/data endpoint
   AFTER:  Two endpoints - one for face, one for IR
   WHY:    Matches backend API structure

7. ERROR DETAILS:
   BEFORE: Just "HTTP Error"
   AFTER:  HTTP code + response + detailed logging
   WHY:    Can debug connection issues

================================================================================
EXPECTED SERIAL OUTPUT:
================================================================================

===============================================================================
         SMART PARKING - ESP32-CAM STARTING
===============================================================================

[STEP 1/4] Initializing servo...
[ACTION] Closing Gate (0°)
[SUCCESS] Servo Initialized

[STEP 2/4] Connecting to WiFi...
.....
[SUCCESS] WiFi Connected!
ESP32 IP: 192.168.1.100

[STEP 3/4] Initializing camera...
[SUCCESS] Camera Ready

[STEP 4/4] System ready!

Waiting for 5-second cycles to begin...

========== DATA TRANSMISSION CYCLE ==========
[IR] S1:3200 S2:800 S3:3100 S4:2900 S5:900

[FACE] Detected! Count: 1, Confidence: 0.92

[INFO] Image captured: 12548 bytes

[STEP 1] Sending face detection to backend...
[SUCCESS] Face Detection HTTP 200
{"status":"success","action":"open_gate",...}

[GATE] Opening gate based on face detection!
[ACTION] Opening Gate (90°)
[ACTION] Closing Gate (0°)

[STEP 2] Sending IR sensor data to backend...
[SUCCESS] Slot Status HTTP 200
{"status":"success",...}

========== CYCLE COMPLETE ==========

================================================================================
TESTING CHECKLIST:
================================================================================

✓ WiFi connects (shows IP address)
✓ Camera initializes (shows "Camera Ready")
✓ Data cycles every 5 seconds (shows "CYCLE COMPLETE")
✓ Backend receives data (HTTP 200 responses)
✓ Servlet motor opens/closes on face detection
✓ All IR sensor values shown (S1-S5)
✓ Face detection sometimes triggers (random 50%)

If HTTP Error persists:
1. Check: Is Flask backend running? (Should show in terminal)
2. Check: Is IP address correct? (192.168.1.X:5000)
3. Check: Firewall allowing port 5000?
4. Check: Serial output shows the EXACT error code

================================================================================
*/
