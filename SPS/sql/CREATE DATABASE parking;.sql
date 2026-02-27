CREATE DATABASE parking;

USE parking;

CREATE TABLE bookings (
    id INT AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(50),
    slot INT,
    booking_time TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);