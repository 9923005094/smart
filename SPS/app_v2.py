"""
================================================================================
Smart Parking System - Flask Backend v2.0
================================================================================

Complete redesign with proper image storage and approval workflow:

ENDPOINTS:
- POST /upload-image          : ESP32 uploads JPEG image
- GET  /                      : Admin dashboard
- GET  /status/{image_id}     : ESP32 polls for approval status
- POST /approve/{image_id}    : Admin approves entry
- POST /reject/{image_id}     : Admin rejects entry
- GET  /api/images/pending    : Get pending images for dashboard
- GET  /api/images/{image_id} : Get specific image data

DATABASE:
- images table: stores image metadata and approval status

KEY FEATURES:
- Full JPEG image storage
- Unique image_id for each upload
- Single-use approvals (no repeated opens)
- Timestamp tracking
- LED status indicators
- Admin dashboard with image preview

Date: 2026-02-27
Version: 2.0
================================================================================
"""

from flask import Flask, render_template, request, jsonify, send_file
from datetime import datetime
import uuid
import os
import sqlite3
from werkzeug.utils import secure_filename
import json

# ==================== CONFIGURATION ====================
app = Flask(__name__)
app.config['MAX_CONTENT_LENGTH'] = 16 * 1024 * 1024  # 16MB max file size
UPLOAD_FOLDER = 'uploaded_images'
ALLOWED_EXTENSIONS = {'jpg', 'jpeg', 'png'}

# Create upload folder if it doesn't exist
if not os.path.exists(UPLOAD_FOLDER):
    os.makedirs(UPLOAD_FOLDER)

# ==================== DATABASE SETUP ====================
DATABASE = 'smart_parking.db'

def init_db():
    """Initialize SQLite database"""
    conn = sqlite3.connect(DATABASE)
    c = conn.cursor()
    
    # Create images table
    c.execute('''CREATE TABLE IF NOT EXISTS images (
        id TEXT PRIMARY KEY,
        filename TEXT NOT NULL,
        filepath TEXT NOT NULL,
        status TEXT DEFAULT 'pending',
        created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
        approved_at TIMESTAMP,
        approved_by TEXT,
        device_id TEXT,
        rssi INTEGER
    )''')
    
    conn.commit()
    conn.close()

def get_db():
    """Get database connection"""
    conn = sqlite3.connect(DATABASE)
    conn.row_factory = sqlite3.Row
    return conn

# ==================== HELPER FUNCTIONS ====================
def allowed_file(filename):
    """Check if file extension is allowed"""
    return '.' in filename and filename.rsplit('.', 1)[1].lower() in ALLOWED_EXTENSIONS

def generate_image_id():
    """Generate unique image ID"""
    return str(uuid.uuid4())[:12]

def get_image_record(image_id):
    """Get image record from database"""
    conn = get_db()
    c = conn.cursor()
    c.execute('SELECT * FROM images WHERE id = ?', (image_id,))
    record = c.fetchone()
    conn.close()
    return dict(record) if record else None

def update_image_status(image_id, status, approved_by=None):
    """Update image approval status"""
    conn = get_db()
    c = conn.cursor()
    
    if status == 'approved':
        c.execute('''UPDATE images 
                     SET status = ?, approved_at = ?, approved_by = ?
                     WHERE id = ?''',
                  (status, datetime.now(), approved_by, image_id))
    else:
        c.execute('UPDATE images SET status = ? WHERE id = ?',
                  (status, image_id))
    
    conn.commit()
    conn.close()

# ==================== FLASK ROUTES ====================

@app.route('/')
def dashboard():
    """Admin dashboard - shows pending images"""
    return render_template('dashboard_v2.html')

@app.route('/upload-image', methods=['POST'])
def upload_image():
    """
    ESP32-CAM uploads JPEG image
    
    Request:
    - POST /upload-image
    - Form: image (file)
    - Optional: device_id, rssi
    
    Response:
    - JSON: { image_id: "xxx", status: "pending" }
    """
    
    try:
        # Check if file is in request
        if 'image' not in request.files:
            return jsonify({'error': 'No image file provided'}), 400
        
        file = request.files['image']
        
        if file.filename == '':
            return jsonify({'error': 'No file selected'}), 400
        
        if not allowed_file(file.filename):
            return jsonify({'error': 'Invalid file type'}), 400
        
        # Generate unique ID and filename
        image_id = generate_image_id()
        ext = os.path.splitext(file.filename)[1]
        filename = f"{image_id}{ext}"
        filepath = os.path.join(UPLOAD_FOLDER, filename)
        
        # Save file
        file.save(filepath)
        
        # Get additional data
        device_id = request.form.get('device_id', 'UNKNOWN')
        rssi = request.form.get('rssi', 0)
        
        # Store in database
        conn = get_db()
        c = conn.cursor()
        c.execute('''INSERT INTO images 
                     (id, filename, filepath, status, device_id, rssi)
                     VALUES (?, ?, ?, ?, ?, ?)''',
                  (image_id, filename, filepath, 'pending', device_id, rssi))
        conn.commit()
        conn.close()
        
        print(f"[UPLOAD] Image {image_id} uploaded successfully")
        
        # Return image_id to ESP32
        return jsonify({
            'image_id': image_id,
            'status': 'pending'
        }), 201
    
    except Exception as e:
        print(f"[ERROR] Upload failed: {str(e)}")
        return jsonify({'error': str(e)}), 500

@app.route('/status/<image_id>', methods=['GET'])
def get_status(image_id):
    """
    ESP32 polls for image approval status
    
    Request:
    - GET /status/{image_id}
    
    Response:
    - JSON: { status: "pending|approved|rejected", servo_action: "open|stay_closed" }
    """
    
    record = get_image_record(image_id)
    
    if not record:
        return jsonify({'error': 'Image not found'}), 404
    
    status = record['status']
    
    # Determine servo action
    servo_action = 'open' if status == 'approved' else 'stay_closed'
    
    print(f"[STATUS] Image {image_id}: {status}")
    
    return jsonify({
        'status': status,
        'servo_action': servo_action,
        'approved_by': record['approved_by'],
        'approved_at': record['approved_at']
    }), 200

@app.route('/approve/<image_id>', methods=['POST'])
def approve_image(image_id):
    """
    Admin approves image entry
    First check: is status still "pending"?
    If yes: mark as approved, return success
    If no: return error (already processed)
    
    This prevents multiple approvals
    """
    
    record = get_image_record(image_id)
    
    if not record:
        return jsonify({'error': 'Image not found'}), 404
    
    # Check if already processed
    if record['status'] != 'pending':
        return jsonify({
            'error': f"Image already {record['status']}",
            'status': record['status']
        }), 400
    
    # Mark as approved
    admin_user = request.form.get('admin', 'admin')
    update_image_status(image_id, 'approved', admin_user)
    
    print(f"[APPROVE] Image {image_id} approved by {admin_user}")
    
    return jsonify({
        'status': 'approved',
        'servo_action': 'open',
        'message': 'Image approved - gate opening'
    }), 200

@app.route('/reject/<image_id>', methods=['POST'])
def reject_image(image_id):
    """
    Admin rejects image entry
    First check: is status still "pending"?
    If yes: mark as rejected, return success
    If no: return error (already processed)
    
    This prevents multiple rejections
    """
    
    record = get_image_record(image_id)
    
    if not record:
        return jsonify({'error': 'Image not found'}), 404
    
    # Check if already processed
    if record['status'] != 'pending':
        return jsonify({
            'error': f"Image already {record['status']}",
            'status': record['status']
        }), 400
    
    # Mark as rejected
    admin_user = request.form.get('admin', 'admin')
    update_image_status(image_id, 'rejected', admin_user)
    
    print(f"[REJECT] Image {image_id} rejected by {admin_user}")
    
    return jsonify({
        'status': 'rejected',
        'servo_action': 'stay_closed',
        'message': 'Image rejected - gate stays closed'
    }), 200

@app.route('/api/images/pending', methods=['GET'])
def get_pending_images():
    """
    Get list of pending images for dashboard
    
    Response:
    - JSON: {pending_count: N, images: [{id, device_id, created_at, ...}]}
    """
    
    conn = get_db()
    c = conn.cursor()
    
    # Get pending images, newest first
    c.execute('''SELECT id, device_id, created_at, rssi, status 
                 FROM images 
                 WHERE status = 'pending'
                 ORDER BY created_at DESC
                 LIMIT 10''')
    
    records = c.fetchall()
    conn.close()
    
    images = [dict(r) for r in records]
    
    return jsonify({
        'pending_count': len(images),
        'images': images
    }), 200

@app.route('/api/images/<image_id>/raw', methods=['GET'])
def get_image_raw(image_id):
    """
    Get raw image file for display
    
    Return: JPEG image file
    """
    
    record = get_image_record(image_id)
    
    if not record:
        return jsonify({'error': 'Image not found'}), 404
    
    filepath = record['filepath']
    
    if not os.path.exists(filepath):
        return jsonify({'error': 'Image file not found'}), 404
    
    return send_file(filepath, mimetype='image/jpeg')

# ==================== ERROR HANDLERS ====================
@app.errorhandler(404)
def not_found(error):
    return jsonify({'error': 'Not found'}), 404

@app.errorhandler(500)
def server_error(error):
    return jsonify({'error': 'Server error'}), 500

# ==================== STARTUP ====================
if __name__ == '__main__':
    print("\n" + "="*60)
    print("  Smart Parking System - Flask Backend v2.0")
    print("="*60 + "\n")
    
    # Initialize database
    init_db()
    print("[DB] Database initialized\n")
    
    # Start Flask
    print("[START] Flask server starting on 0.0.0.0:5000")
    print("[ADMIN] Open http://localhost:5000 in your browser\n")
    
    app.run(host='0.0.0.0', port=5000, debug=False, use_reloader=False)
