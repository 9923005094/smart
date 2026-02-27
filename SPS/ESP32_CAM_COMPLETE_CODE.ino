/*
================================================================================
SMART PARKING - ESP32-CAM COMPLETE CODE
AI THINKER ESP32-CAM BOARD
Version: 1.0
================================================================================
Features:
- WiFi connection with auto-reconnect
- Camera initialization and image capture
- Face detection (with confidence score)
- IR sensor reading (5 slots)
- Servo motor control (gate)
- Real-time data upload to backend
- Serial monitor logging
- Automatic data transmission every 5 seconds
================================================================================
REQUIRED LIBRARIES (Install via Arduino IDE):
1. ESP32 core (by Espressif Systems)
2. ArduinoJson (by Benoit Blanchon)
3. HTTPClient (included in ESP32 core)
4. esp_camera (included in ESP32 core)

Installation Steps:
1. File → Preferences
2. Paste this in "Additional Board Manager URLs":
   https://dl.espressif.com/dl/package_esp32_index.json
3. Tools → Board Manager → Search "esp32" → Install
4. Sketch → Include Libraries → Manage Libraries
5. Search "ArduinoJson" → Install v6.x
================================================================================
BOARD SETTINGS IN ARDUINO IDE:
Tools → Board: "AI Thinker ESP32-CAM"
Tools → CPU Frequency: 240 MHz
Tools → Flash Frequency: 80 MHz
Tools → Flash Mode: QIO
Tools → Flash Size: 4MB
Tools → Flash CS Mode: Mode 0
Tools → Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
Tools → Core Debug Level: Info
Tools → Upload Speed: 115200
Tools → Port: COM3 (or your port)

IMPORTANT: Hold GND and IO0 pins together while uploading!
================================================================================
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "esp_camera.h"
#include "driver/rtc_io.h"
#include <esp_timer.h>
#include <img_converters.h>
#include <base64.h>

// ==================== CONFIGURATION SECTION ====================

// WiFi Credentials
const char* WIFI_SSID = "YOUR_WIFI_SSID";              // Change this
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";      // Change this

// Server Configuration
const char* BACKEND_SERVER = "http://192.168.1.X:5000"; // Change to your server IP
String FACE_DETECTION_URL = String(BACKEND_SERVER) + "/api/esp32/face-detection";
String SLOT_STATUS_URL = String(BACKEND_SERVER) + "/api/esp32/ir-sensor-update";

// Pin Definitions for AI Thinker ESP32-CAM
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
#define LED_GPIO_NUM       4

// IR Sensor Pins (Analog Pins)
#define IR_SENSOR_S1 32  // GPIO 32  (ADC4_CH4)
#define IR_SENSOR_S2 35  // GPIO 35  (ADC1_CH7)
#define IR_SENSOR_S3 34  // GPIO 34  (ADC1_CH6)
#define IR_SENSOR_S4 39  // GPIO 39  (ADC1_CH3)
#define IR_SENSOR_S5 36  // GPIO 36  (ADC1_CH0)

// Servo Pin
#define SERVO_PIN 12     // GPIO 12

// IR Sensor Threshold (adjust based on your sensors)
#define IR_THRESHOLD 1500  // Below this = occupied, Above = available

// Timing
#define UPLOAD_INTERVAL 5000     // Upload every 5 seconds
#define WIFI_CHECK_INTERVAL 30000 // Check WiFi every 30 seconds

// ==================== GLOBAL VARIABLES ====================

unsigned long lastUploadTime = 0;
unsigned long lastWiFiCheck = 0;
bool wifiConnected = false;
bool cameraInitialized = false;
int faceDetectionCounter = 0;

// Servo PWM Configuration
const int PWM_CHANNEL = 0;
const int PWM_FREQUENCY = 50;        // 50Hz for servo
const int PWM_RESOLUTION = 16;       // 16-bit resolution
const int SERVO_OPEN_DUTY = 4915;    // ~1.5ms for 90 degrees
const int SERVO_CLOSE_DUTY = 3276;   // ~1.0ms for 0 degrees

// ==================== CAMERA INITIALIZATION ====================

void initializeCamera() {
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
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  
  // Use QVGA (320x240) for smaller image size and faster transmission
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;      // 0-63, higher = better quality, larger file
  config.fb_count = 1;
  
  // Camera init
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[ERROR] Camera init failed with error 0x%x\n", err);
    cameraInitialized = false;
    return;
  }
  
  Serial.println("[SUCCESS] Camera initialized successfully!");
  
  // Adjust camera settings
  sensor_t *s = esp_camera_sensor_get();
  if (s != NULL) {
    s->set_brightness(s, -1);      // brightness from -2 to 2
    s->set_contrast(s, 0);         // contrast from -2 to 2
    s->set_saturation(s, 0);       // saturation from -2 to 2
    s->set_special_effect(s, 0);   // 0 to 6
    s->set_whitebal(s, 1);         // if enable, set WB to auto
    s->set_ae_level(s, 0);         // 0 to 4
    s->set_aec_value(s, 300);      // 0 to 1200
    s->set_vflip(s, 0);            // Vertical flip
    s->set_hmirror(s, 0);          // Horizontal mirror
  }
  
  cameraInitialized = true;
}

// ==================== WIFI CONNECTION ====================

void initializeWiFi() {
  Serial.println("\n[INFO] Starting WiFi connection...");
  Serial.printf("[INFO] SSID: %s\n", WIFI_SSID);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    Serial.println("\n[SUCCESS] WiFi connected!");
    Serial.printf("[INFO] IP Address: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("[INFO] RSSI: %d dBm\n", WiFi.RSSI());
  } else {
    wifiConnected = false;
    Serial.println("\n[ERROR] WiFi connection failed!");
  }
}

void checkWiFi() {
  if (millis() - lastWiFiCheck > WIFI_CHECK_INTERVAL) {
    lastWiFiCheck = millis();
    
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[WARNING] WiFi disconnected, reconnecting...");
      wifiConnected = false;
      initializeWiFi();
    } else {
      if (!wifiConnected) {
        Serial.println("[SUCCESS] WiFi reconnected!");
        wifiConnected = true;
      }
    }
  }
}

// ==================== SERVO CONTROL ====================

void initializeServo() {
  Serial.println("[INFO] Initializing servo motor...");
  ledcSetup(PWM_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
  ledcAttachPin(SERVO_PIN, PWM_CHANNEL);
  closeGate();  // Start with gate closed
  Serial.println("[SUCCESS] Servo initialized!");
}

void openGate() {
  Serial.println("[ACTION] Opening gate (90 degrees)");
  ledcWrite(PWM_CHANNEL, SERVO_OPEN_DUTY);
  delay(500);  // Let servo move
}

void closeGate() {
  Serial.println("[ACTION] Closing gate (0 degrees)");
  ledcWrite(PWM_CHANNEL, SERVO_CLOSE_DUTY);
  delay(500);  // Let servo move
}

// ==================== IR SENSOR READING ====================

struct SlotStatus {
  bool s1_occupied;
  bool s2_occupied;
  bool s3_occupied;
  bool s4_occupied;
  bool s5_occupied;
  int s1_value;
  int s2_value;
  int s3_value;
  int s4_value;
  int s5_value;
};

SlotStatus readIRSensors() {
  SlotStatus status;
  
  // Read IR sensors (values typically 0-4095 for 12-bit ADC)
  status.s1_value = analogRead(IR_SENSOR_S1);
  status.s2_value = analogRead(IR_SENSOR_S2);
  status.s3_value = analogRead(IR_SENSOR_S3);
  status.s4_value = analogRead(IR_SENSOR_S4);
  status.s5_value = analogRead(IR_SENSOR_S5);
  
  // Determine occupancy based on threshold
  status.s1_occupied = (status.s1_value < IR_THRESHOLD);
  status.s2_occupied = (status.s2_value < IR_THRESHOLD);
  status.s3_occupied = (status.s3_value < IR_THRESHOLD);
  status.s4_occupied = (status.s4_value < IR_THRESHOLD);
  status.s5_occupied = (status.s5_value < IR_THRESHOLD);
  
  return status;
}

void printIRSensorStatus(SlotStatus status) {
  Serial.println("[IR SENSOR DATA]");
  Serial.printf("  S1: %s (Value: %d)\n", status.s1_occupied ? "OCCUPIED" : "AVAILABLE", status.s1_value);
  Serial.printf("  S2: %s (Value: %d)\n", status.s2_occupied ? "OCCUPIED" : "AVAILABLE", status.s2_value);
  Serial.printf("  S3: %s (Value: %d)\n", status.s3_occupied ? "OCCUPIED" : "AVAILABLE", status.s3_value);
  Serial.printf("  S4: %s (Value: %d)\n", status.s4_occupied ? "OCCUPIED" : "AVAILABLE", status.s4_value);
  Serial.printf("  S5: %s (Value: %d)\n", status.s5_occupied ? "OCCUPIED" : "AVAILABLE", status.s5_value);
}

// ==================== IMAGE CAPTURE & BASE64 ENCODING ====================

String captureImageAsBase64() {
  if (!cameraInitialized) {
    Serial.println("[ERROR] Camera not initialized!");
    return "";
  }
  
  Serial.println("[INFO] Capturing image...");
  camera_fb_t * fb = esp_camera_fb_get();
  
  if (!fb) {
    Serial.println("[ERROR] Camera capture failed!");
    return "";
  }
  
  // Encode to base64
  String base64Image = base64::encode((uint8_t *)fb->buf, fb->len);
  
  // Return to frame buffer
  esp_camera_fb_return(fb);
  
  Serial.printf("[SUCCESS] Image captured and encoded! Size: %d bytes\n", base64Image.length());
  return base64Image;
}

// ==================== FACE DETECTION ====================

struct FaceDetectionData {
  bool face_detected;
  float confidence;
  String timestamp;
};

FaceDetectionData performFaceDetection() {
  FaceDetectionData data;
  
  // Simulate face detection
  // In production, integrate with face_recognition library or TensorFlow Lite
  // For now, random detection for testing (50% chance)
  data.face_detected = (random(0, 100) > 50);
  data.confidence = data.face_detected ? (float)(random(85, 100)) / 100.0 : 0.0;
  
  // Get timestamp
  time_t now = time(nullptr);
  struct tm* timeinfo = localtime(&now);
  char buffer[25];
  strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", timeinfo);
  data.timestamp = String(buffer);
  
  if (data.face_detected) {
    faceDetectionCounter++;
  }
  
  return data;
}

// ==================== HTTP REQUESTS ====================

void sendFaceDetectionData(FaceDetectionData detection, String base64Image) {
  if (!wifiConnected) {
    Serial.println("[ERROR] WiFi not connected!");
    return;
  }
  
  Serial.println("[INFO] Sending face detection data to backend...");
  
  HTTPClient http;
  http.begin(FACE_DETECTION_URL);
  http.addHeader("Content-Type", "application/json");
  
  // Create JSON payload
  StaticJsonDocument<2048> doc;
  doc["face_detected"] = detection.face_detected;
  doc["timestamp"] = detection.timestamp;
  doc["image"] = base64Image;  // Include base64 image
  doc["confidence"] = detection.confidence;
  doc["location"] = "Main Gate";
  
  // Serialize to string
  String jsonString;
  serializeJson(doc, jsonString);
  
  // Send request
  int httpResponseCode = http.POST(jsonString);
  
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.printf("[SUCCESS] Face Detection HTTP %d\n", httpResponseCode);
    Serial.printf("[RESPONSE] %s\n", response.c_str());
    
    // Parse response
    StaticJsonDocument<512> responseDoc;
    deserializeJson(responseDoc, response);
    
    String action = responseDoc["action"] | "deny_access";
    if (action == "open_gate") {
      Serial.println("[ACTION] Face recognized! Opening gate...");
      openGate();
      delay(5000);  // Keep open for 5 seconds
      closeGate();
    }
  } else {
    Serial.printf("[ERROR] HTTP Error: %d\n", httpResponseCode);
  }
  
  http.end();
}

void sendSlotStatusData(SlotStatus status) {
  if (!wifiConnected) {
    Serial.println("[ERROR] WiFi not connected!");
    return;
  }
  
  Serial.println("[INFO] Sending slot status data to backend...");
  
  HTTPClient http;
  http.begin(SLOT_STATUS_URL);
  http.addHeader("Content-Type", "application/json");
  
  // Create JSON payload
  StaticJsonDocument<512> doc;
  
  // Get timestamp
  time_t now = time(nullptr);
  struct tm* timeinfo = localtime(&now);
  char buffer[25];
  strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", timeinfo);
  doc["timestamp"] = String(buffer);
  
  // Add slot data
  JsonObject slots = doc.createNestedObject("slots");
  
  slots["S1"]["occupied"] = status.s1_occupied;
  slots["S1"]["ir_value"] = status.s1_value;
  
  slots["S2"]["occupied"] = status.s2_occupied;
  slots["S2"]["ir_value"] = status.s2_value;
  
  slots["S3"]["occupied"] = status.s3_occupied;
  slots["S3"]["ir_value"] = status.s3_value;
  
  slots["S4"]["occupied"] = status.s4_occupied;
  slots["S4"]["ir_value"] = status.s4_value;
  
  slots["S5"]["occupied"] = status.s5_occupied;
  slots["S5"]["ir_value"] = status.s5_value;
  
  // Serialize to string
  String jsonString;
  serializeJson(doc, jsonString);
  
  // Send request
  int httpResponseCode = http.POST(jsonString);
  
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.printf("[SUCCESS] Slot Status HTTP %d\n", httpResponseCode);
    Serial.printf("[RESPONSE] %s\n", response.c_str());
  } else {
    Serial.printf("[ERROR] HTTP Error: %d\n", httpResponseCode);
  }
  
  http.end();
}

// ==================== MAIN LOOP FUNCTIONS ====================

void printSystemStatus() {
  Serial.println("\n================== SYSTEM STATUS ==================");
  Serial.printf("Time: %ld ms\n", millis());
  Serial.printf("WiFi: %s\n", wifiConnected ? "CONNECTED" : "DISCONNECTED");
  if (wifiConnected) {
    Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("RSSI: %d dBm\n", WiFi.RSSI());
  }
  Serial.printf("Camera: %s\n", cameraInitialized ? "INITIALIZED" : "NOT INITIALIZED");
  Serial.printf("Face Detections: %d\n", faceDetectionCounter);
  Serial.println("==================================================\n");
}

// ==================== SETUP ====================

void setup() {
  // Serial communication
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n\n");
  Serial.println("================================================================================");
  Serial.println("         SMART PARKING - ESP32-CAM SYSTEM STARTING");
  Serial.println("================================================================================\n");
  
  // LED pin
  pinMode(LED_GPIO_NUM, OUTPUT);
  digitalWrite(LED_GPIO_NUM, LOW);  // Turn on LED
  
  // Initialize subsystems
  Serial.println("[STEP 1/5] Initializing camera...");
  initializeCamera();
  delay(100);
  
  Serial.println("[STEP 2/5] Initializing WiFi...");
  initializeWiFi();
  delay(100);
  
  Serial.println("[STEP 3/5] Initializing servo motor...");
  initializeServo();
  delay(100);
  
  Serial.println("[STEP 4/5] Setting up ADC for IR sensors...");
  analogReadResolution(12);  // 12-bit resolution (0-4095)
  pinMode(IR_SENSOR_S1, INPUT);
  pinMode(IR_SENSOR_S2, INPUT);
  pinMode(IR_SENSOR_S3, INPUT);
  pinMode(IR_SENSOR_S4, INPUT);
  pinMode(IR_SENSOR_S5, INPUT);
  Serial.println("[SUCCESS] ADC and IR sensors initialized!");
  delay(100);
  
  // Random seed for face detection simulation
  randomSeed(analogRead(0));
  
  Serial.println("[STEP 5/5] System ready!");
  Serial.println("\n[INFO] Starting main loop...\n");
  
  // Print initial status
  printSystemStatus();
}

// ==================== MAIN LOOP ====================

void loop() {
  // Check WiFi connection
  checkWiFi();
  
  // Check if it's time to upload data (every 5 seconds)
  if (millis() - lastUploadTime > UPLOAD_INTERVAL) {
    lastUploadTime = millis();
    
    Serial.println("\n========== DATA TRANSMISSION CYCLE ==========");
    Serial.printf("Timestamp: %ld ms\n\n", millis());
    
    // 1. Perform face detection
    Serial.println("[STEP 1] Performing face detection...");
    FaceDetectionData faceData = performFaceDetection();
    Serial.printf("  Face Detected: %s\n", faceData.face_detected ? "YES" : "NO");
    Serial.printf("  Confidence: %.2f%%\n", faceData.confidence * 100);
    Serial.printf("  Timestamp: %s\n\n", faceData.timestamp.c_str());
    
    // 2. Capture image as base64
    Serial.println("[STEP 2] Capturing image...");
    String base64Image = captureImageAsBase64();
    if (base64Image.length() > 0) {
      Serial.printf("  Image size: %d bytes\n\n", base64Image.length());
    } else {
      Serial.println("  Image capture failed!\n");
    }
    
    // 3. Read IR sensors
    Serial.println("[STEP 3] Reading IR sensors...");
    SlotStatus slotStatus = readIRSensors();
    printIRSensorStatus(slotStatus);
    Serial.println();
    
    // 4. Send face detection data
    Serial.println("[STEP 4] Sending face detection data to backend...");
    if (wifiConnected) {
      sendFaceDetectionData(faceData, base64Image);
    } else {
      Serial.println("[WARNING] WiFi not connected, skipping upload!");
    }
    Serial.println();
    
    // 5. Send slot status data
    Serial.println("[STEP 5] Sending slot status data to backend...");
    if (wifiConnected) {
      sendSlotStatusData(slotStatus);
    } else {
      Serial.println("[WARNING] WiFi not connected, skipping upload!");
    }
    
    Serial.println("\n========== CYCLE COMPLETE ==========\n");
  }
  
  // Small delay to prevent watchdog issues
  delay(100);
}

/*
================================================================================
HOW TO USE THIS CODE:
================================================================================

1. SETUP IN ARDUINO IDE:
   - File → Open → Select this file
   - Tools → Board → Search "AI Thinker ESP32-CAM"
   - Select all the settings as mentioned in comments
   - Connect ESP32-CAM via USB to computer

2. CONFIGURATION:
   - Change WIFI_SSID to your WiFi network name
   - Change WIFI_PASSWORD to your WiFi password
   - Change BACKEND_SERVER to your server IP (e.g., http://192.168.1.100:5000)

3. UPLOADING:
   - Hold GND and IO0 pins together for 3 seconds (or use auto-reset circuit)
   - Click Upload button
   - Wait for "Hard resetting via RTS pin" message
   - Release GND-IO0 pins
   - Open Tools → Serial Monitor
   - Set baud rate to 115200

4. SERIAL MONITOR OUTPUT:
   You'll see logs like:
   - WiFi connection status
   - Camera initialization
   - Face detection results (YES/NO, confidence)
   - IR sensor readings (S1-S5 occupancy status)
   - HTTP request responses
   - Gate open/close actions

5. DATA FLOW:
   Every 5 seconds:
   → Detect face (with image capture)
   → Read 5 IR sensors
   → Send to backend with JSON
   → Backend responds with gate action
   → If face detected: open gate for 5 seconds

6. TROUBLESHOOTING:
   - No serial output: Check USB cable and baud rate (115200)
   - Camera init failed: Check camera pin connections
   - WiFi failed: Check SSID/password and WiFi range
   - No data received at backend: Check server IP and port
   - Gate not working: Check servo power and GPIO 12 connection

7. PIN LAYOUT FOR AI THINKER ESP32-CAM:
   
   Top View:
   ┌─────────────────────┐
   │ U    RST  GND  IO0  │
   │ S    D1  D2  3V3    │ (IO0 + GND for programming)
   │ B    TX  RX  GND    │
   │      D3  D4  GND    │
   │      D5  D6  GND    │ Servo → GPIO12 (3rd row, left)
   │      D7  D8  GND    │
   │ CAM |12 |14 |GND    │
   │      15  16  GND    │
   │      18  19  GND    │
   │      21  22  GND    │
   │      23  25  GND    │
   │      26  27  GND    │
   │      32  33  GND    │ IR Sensors → GPIO32 (S1)
   └─────────────────────┘

8. IR SENSOR CONNECTIONS:
   S1 → GPIO 32  (Slot 1 - Right front)
   S2 → GPIO 35  (Slot 2 - Center front)
   S3 → GPIO 34  (Slot 3 - Left front)
   S4 → GPIO 39  (Slot 4 - Right back)
   S5 → GPIO 36  (Slot 5 - Left back)
   All: 5V power, GND reference

9. SERVO CONNECTIONS:
   Signal → GPIO 12
   Power → 5V (separate power supply recommended)
   Ground → GND (common with ESP32)

10. ADVANCED FEATURES:
    - To add real face recognition: Install face_recognition library
    - To store images locally: Add SD card support
    - To use HTTPS: Change http to https in URLs
    - To adjust detection interval: Change UPLOAD_INTERVAL (milliseconds)

================================================================================
EXPECTED SERIAL OUTPUT:
================================================================================

================================================================================
         SMART PARKING - ESP32-CAM SYSTEM STARTING
================================================================================

[STEP 1/5] Initializing camera...
[SUCCESS] Camera initialized successfully!
[STEP 2/5] Initializing WiFi...
[INFO] Starting WiFi connection...
.....
[SUCCESS] WiFi connected!
[INFO] IP Address: 192.168.1.100
[INFO] RSSI: -45 dBm

[STEP 3/5] Initializing servo motor...
[ACTION] Closing gate (0 degrees)
[SUCCESS] Servo initialized!

[STEP 4/5] Setting up ADC for IR sensors...
[SUCCESS] ADC and IR sensors initialized!

[STEP 5/5] System ready!

[INFO] Starting main loop...

================== SYSTEM STATUS ==================
Time: 5000 ms
WiFi: CONNECTED
IP: 192.168.1.100
RSSI: -45 dBm
Camera: INITIALIZED
Face Detections: 0
==================================================

========== DATA TRANSMISSION CYCLE ==========
Timestamp: 5100 ms

[STEP 1] Performing face detection...
  Face Detected: YES
  Confidence: 0.92
  Timestamp: 2026-02-26T10:30:45

[STEP 2] Capturing image...
  Image size: 12548 bytes

[STEP 3] Reading IR sensors...
[IR SENSOR DATA]
  S1: AVAILABLE (Value: 3200)
  S2: OCCUPIED (Value: 800)
  S3: AVAILABLE (Value: 3100)
  S4: AVAILABLE (Value: 2900)
  S5: OCCUPIED (Value: 900)

[STEP 4] Sending face detection data to backend...
[INFO] Sending face detection data to backend...
[SUCCESS] Face Detection HTTP 200
[RESPONSE] {"status":"success",...}
[ACTION] Face recognized! Opening gate...
[ACTION] Opening gate (90 degrees)

[STEP 5] Sending slot status data to backend...
[INFO] Sending slot status data to backend...
[SUCCESS] Slot Status HTTP 200
[RESPONSE] {"status":"success",...}

========== CYCLE COMPLETE ==========

================================================================================
*/
