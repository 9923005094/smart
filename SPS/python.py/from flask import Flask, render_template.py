from flask import Flask, render_template, request, redirect, session, jsonify
import MySQLdb
from datetime import datetime
import os
import json
import base64

# Get the parent directory of the current script
base_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
template_dir = os.path.join(base_dir, 'templates')

app = Flask(__name__, template_folder=template_dir)
app.secret_key = "parking_system_secret_key"

# In-memory user storage (in production, use database)
registered_users = {
    'user123': {'password': 'password', 'email': 'user@example.com', 'phone': '1234567890'},
    'demo': {'password': 'demo123', 'email': 'demo@example.com', 'phone': '9876543210'}
}

# In-memory bookings storage (in production, use database)
all_bookings = []

# In-memory ESP32/IoT data storage (face detection and IR sensor updates)
face_detections = []  # Stores face detection logs with timestamps and images
slot_status_updates = []  # Stores real-time slot occupancy data from IR sensors
captured_images = {}  # Stores latest captured image path for each timestamp

# Database connection with error handling
try:
    db = MySQLdb.connect(
        host="localhost",
        user="root",
        passwd="password",
        db="parking"
    )
    print("Database connected successfully!")
except MySQLdb.Error as e:
    print(f"Database connection failed: {e}")
    print("Running in demo mode without database...")
    db = None

@app.route('/')
def home():
    return render_template("login.html")

@app.route('/user-login', methods=['GET', 'POST'])
def user_login():
    success = request.args.get('success')
    if request.method == 'POST':
        username = request.form.get('username')
        password = request.form.get('password')
        
        # Check if user exists and password matches
        if username in registered_users and registered_users[username]['password'] == password:
            session['user'] = username
            session['role'] = 'user'
            return redirect('/user-dashboard')
        return render_template("user_login.html", error="Invalid username or password")
    
    return render_template("user_login.html", success=success)

@app.route('/user-register', methods=['GET', 'POST'])
def user_register():
    if request.method == 'POST':
        username = request.form.get('username')
        password = request.form.get('password')
        confirm_password = request.form.get('confirm_password')
        email = request.form.get('email')
        phone = request.form.get('phone')
        
        # Validation
        if not username or not password or not email or not phone:
            return render_template("user_register.html", error="All fields are required")
        
        if len(username) < 3:
            return render_template("user_register.html", error="Username must be at least 3 characters")
        
        if len(password) < 6:
            return render_template("user_register.html", error="Password must be at least 6 characters")
        
        if password != confirm_password:
            return render_template("user_register.html", error="Passwords do not match")
        
        if username in registered_users:
            return render_template("user_register.html", error="Username already exists")
        
        if '@' not in email:
            return render_template("user_register.html", error="Invalid email address")
        
        if len(phone) < 10:
            return render_template("user_register.html", error="Invalid phone number")
        
        # Register user
        registered_users[username] = {
            'password': password,
            'email': email,
            'phone': phone
        }
        
        return redirect('/user-login?success=Registration successful! Please login.')
    
    return render_template("user_register.html")

@app.route('/admin-login', methods=['GET', 'POST'])
def admin_login():
    if request.method == 'POST':
        username = request.form.get('username')
        password = request.form.get('password')
        
        # Admin credentials (demo)
        if username == 'admin' and password == 'admin123':
            session['user'] = username
            session['role'] = 'admin'
            return redirect('/admin-dashboard')
        return render_template("admin_login.html", error="Invalid admin credentials")
    
    return render_template("admin_login.html")

@app.route('/user-dashboard')
def user_dashboard():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    return render_template("home_landing.html", username=session['user'])

@app.route('/booking-dashboard')
def booking_dashboard():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    return render_template("user_dashboard.html", username=session['user'])

@app.route('/admin-dashboard')
def admin_dashboard():
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    return render_template("admin_dashboard.html", username=session['user'])

@app.route('/admin-iot-dashboard')
def admin_iot_dashboard():
    """IoT monitoring dashboard for ESP32-CAM and IR sensors"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    return render_template("admin_iot_dashboard.html", username=session['user'])

@app.route('/logout')
def logout():
    session.clear()
    return redirect('/')

@app.route('/booking-details')
def booking_details():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
    # Get booking parameters from query string
    slot = request.args.get('slot', 'Slot A01')
    date = request.args.get('date', 'February 25, 2026')
    start_time = request.args.get('startTime', '08:00')
    end_time = request.args.get('endTime', '10:00')
    
    return render_template("booking_details.html", 
                         username=session['user'],
                         slot=slot,
                         date=date,
                         start_time=start_time,
                         end_time=end_time)

@app.route('/select-slot')
def select_slot():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
    return render_template("select_slot.html", username=session['user'])

@app.route('/my-bookings')
def my_bookings():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
    return render_template("my_bookings.html", username=session['user'])

@app.route('/payment')
def payment():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
    return render_template("payment.html", username=session['user'])

@app.route('/api/bookings', methods=['GET'])
def get_bookings():
    """API endpoint for real-time booking data"""
    if 'user' not in session:
        return jsonify({'bookings': []})
    
    username = session['user']
    user_bookings = [b for b in all_bookings if b.get('username') == username]
    return jsonify({'bookings': user_bookings})

@app.route('/api/slots-availability', methods=['GET'])
def get_slots_availability():
    """API endpoint for real-time slot availability"""
    total_slots = 5
    booked_slots = len(all_bookings)
    
    return jsonify({
        'total': total_slots,
        'booked': min(booked_slots, total_slots),
        'available': max(0, total_slots - booked_slots),
        'slots': [
            {'id': 'S1', 'name': 'S1', 'isHandicapped': True, 'available': booked_slots < 1},
            {'id': 'S2', 'name': 'S2', 'isHandicapped': True, 'available': booked_slots < 2},
            {'id': 'S3', 'name': 'S3', 'isHandicapped': False, 'available': booked_slots < 3},
            {'id': 'S4', 'name': 'S4', 'isHandicapped': False, 'available': booked_slots < 4},
            {'id': 'S5', 'name': 'S5', 'isHandicapped': False, 'available': booked_slots < 5}
        ]
    })

@app.route('/confirm-booking', methods=['POST', 'GET'])
def confirm_booking():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
    # Handle POST data from old flow
    if request.method == 'POST':
        # Get form data
        first_name = request.form.get('firstName', '')
        last_name = request.form.get('lastName', '')
        email = request.form.get('email', '')
        phone = request.form.get('phone', '')
        vehicle_type = request.form.get('vehicleType', '')
        vehicle_number = request.form.get('vehicleNumber', '')
        vehicle_color = request.form.get('vehicleColor', '')
        vehicle_model = request.form.get('vehicleModel', '')
        
        # Get hidden booking info
        date = request.form.get('date', '')
        start_time = request.form.get('startTime', '')
        end_time = request.form.get('endTime', '')
        slot_name = request.form.get('slotName', '')
        total_amount = request.form.get('totalAmount', '0')
        
        # Store booking data in session for confirmation page
        session['booking_data'] = {
            'firstName': first_name,
            'lastName': last_name,
            'email': email,
            'phone': phone,
            'vehicleType': vehicle_type,
            'vehicleNumber': vehicle_number,
            'vehicleColor': vehicle_color,
            'vehicleModel': vehicle_model,
            'slot': slot_name,
            'date': date,
            'startTime': start_time,
            'endTime': end_time,
            'totalAmount': total_amount
        }
    
    # Get booking data from session or it will be in localStorage on client
    booking_data = session.get('booking_data', {})
    
    # Check for duplicate booking - same user, same date, same time
    user_date_time_bookings = [
        b for b in all_bookings 
        if b.get('username') == session['user'] 
        and b.get('date') == booking_data.get('date')
        and b.get('startTime') == booking_data.get('startTime')
    ]
    
    if user_date_time_bookings:
        # Return error message
        error_msg = 'You already have a booking for this date and time! Each time slot can only be booked once.'
        if request.method == 'POST':
            return render_template("booking_confirmation.html", 
                                 username=session['user'], 
                                 error=error_msg,
                                 booking={})
        # For GET requests, pass error to template via session
        session['booking_error'] = error_msg
        return redirect('/my-bookings')
    
    # Generate booking reference
    import random
    ref_number = 'PKG-' + str(datetime.now().year) + '-' + str(random.randint(1000, 9999))
    
    # Save booking to all_bookings
    booking = {
        'refNumber': ref_number,
        'username': session['user'],
        'firstName': booking_data.get('firstName', ''),
        'lastName': booking_data.get('lastName', ''),
        'email': booking_data.get('email', ''),
        'phone': booking_data.get('phone', ''),
        'vehicleType': booking_data.get('vehicleType', ''),
        'vehicleNumber': booking_data.get('vehicleNumber', ''),
        'vehicleColor': booking_data.get('vehicleColor', ''),
        'vehicleModel': booking_data.get('vehicleModel', ''),
        'slot': booking_data.get('slot', ''),
        'date': booking_data.get('date', ''),
        'startTime': booking_data.get('startTime', ''),
        'endTime': booking_data.get('endTime', ''),
        'totalAmount': booking_data.get('totalAmount', '0'),
        'bookingTime': datetime.now().isoformat(),
        'status': 'confirmed'
    }
    
    all_bookings.append(booking)
    
    # Save to database if available
    if db is not None:
        try:
            cursor = db.cursor()
            cursor.execute("""INSERT INTO bookings(name, slot, phone, email) 
                             VALUES(%s, %s, %s, %s)""", 
                          (booking_data.get('firstName', '') + ' ' + booking_data.get('lastName', ''), 
                           booking_data.get('slot', ''), 
                           booking_data.get('phone', ''), 
                           booking_data.get('email', '')))
            db.commit()
        except Exception as e:
            print(f"Database error: {e}")
    
    # Pass booking data to template
    booking['refNumber'] = ref_number
    session['last_booking'] = booking
    
    # For GET or if no POST data, booking data should be in localStorage on client
    # The booking_confirmation.html page will handle reading from localStorage
    
    # In demo mode or production, just render confirmation page
    return render_template("booking_confirmation.html", username=session['user'], booking=booking)

@app.route('/book', methods=['POST'])
def book():
    if 'user' not in session:
        return redirect('/user-login')
    
    name = request.form.get('name', session['user'])
    slot = request.form.get('slot')

    if db is None:
        return "Demo Mode: Slot booking received (DB not connected) - Name: " + name + ", Slot: " + slot
    
    try:
        cursor = db.cursor()
        cursor.execute("INSERT INTO bookings(name, slot) VALUES(%s,%s)", (name, slot))
        db.commit()
        return "Slot Booked Successfully"
    except Exception as e:
        return f"Booking failed: {e}"

# ==================== ESP32-CAM IoT ENDPOINTS ====================

@app.route('/api/esp32/face-detection', methods=['POST'])
def esp32_face_detection():
    """
    Receives camera image from ESP32-CAM
    Accepts simple format:
    {
        "image": "base64_encoded_image_data",
        "timestamp": unix_timestamp
    }
    """
    try:
        data = request.get_json()
        
        # Convert unix timestamp to ISO format if needed
        timestamp = data.get('timestamp', datetime.now().isoformat())
        if isinstance(timestamp, (int, float)):
            timestamp = datetime.fromtimestamp(timestamp).isoformat()
        
        # Create detection log entry with received image
        detection_log = {
            'timestamp': timestamp,
            'image_base64': data.get('image', ''),  # Store the actual camera image
            'face_detected': True if data.get('image') else False,
            'location': 'Gate Entrance',
            'status': 'Image Received'
        }
        
        # Store in face_detections list (keep last 100 entries)
        face_detections.insert(0, detection_log)
        if len(face_detections) > 100:
            face_detections.pop()
        
        print(f"[INFO] Image received: {len(data.get('image', ''))} chars, stored {len(face_detections)} total images")
        
        return jsonify({
            'status': 'success',
            'message': 'Image received and stored',
            'images_stored': len(face_detections)
        }), 200
        
    except Exception as e:
        print(f"[ERROR] Face detection endpoint: {str(e)}")
        return jsonify({'status': 'error', 'message': str(e)}), 400

@app.route('/api/esp32/ir-sensor-update', methods=['POST'])
def esp32_ir_sensor_update():
    """
    Receives IR sensor data from ESP32 (slot occupancy updates)
    Expected JSON:
    {
        "timestamp": "2026-02-26T10:30:45",
        "slots": {
            "S1": {"occupied": false, "ir_value": 250},
            "S2": {"occupied": true, "ir_value": 50},
            "S3": {"occupied": false, "ir_value": 300},
            "S4": {"occupied": true, "ir_value": 60},
            "S5": {"occupied": false, "ir_value": 280}
        }
    }
    """
    try:
        data = request.get_json()
        
        timestamp = data.get('timestamp', datetime.now().isoformat())
        slots = data.get('slots', {})
        
        # Create slot status update entry
        status_update = {
            'timestamp': timestamp,
            'slots': slots,
            'available_count': sum(1 for slot in slots.values() if not slot.get('occupied', False))
        }
        
        # Store in slot_status_updates (keep last 50 entries)
        slot_status_updates.insert(0, status_update)
        if len(slot_status_updates) > 50:
            slot_status_updates.pop()
        
        # Update all_bookings with real-time slot availability if needed
        occupied_slots = [slot_name for slot_name, status in slots.items() if status.get('occupied', False)]
        
        return jsonify({
            'status': 'success',
            'message': 'Slot status updated',
            'occupied_slots': occupied_slots,
            'available_slots': len(slots) - len(occupied_slots)
        }), 200
        
    except Exception as e:
        return jsonify({'status': 'error', 'message': str(e)}), 400

@app.route('/api/admin/face-detection-logs')
def admin_face_detection_logs():
    """Admin API to fetch face detection logs"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'logs': []}), 401
    
    # Return latest 50 face detection logs
    return jsonify({'logs': face_detections[:50]})

@app.route('/api/admin/slot-status-history')
def admin_slot_status_history():
    """Admin API to fetch slot status history"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'history': []}), 401
    
    # Return latest 20 slot status updates
    return jsonify({'history': slot_status_updates[:20]})

@app.route('/api/admin/current-slot-status')
def admin_current_slot_status():
    """Admin API to get current real-time slot status"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': {}}), 401
    
    if slot_status_updates:
        latest_status = slot_status_updates[0]
        return jsonify(latest_status)
    
    # Return default status if no updates yet
    return jsonify({
        'timestamp': datetime.now().isoformat(),
        'slots': {
            'S1': {'occupied': False, 'ir_value': 300},
            'S2': {'occupied': False, 'ir_value': 300},
            'S3': {'occupied': False, 'ir_value': 300},
            'S4': {'occupied': False, 'ir_value': 300},
            'S5': {'occupied': False, 'ir_value': 300}
        },
        'available_count': 5
    })

if __name__ == "__main__":
    print("\n" + "="*80)
    print("Starting Flask server on 0.0.0.0:5000")
    print("ESP32 can access at: http://10.11.91.109:5000/api/esp32/face-detection")
    print("="*80 + "\n")
    app.run(host='0.0.0.0', port=5000, debug=False, use_reloader=False)