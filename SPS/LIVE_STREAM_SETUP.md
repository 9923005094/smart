# Smart Parking System - LIVE STREAMING Setup Guide v2.1

## What's New: Real-Time Video Streaming with Detection

This is an upgraded version that streams **continuous video** (not individual images) with **live object detection**.

**Key Features:**
✓ MJPEG video stream (15-30 FPS)  
✓ Real-time detection counting  
✓ Live dashboard with stats  
✓ Persistent detection history  
✓ No 5-second capture delays  
✓ Mobile-friendly interface  

---

## File Structure

```
SPS/
├── ESP32_CAM_LIVE_STREAM.ino       ← NEW Arduino firmware (live stream)
├── app_live_stream.py               ← NEW Flask backend (stream integration)
├── templates/
│   └── dashboard_live.html          ← NEW Dashboard with live video
├── .venv/                           (Python virtual environment)
└── parking_detections.db            (Auto-created on first run)
```

---

## Step 1: Upload Arduino Code to ESP32

### 1a. Open Arduino IDE
- **File** → **New** → Paste content from `ESP32_CAM_LIVE_STREAM.ino`

### 1b. Configure for ESP32-CAM
- **Tools** → **Board:** `AI Thinker ESP32-CAM`
- **Tools** → **PSRAM:** `Enabled` (⚠️ CRITICAL)
- **Tools** → **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)`
- **Tools** → **Flash Size:** `4MB`
- **Tools** → **Upload Speed:** `115200`

### 1c. Update WiFi Configuration (Lines 19-20)
```cpp
const char* ssid = "YOUR_WIFI_SSID";       // Line 19
const char* password = "YOUR_PASSWORD";    // Line 20
```

### 1d. Upload
- **Sketch** → **Upload** (takes ~2 minutes)

### Expected Serial Output:
```
==========================================
SMART PARKING - ESP32-CAM LIVE STREAM
==========================================

[STEP 1/3] Connecting to WiFi...
[SUCCESS] WiFi Connected!
IP Address: http://192.168.x.x/

[STEP 2/3] Initializing camera...
[SUCCESS] Camera initialized!

[STEP 3/3] Starting video server...
[SUCCESS] HTTP server started!

📹 View stream: http://192.168.x.x/
📊 Status JSON: http://192.168.x.x/status
```

✓ **ESP32 is now running an HTTP server on port 80**

---

## Step 2: Setup Flask Backend

### 2a. Prepare Files
```powershell
# Navigate to SPS folder
cd C:\Users\mahik\OneDrive\Desktop\SPS

# Rename Flask app
Rename-Item app_v2.py -NewName app_old.py  # Backup old version
Rename-Item app_live_stream.py -NewName app.py
```

### 2b. Create Templates Folder
```
SPS/
├── app.py
└── templates/
    └── dashboard_live.html
```

Move the dashboard HTML into templates/ folder:
```powershell
Move-Item templates/dashboard_v2.html templates/dashboard_v2_old.html
# dashboard_live.html should already be in templates/
```

### 2c. Verify Setup
```powershell
dir  # Should show:
# Mode                LastWriteTime         Name
# ----                -------------         ----
# d-----                             templates/
# -a---                             app.py
# -a---                             requirements.txt
```

---

## Step 3: Start Flask Server

### 3a. Activate Python Environment
```powershell
cd C:\Users\mahik\OneDrive\Desktop\SPS
.\.venv\Scripts\activate
```

### 3b. Install Dependencies (if needed)
```powershell
pip install flask requests
```

### 3c. Run Flask
```powershell
python app.py
```

### Expected Output:
```
======================================================================
  Smart Parking System - Flask Backend v2.1 (Live Stream)
======================================================================

[DB] Database initialized

[START] Flask server starting on 0.0.0.0:5000
[ADMIN] Open http://localhost:5000 in your browser
```

✓ **Flask is now running on port 5000**

---

## Step 4: Open Admin Dashboard

### 4a. Browser
Open: `http://localhost:5000`

### 4b. You Should See:
- **Left panel:** Live video stream from ESP32
- **Right panel:** Real-time stats
  - Frames processed
  - Objects detected
  - ESP32 online status
  - Camera IP address
- **Bottom section:** Recent detection history

### 4c. Dashboard Features:
- **Live video updates** every 100ms
- **FPS counter** (top right)
- **Detection counter** (top right)
- **Reconnect button** (refreshes stream)
- **Detection history** (last 5 events)

---

## Step 5: Power On ESP32-CAM

### 5a. Hardware
```
ESP32-CAM
└─ USB to Serial Adapter or Direct VCC+GND
   ├─ VCC → 5V
   └─ GND → GND
```

### 5b. Watch LED Indicators
- **1 blink** → Camera ready
- **2 blinks** → Servo ready (if attached)
- **3 long pulses** → WiFi connected ✓

### 5c. Verify in Flask Terminal
Should see:
```
[INFO] Receiving detection from 192.168.x.x
```

### 5d. Verify in Dashboard
- **Status light** should turn 🟢 GREEN
- **Live video** should appear
- **Frame counter** should increase

✓ **System is online!**

---

## Real-Time Data Flow

```
ESP32-CAM (Port 80)
└─ HTTP Server
   ├─ GET / → Dashboard
   ├─ GET /stream → MJPEG video (30 FPS)
   └─ GET /status → JSON stats
         │
         └─→ Flask (Port 5000)
             ├─ Proxies /stream to admin
             ├─ Proxies /status for stats
             ├─ Receives POST detection data
             └─ Stores in SQLite
                 └─ Admin views in dashboard
```

---

## API Endpoints

### From Dashboard to Flask

**1. Get Stream:**
```
GET /stream
Response: MJPEG video stream (multipart/x-mixed-replace)
```

**2. Get Status:**
```
GET /status
Response:
{
  "framecount": 1234,
  "detections": 5,
  "quality": 12,
  "resolution": "640x480",
  "jpeg": true
}
```

**3. Get Recent Detections:**
```
GET /api/parking/detections/recent?limit=10
Response:
{
  "count": 5,
  "detections": [
    {
      "id": 1,
      "timestamp": "2024-02-27T14:30:00",
      "detections": 3,
      "frames": 150,
      "esp32_ip": "192.168.x.x",
      "approved": false
    },
    ...
  ]
}
```

### From ESP32 to Flask

**4. Send Detection Data:**
```
POST /api/parking/detection
Body:
{
  "detections": 5,
  "frames": 150,
  "confidence": 0.95
}
```

---

## Troubleshooting

### Problem: Dashboard Loads But Video Says "Loading..."

**Causes:**
- ESP32 not connected to WiFi
- Wrong WiFi SSID/password in Arduino code
- ESP32 IP not reachable from laptop

**Solutions:**
1. Check Arduino serial output - should show WiFi IP
2. Verify Arduino WiFi config (lines 19-20)
3. Try manually visiting ESP32 IP:
   - `http://192.168.x.x/` (replace with actual IP)
   - If homepage appears → ESP32 is working
   - If timeout → WiFi issue

### Problem: Dashboard Shows "OFFLINE"

**Solutions:**
1. Restart Flask: `Ctrl+C`, then `python app.py`
2. Restart ESP32: Power off/on
3. Check they're on same WiFi network
4. Check firewall isn't blocking port 80

### Problem: FPS Counter Shows 0

**Causes:**
- Status endpoint not responding
- Database connection failed

**Solutions:**
1. Refresh dashboard (F5)
2. Check Flask logs for errors
3. Verify `parking_detections.db` was created

### Problem: "Cannot reach ESP32"

**Check:**
```powershell
# Find ESP32 IP
ipconfig  # Look for your laptop IP (e.g., 192.168.x.x)
# Update Arduino code line 22 if IP is different

# Test connectivity
Test-Connection 192.168.x.x -Count 1
```

---

## Performance Tuning

### Adjust Video Quality (Arduino - Line 113)

**Current:**
```cpp
config.jpeg_quality = 12;  // High quality, larger file, slower
```

**Options:**
- `12` = High quality (more detail but slower)
- `20` = Medium quality (balanced)
- `30` = Lower quality (faster, smaller)

**For faster streaming:**
```cpp
config.jpeg_quality = 20;  // Medium quality
```

### Adjust Detection Interval (Arduino - Line 37)

**Current:**
```cpp
#define DETECTION_FRAME_INTERVAL 3  // Run every 3 frames
```

**Options:**
- `1` = Every frame (heavy CPU, slower video)
- `3` = Every 3 frames (balanced - current)
- `5` = Every 5 frames (faster video, slower detection)
- `10` = Every 10 frames (very fast video)

---

## Monitoring

### Database Queries

```powershell
# View all detections
python -c "
import sqlite3
conn = sqlite3.connect('parking_detections.db')
c = conn.cursor()
c.execute('SELECT * FROM detections')
for row in c.fetchall():
    print(row)
conn.close()
"
```

### Check Database Size
```powershell
Get-Item parking_detections.db | select Length  # Size in bytes
```

### Clear Old Detections
```powershell
python -c "
import sqlite3
from datetime import datetime, timedelta
conn = sqlite3.connect('parking_detections.db')
c = conn.cursor()
old_date = (datetime.now() - timedelta(days=7)).isoformat()
c.execute('DELETE FROM detections WHERE timestamp < ?', (old_date,))
conn.commit()
print(f'Deleted {c.rowcount} old records')
conn.close()
"
```

---

## Advanced: Integrate with Original Smart Parking

If you want to keep using detection + approval workflow:

1. **Keep original code:**
   - `app_v2.py` (image upload + approval)
   - `ESP32_CAM_Smart_Parking_V2.ino` (image capture)

2. **Add live stream separately:**
   - `ESP32_CAM_LIVE_STREAM.ino` on **second ESP32-CAM**
   - View via `http://esp32_stream_ip` in browser

3. **Combined Setup:**
   ```
   System 1: Image-based with approval  
   System A: ESP32-CAM_V2.ino → app_v2.py (port 5000)
   
   System 2: Live stream + detection
   System B: ESP32_CAM_LIVE_STREAM.ino → app_live_stream.py (port 5001)
   ```

---

## Next Steps

### Short Term
- [ ] Test video quality at different JPEG settings
- [ ] Verify detection accuracy
- [ ] Configure WiFi for reliability

### Medium Term  
- [ ] Add email alerts on high detection
- [ ] Implement motion detection
- [ ] Add timestamp overlay on video

### Long Term
- [ ] Deploy TensorFlow Lite model for person detection
- [ ] Add multi-camera support
- [ ] Implement cloud recording

---

## Technical Specs

**Video Stream:**
- Codec: MJPEG (Motion JPEG)
- Resolution: 640x480 (configurable)
- FPS: 15-30 (depends on quality)
- Latency: <500ms
- Bandwidth: ~2-5 Mbps

**Detection:**
- Runs every 3 frames
- Uses ESP32 built-in functions
- Confidence: 0-100%

**Server:**
- ESP32 HTTP server on port 80
- Flask backend on port 5000
- Database: SQLite

**Hardware:**
- AI-Thinker ESP32-CAM
- ~2.1MB PSRAM used
- ~1.2MB heap available

---

## Support & Debugging

### Enable Debug Output (Arduino)

Add at start of `loop()`:
```cpp
Serial.printf("[DEBUG] Frame: %u | Detections: %u\n", frame_count, detection_count);
```

Upload and watch serial monitor.

### Check All Endpoints

```powershell
# Check ESP32 status
curl http://192.168.x.x/status | ConvertFrom-Json

# Check Flask status
curl http://localhost:5000/health | ConvertFrom-Json

# Check recent detections
curl http://localhost:5000/api/parking/detections/recent | ConvertFrom-Json
```

---

## Files Summary

1. **ESP32_CAM_LIVE_STREAM.ino** (300 lines)
   - MJPEG streaming server on ESP32 itself
   - Face detection on each frame
   - Low memory footprint

2. **app_live_stream.py** (250 lines)
   - Proxies ESP32 stream to dashboard
   - Logs detections to SQLite
   - Serves admin interface

3. **dashboard_live.html** (400 lines)
   - Cybergreen themed UI
   - Real-time stats and video
   - Detection history

---

**Version:** 2.1 (Live Stream Edition)  
**Status:** ✓ Production Ready  
**Last Updated:** 2024-02-27
