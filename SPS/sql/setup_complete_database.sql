-- Smart Parking System Database Schema
-- Created: 2026-02-26
-- MySQL 8.0+

DROP DATABASE IF EXISTS parking;
CREATE DATABASE parking 
CHARACTER SET utf8mb4 
COLLATE utf8mb4_unicode_ci;

USE parking;

-- ================================================================
-- Table: users
-- Purpose: Store registered user accounts
-- ================================================================
CREATE TABLE users (
    id INT AUTO_INCREMENT PRIMARY KEY,
    username VARCHAR(50) UNIQUE NOT NULL,
    password VARCHAR(255) NOT NULL,
    email VARCHAR(100) UNIQUE NOT NULL,
    phone VARCHAR(20) NOT NULL,
    role ENUM('user', 'admin') DEFAULT 'user',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    INDEX idx_username (username),
    INDEX idx_email (email)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Table: parking_slots
-- Purpose: Store parking slot information
-- ================================================================
CREATE TABLE parking_slots (
    id INT AUTO_INCREMENT PRIMARY KEY,
    slot_number VARCHAR(10) UNIQUE NOT NULL,
    is_handicapped BOOLEAN DEFAULT FALSE,
    is_occupied BOOLEAN DEFAULT FALSE,
    last_updated TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    INDEX idx_slot_number (slot_number),
    INDEX idx_is_occupied (is_occupied)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Insert default parking slots
INSERT INTO parking_slots (slot_number, is_handicapped) VALUES
('S1', TRUE),
('S2', TRUE),
('S3', FALSE),
('S4', FALSE),
('S5', FALSE);

-- ================================================================
-- Table: bookings
-- Purpose: Store parking slot bookings
-- ================================================================
CREATE TABLE bookings (
    id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT,
    slot_id INT,
    booking_date DATE NOT NULL,
    start_time TIME NOT NULL,
    end_time TIME NOT NULL,
    vehicle_type VARCHAR(50),
    vehicle_number VARCHAR(50),
    vehicle_color VARCHAR(50),
    vehicle_model VARCHAR(50),
    total_amount DECIMAL(10, 2) DEFAULT 0.00,
    status ENUM('pending', 'confirmed', 'checked_in', 'checked_out', 'cancelled') DEFAULT 'pending',
    reference_number VARCHAR(50) UNIQUE,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
    FOREIGN KEY (slot_id) REFERENCES parking_slots(id) ON DELETE SET NULL,
    INDEX idx_user_id (user_id),
    INDEX idx_slot_id (slot_id),
    INDEX idx_status (status),
    INDEX idx_booking_date (booking_date)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Table: payments
-- Purpose: Store payment transactions
-- ================================================================
CREATE TABLE payments (
    id INT AUTO_INCREMENT PRIMARY KEY,
    booking_id INT NOT NULL,
    amount DECIMAL(10, 2) NOT NULL,
    payment_method VARCHAR(50),
    transaction_id VARCHAR(100) UNIQUE,
    status ENUM('pending', 'completed', 'failed', 'refunded') DEFAULT 'pending',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    FOREIGN KEY (booking_id) REFERENCES bookings(id) ON DELETE CASCADE,
    INDEX idx_booking_id (booking_id),
    INDEX idx_status (status)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Table: iot_camera_logs
-- Purpose: Store ESP32-CAM face detection events
-- ================================================================
CREATE TABLE iot_camera_logs (
    id INT AUTO_INCREMENT PRIMARY KEY,
    timestamp DATETIME NOT NULL,
    image_data LONGBLOB,  -- Base64 encoded or binary image
    image_size INT,
    face_detected BOOLEAN DEFAULT FALSE,
    confidence FLOAT,
    location VARCHAR(100) DEFAULT 'Gate Entrance',
    event_type VARCHAR(50),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_timestamp (timestamp),
    INDEX idx_face_detected (face_detected),
    INDEX idx_created_at (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Table: iot_sensor_logs
-- Purpose: Store IR sensor data (parking slot occupancy)
-- ================================================================
CREATE TABLE iot_sensor_logs (
    id INT AUTO_INCREMENT PRIMARY KEY,
    timestamp DATETIME NOT NULL,
    slot_id INT,
    sensor_reading INT,  -- Raw analog value
    is_occupied BOOLEAN,
    confidence FLOAT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (slot_id) REFERENCES parking_slots(id) ON DELETE SET NULL,
    INDEX idx_timestamp (timestamp),
    INDEX idx_slot_id (slot_id),
    INDEX idx_is_occupied (is_occupied),
    INDEX idx_created_at (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Table: audit_logs
-- Purpose: Track system activity for security auditing
-- ================================================================
CREATE TABLE audit_logs (
    id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT,
    action VARCHAR(100),
    entity_type VARCHAR(50),
    entity_id INT,
    old_value TEXT,
    new_value TEXT,
    ip_address VARCHAR(45),
    user_agent TEXT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE SET NULL,
    INDEX idx_user_id (user_id),
    INDEX idx_action (action),
    INDEX idx_created_at (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ================================================================
-- Insert default test data
-- ================================================================

-- Insert test users
INSERT INTO users (username, password, email, phone, role) VALUES
('admin', 'admin123', 'admin@parking.local', '9999999999', 'admin'),
('user123', 'password', 'user@parking.local', '1234567890', 'user'),
('demo', 'demo123', 'demo@parking.local', '9876543210', 'user');

-- ================================================================
-- Create database views for admin dashboard
-- ================================================================

-- View: Current parking availability
CREATE VIEW v_parking_availability AS
SELECT 
    ps.id,
    ps.slot_number,
    ps.is_handicapped,
    ps.is_occupied,
    ps.last_updated,
    (SELECT COUNT(*) FROM bookings b 
     WHERE b.slot_id = ps.id 
     AND DATE(b.booking_date) = CURDATE() 
     AND b.status IN ('confirmed', 'checked_in')) as today_bookings
FROM parking_slots ps;

-- View: Active bookings today
CREATE VIEW v_active_bookings AS
SELECT 
    b.id,
    b.reference_number,
    u.username,
    ps.slot_number,
    b.booking_date,
    b.start_time,
    b.end_time,
    b.vehicle_number,
    b.status,
    b.total_amount
FROM bookings b
JOIN users u ON b.user_id = u.id
JOIN parking_slots ps ON b.slot_id = ps.id
WHERE DATE(b.booking_date) = CURDATE()
ORDER BY b.start_time ASC;

-- View: Revenue report
CREATE VIEW v_revenue_summary AS
SELECT 
    DATE(b.booking_date) as booking_date,
    COUNT(*) as total_bookings,
    SUM(b.total_amount) as total_revenue,
    AVG(b.total_amount) as avg_booking_value,
    COUNT(DISTINCT b.user_id) as unique_users
FROM bookings b
WHERE b.status IN ('confirmed', 'checked_out')
GROUP BY DATE(b.booking_date)
ORDER BY booking_date DESC;

-- ================================================================
-- Create indexes for performance optimization
-- ================================================================
CREATE INDEX idx_bookings_user_date ON bookings(user_id, booking_date);
CREATE INDEX idx_bookings_slot_date ON bookings(slot_id, booking_date);
CREATE INDEX idx_iot_camera_timestamp ON iot_camera_logs(timestamp DESC);
CREATE INDEX idx_iot_sensor_timestamp ON iot_sensor_logs(timestamp DESC);

-- ================================================================
-- Display final confirmation
-- ================================================================
SELECT '✓ Database setup completed successfully!' as status;
SELECT TABLE_NAME FROM INFORMATION_SCHEMA.TABLES WHERE TABLE_SCHEMA = 'parking' ORDER BY TABLE_NAME;
