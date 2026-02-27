# Smart Parking System v2.0 - Setup Instructions

## Files You Need

All files are already in `c:\Users\mahik\OneDrive\Desktop\SPS\`:

```
SPS/
├── ESP32_CAM_Smart_Parking_V2.ino    ✓ Arduino firmware (470 lines)
├── app_v2.py                          ✓ Flask backend (320 lines)
├── templates/
│   └── dashboard_v2.html              ✓ Admin dashboard (550 lines)
└── uploaded_images/                   (auto-created by Flask)
```

---

## Step 1: Setup Arduino Code (5 minutes)

1. **Open Arduino IDE**
2. **Create New Sketch** → Paste `ESP32_CAM_Smart_Parking_V2.ino`
3. **Configure for ESP32-CAM:**
   - Board: `AI-Thinker ESP32-CAM`
   - PSRAM: `Enabled` (⚠️ CRITICAL!)
   - Partition: `Huge APP (3MB No OTA/1MB SPIFFS)`
   - Port: Select your USB port

4. **Update Configuration** (Lines 39-42):
   ```cpp
   const char* ssid = "YOUR_WIFI_NAME";           // Line 39
   const char* password = "YOUR_WIFI_PASSWORD";   // Line 40
   const char* serverUrl = "http://10.11.91.109:5000"; // Line 42 - CHANGE IP if different
   ```

5. **Upload Sketch** (takes ~2 minutes)

---

## Step 2: Setup Flask Backend (5 minutes)

1. **Rename File:**
   - `app_v2.py` → `app.py`

2. **Create Folder Structure:**
   ```
   SPS/
   ├── app.py
   ├── templates/
   │   └── dashboard_v2.html
   ```

3. **Verify Files Are In Place:**
   - `app.py` (320 lines)
   - `templates/dashboard_v2.html` (550 lines)

---

## Step 3: Start Flask Server (2 minutes)

### Windows PowerShell:

```powershell
# Navigate to SPS folder
cd C:\Users\mahik\OneDrive\Desktop\SPS

# Activate Python virtual environment (if using venv)
.\.venv\Scripts\activate

# OR use Python directly:
python app.py
```

### Expected Output:
```
============================================================
  Smart Parking System - Flask Backend v2.0
============================================================

[DB] Database initialized

[START] Flask server starting on 0.0.0.0:5000
[ADMIN] Open http://localhost:5000 in your browser
```

✓ **Server is running!**

---

## Step 4: Open Admin Dashboard (30 seconds)

1. **Open Browser**
2. **Navigate to:** `http://localhost:5000`
3. **You should see:**
   - Purple gradient background
   - "Smart Parking System" header
   - **Left panel:** "Entry Approval" showing "Loading..."
   - **Right panel:** "Approval History"

✓ **Dashboard is ready!**

---

## Step 5: Power On ESP32-CAM

### Hardware Setup:
```
ESP32-CAM
├── VCC  → 5V Power Supply
└── GND  → Power Supply Ground
```

### Watch ESP32 LED (GPIO 33):
1. **1 blink** = Camera initialized ✓
2. **2 quick blinks** = Servo initialized ✓
3. **Long pulse** = Connected to WiFi ✓

### Flask Output Should Show:
```
[UPLOAD] Image abc123def uploaded successfully
[STATUS] Image abc123def: pending
```

### Dashboard Should Show:
- Image appears in "Entry Approval" panel
- Shows JPEG preview
- Shows Device ID, Signal strength, Timestamp
- Two buttons: "Approve Entry" (green) and "Reject" (red)

✓ **System is working!**

---

## Step 6: Test Approval (5 seconds)

1. **Click "Approve Entry"** button (green)
2. **Watch Servo Motor:**
   - Rotates from 0° to 90° (opens gate)
   - Holds for 5 seconds
   - Returns to 0° (closes gate)
3. **Dashboard Updates:**
   - Image disappears from pending
   - Shows "No pending entries"
   - Ready for next vehicle

✓ **Approval workflow working!**

---

## Hardware Configuration

### ESP32-CAM Pins Used:
- **GPIO 32**: LED Status Indicator (blinks to show state)
- **GPIO 2**: Servo Motor PWM (opens/closes gate)
- **GPIO 33**: Secondary LED (status pulse)

### Camera Pins (AI-Thinker Standard):
- GPIO 13: VSYNC
- GPIO 12: HREF
- GPIO 4: PCLK
- GPIO 14: XCLK
- GPIO 15, 13, 12, 11: Data pins (D7-D4)

### Servo Motor Specification:
- **Pin:** GPIO 2
- **Range:** 0° (closed) to 90° (open)
- **Duration:** Opens for 5 seconds
- **Speed:** 50ms step increments

---

## Troubleshooting

### ESP32 LED Not Blinking
**Problem:** Power not reaching ESP32-CAM
**Solution:**
- Check VCC/GND connections
- Verify power supply is 5V
- Use breadboard for stable connections

### Dashboard Shows "Loading..."
**Problem:** Flask not receiving image
**Solution:**
- Check ESP32 WiFi credentials (line 39-40)
- Verify server IP is correct (line 42)
- Run: `ipconfig` on Windows to check your IP
- Check Flask logs for errors

### Image Not Appearing in Dashboard
**Problem:** Image uploaded but not displaying
**Solution:**
- Check `uploaded_images/` folder exists
- Verify database created: `smart_parking.db`
- Check Flask logs for upload errors
- Restart Flask: `python app.py`

### Servo Not Moving
**Problem:** Approval received but gate doesn't open
**Solution:**
- Check GPIO 2 connection to servo
- Verify servo power (separate 5V supply recommended)
- Check servo can move manually (no blockage)
- Test servo manually with servo test code

### WiFi Connection Fails
**Problem:** ESP32 can't connect to network
**Solution:**
- Double-check WiFi password (case-sensitive)
- Verify WiFi is 2.4GHz (not 5GHz)
- Move ESP32 closer to router
- Check router allows guest/unknown devices

---

## API Reference

### ESP32 → Flask

**1. Upload Image:**
```
POST /upload-image
Body: multipart/form-data
  - image: [JPEG file bytes]
  - device_id: "ESP32CAM_001"
  - rssi: -45
Response:
  {
    "image_id": "abc123def",
    "status": "pending"
  }
```

**2. Check Approval Status:**
```
GET /status/{image_id}
Response:
  {
    "status": "pending|approved|rejected",
    "servo_action": "open|stay_closed"
  }
```

### Admin → Flask

**3. Approve Image:**
```
POST /approve/{image_id}
Response:
  {
    "status": "approved",
    "servo_action": "open"
  }
```

**4. Reject Image:**
```
POST /reject/{image_id}
Response:
  {
    "status": "rejected",
    "servo_action": "stay_closed"
  }
```

---

## Database Schema

**SQLite Database:** `smart_parking.db`

```sql
CREATE TABLE images (
    id TEXT PRIMARY KEY,              -- 12-char unique image_id
    filename TEXT NOT NULL,           -- "abc123def.jpg"
    filepath TEXT NOT NULL,           -- "uploaded_images/abc123def.jpg"
    status TEXT DEFAULT 'pending',    -- pending|approved|rejected
    created_at TIMESTAMP,             -- when ESP32 uploaded
    approved_at TIMESTAMP,            -- when admin acted
    approved_by TEXT,                 -- admin username
    device_id TEXT,                   -- "ESP32CAM_001"
    rssi INTEGER                      -- WiFi signal (dBm)
);
```

---

## System Workflow

```
1. ESP32-CAM Captures Image
   └─ Calls esp_camera_fb_get()
   └─ Compresses to JPEG

2. ESP32 Uploads to Flask
   └─ POST /upload-image (multipart/form-data)
   └─ Receives image_id

3. Flask Stores Image
   └─ Saves JPEG to disk
   └─ Creates DB record with status='pending'

4. Admin Views Dashboard
   └─ Sees JPEG preview
   └─ Reads device info
   └─ Decides to approve/reject

5. Admin Clicks Button
   └─ POST /approve/{image_id} or /reject/{image_id}
   └─ Status changed in database

6. ESP32 Polls Status
   └─ GET /status/{image_id}
   └─ Gets approval status

7. if approved:
   └─ Servo opens gate (0° → 90°)
   └─ Gate stays open 5 seconds
   └─ Servo closes (90° → 0°)

8. System Ready for Next Entry
   └─ LED blinks
   └─ Back to step 1
```

---

## Performance Specs

- **Image Capture:** ~2 seconds
- **Upload Time:** ~3 seconds (depends on WiFi)
- **Admin Response:** Instant
- **Servo Opening:** 5 seconds
- **Approval Timeout:** 15 seconds (auto-reject if admin doesn't respond)
- **Max Pending Images:** 10 (database limit)

---

## Next Steps

After successful test:
1. Adjust servo timing if needed (edit `openGate()` in Arduino code)
2. Change approval timeout from 15 sec (edit `APPROVAL_TIMEOUT_MS`)
3. Add multiple camera positions
4. Monitor database growth (`smart_parking.db`)
5. Backup images periodically

---

## Support

**Common Commands:**

Stop Flask:
```powershell
Ctrl + C
```

Restart Flask:
```powershell
python app.py
```

Clear database:
```powershell
Remove-Item smart_parking.db
python app.py  # Creates new database
```

View uploaded images:
```powershell
dir uploaded_images/
```

---

**Version:** 2.0  
**Last Updated:** 2024-02-27  
**Status:** ✓ Ready for Production
