from flask import Flask, render_template, request, redirect, session, jsonify
import pymysql
import pymysql.cursors
from datetime import datetime
import os
import json
import base64
import sys
import io

# Fix Unicode encoding for Windows terminal
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')

# Get the parent directory of the current script
base_dir = os.path.dirname(os.path.abspath(__file__))
template_dir = os.path.join(base_dir, 'templates')

app = Flask(__name__, template_folder=template_dir)
app.secret_key = "parking_system_secret_key_2026"

# ==================== DATABASE CONFIGURATION ====================
DB_CONFIG = {
    'host': 'localhost',
    'user': 'root',
    'password': 'Mahesh@2006',  # MySQL root password
    'database': 'parking',
    'charset': 'utf8mb4',
    'cursorclass': pymysql.cursors.DictCursor
}

def get_db_connection():
    """Get database connection with error handling"""
    try:
        conn = pymysql.connect(**DB_CONFIG)
        return conn
    except pymysql.Error as e:
        print(f"[ERROR] Database connection failed: {e}")
        return None

# Test database connection on startup
db = get_db_connection()
if db:
    print("✓ Database connected successfully!")
    db.close()
else:
    print("⚠ Running in DEMO MODE (database unavailable)")

# ==================== IN-MEMORY STORAGE FOR DEMO MODE ====================
registered_users = {
    'user123': {'password': 'password', 'email': 'user@example.com', 'phone': '1234567890'},
    'demo': {'password': 'demo123', 'email': 'demo@example.com', 'phone': '9876543210'},
    'admin': {'password': 'admin123', 'email': 'admin@parking.sys', 'phone': '0000000000'}
}

all_bookings = []
face_detections = []  # Latest camera images from ESP32
slot_status_updates = []  # IR sensor updates
pending_approvals = {}  # Device ID -> approval record
approved_entries = []  # History of approved entries

# ==================== HOME & LOGIN ROUTES ====================
@app.route('/')
def home():
    return render_template("login.html")

@app.route('/user-login', methods=['GET', 'POST'])
def user_login():
    success = request.args.get('success')
    if request.method == 'POST':
        username = request.form.get('username')
        password = request.form.get('password')
        
        # Check if user exists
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
        
        # Admin credentials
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

# ==================== BOOKING ROUTES ====================
@app.route('/booking-details')
def booking_details():
    if 'user' not in session or session.get('role') != 'user':
        return redirect('/user-login')
    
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

# ==================== API ENDPOINTS ====================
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
    
    if request.method == 'POST':
        first_name = request.form.get('firstName', '')
        last_name = request.form.get('lastName', '')
        email = request.form.get('email', '')
        phone = request.form.get('phone', '')
        vehicle_type = request.form.get('vehicleType', '')
        vehicle_number = request.form.get('vehicleNumber', '')
        vehicle_color = request.form.get('vehicleColor', '')
        vehicle_model = request.form.get('vehicleModel', '')
        date = request.form.get('date', '')
        start_time = request.form.get('startTime', '')
        end_time = request.form.get('endTime', '')
        slot_name = request.form.get('slotName', '')
        total_amount = request.form.get('totalAmount', '0')
        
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
    
    booking_data = session.get('booking_data', {})
    
    # Check for duplicate booking
    user_date_time_bookings = [
        b for b in all_bookings 
        if b.get('username') == session['user'] 
        and b.get('date') == booking_data.get('date')
        and b.get('startTime') == booking_data.get('startTime')
    ]
    
    if user_date_time_bookings:
        error_msg = 'You already have a booking for this date and time!'
        if request.method == 'POST':
            return render_template("booking_confirmation.html", 
                                 username=session['user'], 
                                 error=error_msg,
                                 booking={})
        session['booking_error'] = error_msg
        return redirect('/my-bookings')
    
    # Generate booking reference
    import random
    ref_number = 'PKG-' + str(datetime.now().year) + '-' + str(random.randint(1000, 9999))
    
    # Save booking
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
    session['last_booking'] = booking
    
    return render_template("booking_confirmation.html", username=session['user'], booking=booking)

@app.route('/book', methods=['POST'])
def book():
    if 'user' not in session:
        return redirect('/user-login')
    
    name = request.form.get('name', session['user'])
    slot = request.form.get('slot')

    db = get_db_connection()
    if db is None:
        return "Demo Mode: Slot booking received (DB not connected) - Name: " + name + ", Slot: " + slot
    
    try:
        with db.cursor() as cursor:
            cursor.execute("INSERT INTO bookings(name, slot) VALUES(%s,%s)", (name, slot))
            db.commit()
        db.close()
        return "Slot Booked Successfully"
    except Exception as e:
        return f"Booking failed: {e}"

# ==================== ESP32-CAM IoT ENDPOINTS ====================
@app.route('/api/esp32/face-detection', methods=['POST'])
def esp32_face_detection():
    """
    Receives camera image from ESP32-CAM for entry approval
    JSON Format:
    {
        "device_id": "ESP32CAM_001",
        "image_data": "hex_encoded_image",
        "image_size": 12345,
        "timestamp": unix_timestamp,
        "rssi": -45
    }
    """
    try:
        data = request.get_json()
        device_id = data.get('device_id', 'ESP32CAM_UNKNOWN')
        image_data = data.get('image_data', '')
        timestamp = data.get('timestamp', datetime.now().isoformat())
        
        # Create detection record with approval tracking
        detection_record = {
            'id': len(face_detections) + 1,
            'device_id': device_id,
            'timestamp_received': datetime.now().isoformat(),
            'image_data': image_data[:5000],  # Store first 5000 hex chars
            'image_size': data.get('image_size', 0),
            'rssi': data.get('rssi', 0),
            'approval_status': 'pending',  # pending, approved, rejected
            'approved_by': None,
            'approval_time': None,
            'servo_commanded': False
        }
        
        # Store detection
        face_detections.insert(0, detection_record)
        if len(face_detections) > 100:
            face_detections.pop()
        
        # Track pending approval
        pending_approvals[device_id] = detection_record
        
        print(f"[✓] Image received from {device_id}")
        print(f"    Size: {data.get('image_size')} bytes")
        print(f"    Signal: {data.get('rssi')} dBm")
        print(f"    Status: PENDING ADMIN APPROVAL")
        
        return jsonify({
            'status': 'success',
            'message': 'Image received - waiting for admin approval',
            'detection_id': detection_record['id'],
            'approval_status': 'pending'
        }), 200
        
    except Exception as e:
        print(f"[✗] Face detection error: {str(e)}")
        return jsonify({'status': 'error', 'message': str(e)}), 400

@app.route('/api/esp32/ir-sensor-update', methods=['POST'])
def esp32_ir_sensor_update():
    """
    Receives IR sensor data from ESP32 (slot occupancy updates)
    JSON Format:
    {
        "timestamp": unix_timestamp,
        "slots": {
            "S1": {"occupied": false, "ir_value": 250},
            "S2": {"occupied": true, "ir_value": 50},
            ...
        }
    }
    """
    try:
        data = request.get_json()
        
        timestamp = data.get('timestamp', datetime.now().isoformat())
        if isinstance(timestamp, (int, float)):
            timestamp = datetime.fromtimestamp(timestamp).isoformat()
        
        slots = data.get('slots', {})
        
        # Create slot status update
        status_update = {
            'timestamp': timestamp,
            'slots': slots,
            'available_count': sum(1 for slot in slots.values() if not slot.get('occupied', False))
        }
        
        # Store updates (keep last 50)
        slot_status_updates.insert(0, status_update)
        if len(slot_status_updates) > 50:
            slot_status_updates.pop()
        
        occupied_slots = [slot_name for slot_name, status in slots.items() if status.get('occupied', False)]
        
        print(f"[✓] IR sensors updated: {len(occupied_slots)} slots occupied")
        
        return jsonify({
            'status': 'success',
            'message': 'Slot status updated',
            'occupied_slots': occupied_slots,
            'available_slots': len(slots) - len(occupied_slots)
        }), 200
        
    except Exception as e:
        print(f"[✗] IR sensor error: {str(e)}")
        return jsonify({'status': 'error', 'message': str(e)}), 400

# ==================== ESP32 APPROVAL & SERVO CONTROL ====================
@app.route('/api/esp32/approval', methods=['GET', 'POST'])
def esp32_approval():
    """
    ESP32 checks if entry has been approved by admin
    GET - Check approval status
    POST - Admin can approve/reject via this endpoint too
    """
    device_id = request.args.get('device_id') or request.form.get('device_id')
    
    if not device_id:
        return jsonify({
            'status': 'error',
            'message': 'device_id required'
        }), 400
    
    if request.method == 'POST':
        # Admin approval via API
        action = request.form.get('action')  # 'approve' or 'reject'
        admin_user = session.get('user', 'admin')
        
        if device_id not in pending_approvals:
            return jsonify({
                'status': 'error',
                'message': 'Device not found in pending approvals'
            }), 404
        
        pending_approvals[device_id]['approval_status'] = 'approved' if action == 'approve' else 'rejected'
        pending_approvals[device_id]['approved_by'] = admin_user
        pending_approvals[device_id]['approval_time'] = datetime.now().isoformat()
        
        if action == 'approve':
            approved_entries.append(pending_approvals[device_id])
            print(f"[✓] Entry APPROVED by {admin_user}")
            return jsonify({
                'status': 'success',
                'message': 'Entry approved',
                'servo_action': 'open'
            }), 200
        else:
            print(f"[✗] Entry REJECTED by {admin_user}")
            return jsonify({
                'status': 'success',
                'message': 'Entry rejected',
                'servo_action': 'stay_closed'
            }), 200
    
    else:
        # ESP32 checking status
        if device_id not in pending_approvals:
            return jsonify({
                'status': 'pending',
                'approved': False,
                'servo_action': 'stay_closed',
                'message': 'No record found'
            }), 200
        
        approval_record = pending_approvals[device_id]
        is_approved = approval_record['approval_status'] == 'approved'
        
        response = {
            'status': approval_record['approval_status'],
            'approved': is_approved,
            'servo_action': 'open' if is_approved else 'stay_closed',
            'approved_by': approval_record['approved_by'],
            'approval_time': approval_record['approval_time']
        }
        
        print(f"[ESP32] {device_id} checking approval: {approval_record['approval_status'].upper()}")
        
        return jsonify(response), 200

@app.route('/api/esp32/pending-entries')
def esp32_pending_entries():
    """Get all pending entries awaiting admin approval (for admin dashboard)"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    pending = [
        {
            'id': r.get('id'),
            'device_id': r.get('device_id'),
            'timestamp': r.get('timestamp_received'),
            'image_preview': r.get('image_data', '')[:100] + '...',
            'status': r.get('approval_status'),
            'rssi': r.get('rssi')
        }
        for r in face_detections 
        if r.get('approval_status') == 'pending'
    ]
    
    return jsonify({
        'status': 'success',
        'pending_count': len(pending),
        'entries': pending
    }), 200

@app.route('/api/esp32/approve-entry/<int:entry_id>', methods=['POST'])
def approve_entry(entry_id):
    """Admin approves an entry (opens gate)"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    # Find entry
    entry = None
    for detection in face_detections:
        if detection.get('id') == entry_id:
            entry = detection
            break
    
    if not entry:
        return jsonify({'status': 'error', 'message': 'Entry not found'}), 404
    
    # Update approval status
    entry['approval_status'] = 'approved'
    entry['approved_by'] = session.get('user')
    entry['approval_time'] = datetime.now().isoformat()
    entry['servo_commanded'] = True
    
    # Add to approved entries history
    approved_entries.append(entry)
    
    device_id = entry.get('device_id')
    if device_id in pending_approvals:
        pending_approvals[device_id] = entry
    
    print(f"[✓] APPROVED by admin {session.get('user')}: {device_id}")
    
    return jsonify({
        'status': 'success',
        'message': f'Entry approved - Gate opening for {device_id}',
        'servo_command': 'OPEN'
    }), 200

@app.route('/api/esp32/reject-entry/<int:entry_id>', methods=['POST'])
def reject_entry(entry_id):
    """Admin rejects an entry (keeps gate closed)"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    # Find entry
    entry = None
    for detection in face_detections:
        if detection.get('id') == entry_id:
            entry = detection
            break
    
    if not entry:
        return jsonify({'status': 'error', 'message': 'Entry not found'}), 404
    
    # Update rejection status
    entry['approval_status'] = 'rejected'
    entry['approved_by'] = session.get('user')
    entry['approval_time'] = datetime.now().isoformat()
    
    device_id = entry.get('device_id')
    if device_id in pending_approvals:
        pending_approvals[device_id] = entry
    
    print(f"[✗] REJECTED by admin {session.get('user')}: {device_id}")
    
    return jsonify({
        'status': 'success',
        'message': f'Entry rejected - Gate remains closed for {device_id}',
        'servo_command': 'STAY_CLOSED'
    }), 200

@app.route('/api/esp32/clear-all-entries', methods=['POST'])
def clear_all_entries():
    """Admin clears/rejects all pending entries at once"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    admin_user = session.get('user')
    cleared_count = 0
    
    # Reject all pending entries
    for detection in face_detections:
        if detection.get('approval_status') == 'pending':
            detection['approval_status'] = 'rejected'
            detection['approved_by'] = admin_user
            detection['approval_time'] = datetime.now().isoformat()
            cleared_count += 1
            
            device_id = detection.get('device_id', 'Unknown')
            if device_id in pending_approvals:
                pending_approvals[device_id] = detection
    
    print(f"[🗑️] CLEARED {cleared_count} pending entries by admin {admin_user}")
    
    return jsonify({
        'status': 'success',
        'message': f'{cleared_count} pending entries rejected and cleared',
        'cleared_count': cleared_count
    }), 200

# ==================== ADMIN MANAGEMENT ENDPOINTS ====================

@app.route('/admin/view-bookings')
def admin_view_bookings():
    """View all parking bookings"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    conn = get_db_connection()
    bookings = []
    
    if conn:
        try:
            with conn.cursor() as cursor:
                cursor.execute("SELECT id, vehicle_number, slot_id as slot, created_at as booking_time, status FROM bookings ORDER BY created_at DESC LIMIT 100")
                bookings = cursor.fetchall()
            conn.close()
        except Exception as e:
            print(f"Database error: {e}")
            bookings = []
    
    return render_template("admin_bookings.html", bookings=bookings, username=session['user'])

@app.route('/admin/manage-users')
def admin_manage_users():
    """Manage system users"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    users_list = [
        {'username': user, 'email': data['email'], 'phone': data['phone']}
        for user, data in registered_users.items()
    ]
    
    return render_template("admin_users.html", users=users_list, username=session['user'])

@app.route('/admin/manage-slots')
def admin_manage_slots():
    """Manage parking slots"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    # Generate demo slots (since slots table doesn't exist)
    slots = [
        {'slot_number': i, 'status': 'available' if i % 2 == 1 else 'occupied'}
        for i in range(1, 6)
    ]
    
    return render_template("admin_slots.html", slots=slots, username=session['user'])

@app.route('/admin/view-reports')
def admin_view_reports():
    """Generate and view system reports"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    stats = {
        'total_bookings': 0,
        'total_users': 0,
        'pending_entries': len([e for e in face_detections if e.get('approval_status') == 'pending']),
        'approved_today': len([e for e in face_detections if e.get('approval_status') == 'approved']),
        'rejected_today': len([e for e in face_detections if e.get('approval_status') == 'rejected'])
    }
    
    conn = get_db_connection()
    if conn:
        try:
            with conn.cursor() as cursor:
                # Count bookings
                cursor.execute("SELECT COUNT(*) as total FROM bookings")
                result = cursor.fetchone()
                stats['total_bookings'] = result['total']
                
                # Count users
                cursor.execute("SELECT COUNT(*) as total FROM users")
                result = cursor.fetchone()
                stats['total_users'] = result['total']
            conn.close()
        except Exception as e:
            print(f"Database error: {e}")
    
    return render_template("admin_reports.html", stats=stats, username=session['user'])

@app.route('/admin/settings')
def admin_settings():
    """Admin settings page"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    return render_template("admin_settings.html", username=session['user'])

@app.route('/admin/help')
def admin_help():
    """Help & support page"""
    if 'user' not in session or session.get('role') != 'admin':
        return redirect('/admin-login')
    
    help_content = {
        'features': [
            'IoT Monitoring: Monitor ESP32-CAM real-time feeds and IR sensors',
            'View All Bookings: See all parking reservations',
            'Manage Users: Add, edit, or remove system users',
            'Manage Slots: Configure parking slot availability',
            'View Reports: Generate system analytics',
            'Settings: Configure system preferences'
        ],
        'contact': 'support@parkingsystem.com',
        'phone': '+1-800-PARKING'
    }
    
    return render_template("admin_help.html", help=help_content, username=session['user'])

# ==================== ADMIN API ENDPOINTS ====================
@app.route('/api/admin/face-detection-logs')
def admin_face_detection_logs():
    """Fetch face detection logs for admin"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    return jsonify({
        'status': 'success',
        'total_images': len(face_detections),
        'latest_images': face_detections[:20]  # Return last 20
    })

@app.route('/api/admin/iot-status')
def admin_iot_status():
    """Get real-time IoT status"""
    if 'user' not in session or session.get('role') != 'admin':
        return jsonify({'status': 'unauthorized'}), 403
    
    latest_slots = slot_status_updates[0] if slot_status_updates else {}
    latest_image = face_detections[0] if face_detections else {}
    
    return jsonify({
        'status': 'success',
        'camera': {
            'images_received': len(face_detections),
            'latest_image_time': latest_image.get('timestamp', 'Never'),
            'latest_image': latest_image.get('image_base64', '')[:100] + '...' if latest_image.get('image_base64') else 'None'
        },
        'sensors': {
            'updates_received': len(slot_status_updates),
            'latest_update_time': latest_slots.get('timestamp', 'Never'),
            'latest_slots': latest_slots.get('slots', {})
        }
    })

# ==================== ERROR HANDLING ====================
@app.errorhandler(404)
def not_found(error):
    return render_template("login.html", error="Page not found"), 404

@app.errorhandler(500)
def server_error(error):
    return render_template("login.html", error="Server error"), 500

# ==================== MAIN ====================
if __name__ == "__main__":
    print("\n" + "="*80)
    print("SMART PARKING SYSTEM - FLASK BACKEND")
    print("="*80)
    print(f"Starting Flask server on 0.0.0.0:5000")
    print(f"ESP32-CAM endpoint: http://10.11.91.109:5000/api/esp32/face-detection")
    print(f"Web interface: http://localhost:5000")
    print("="*80 + "\n")
    
    app.run(host='0.0.0.0', port=5000, debug=False, use_reloader=False)
