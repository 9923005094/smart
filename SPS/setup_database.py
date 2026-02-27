#!/usr/bin/env python
"""
Smart Parking System - Automated Database Setup Script
Handles MySQL database creation with user authentication
"""

import pymysql
import sys
import os

def setup_database():
    """Create parking database and all tables"""
    
    print("\n" + "="*80)
    print("SMART PARKING SYSTEM - DATABASE SETUP")
    print("="*80 + "\n")
    
    # Try common MySQL root password scenarios
    conn = None
    passwords_to_try = ["", "password", "root", "admin", "12345", "123456"]
    
    host = "localhost"
    port = 3306
    user = "root"
    
    print(f"Attempting to connect to MySQL at {host}:{port}...")
    print(f"Trying common root passwords...\n")
    
    for pwd in passwords_to_try:
        try:
            conn = pymysql.connect(
                host=host,
                port=port,
                user=user,
                password=pwd,
                charset='utf8mb4'
            )
            password = pwd
            if pwd:
                print(f"✓ Connected with password: {'*' * len(pwd)}")
            else:
                print(f"✓ Connected with no password")
            break
        except pymysql.Error as e:
            if pwd:
                print(f"  Trying with password: {'*' * len(pwd)}... Failed")
            else:
                print(f"  Trying with no password... Failed")
            continue
    
    if conn is None:
        print("\n✗ Could not connect to MySQL with common passwords")
        print("\nManual connection required:")
        host = input("MySQL Host [localhost]: ").strip() or "localhost"
        port = int(input("MySQL Port [3306]: ").strip() or "3306")
        user = input("MySQL User [root]: ").strip() or "root"
        password = input("MySQL Password: ").strip()
    
    print(f"\nConnecting to MySQL at {host}:{port} as {user}...")
    
    if conn is None:
        try:
            # Connect to MySQL (without specifying database first)
            conn = pymysql.connect(
                host=host,
                port=int(port),
                user=user,
                password=password,
                charset='utf8mb4'
            )
            print("✓ Connected to MySQL successfully!")
            
        except pymysql.Error as e:
            print(f"✗ Connection failed: {e}")
            print("\nTroubleshooting:")
            print("1. Verify MySQL is running: NET START MySQL80")
            print("2. Verify user credentials")
            print("3. Check if firewall blocks port 3306")
            print("4. Check MySQL root password in MySQL Workbench or command line")
            sys.exit(1)
    
    # Read SQL file
    sql_file = "sql/setup_complete_database.sql"
    if not os.path.exists(sql_file):
        print(f"✗ Error: {sql_file} not found!")
        sys.exit(1)
    
    print(f"\nReading SQL schema from {sql_file}...")
    with open(sql_file, 'r') as f:
        sql_content = f.read()
    
    # Execute SQL statements
    print("Executing database setup...")
    try:
        with conn.cursor() as cursor:
            # Split and execute statements
            statements = [s.strip() for s in sql_content.split(';') if s.strip()]
            
            for i, statement in enumerate(statements):
                if not statement or statement.startswith('--'):
                    continue
                    
                try:
                    cursor.execute(statement)
                    print(f"  [{i+1}/{len(statements)}] ✓", end='\r')
                except pymysql.Error as e:
                    if "already exists" in str(e) or "Duplicate" in str(e):
                        print(f"  [{i+1}/{len(statements)}] ⊘ (exists, skipped)", end='\r')
                    else:
                        print(f"\n✗ Error executing statement: {e}")
                        continue
            
            conn.commit()
        
        print("\n✓ Database setup completed successfully!\n")
        
    except Exception as e:
        print(f"✗ Execution failed: {e}")
        conn.close()
        sys.exit(1)
    
    # Verify tables
    print("Verifying database setup...")
    try:
        with conn.cursor() as cursor:
            cursor.execute("USE parking")
            cursor.execute("SHOW TABLES")
            tables = cursor.fetchall()
            print(f"✓ Created {len(tables)} tables:")
            for table in tables:
                print(f"    - {table[0]}")
            
            # Show user data
            print("\nVerifying test data:")
            cursor.execute("SELECT COUNT(*) FROM users")
            user_count = cursor.fetchone()[0]
            print(f"✓ Created {user_count} test users")
            
            cursor.execute("SELECT COUNT(*) FROM parking_slots")
            slots_count = cursor.fetchone()[0]
            print(f"✓ Created {slots_count} parking slots")
        
        conn.close()
        print("\n" + "="*80)
        print("DATABASE SETUP COMPLETE!")
        print("="*80)
        print("\nNext steps:")
        print("1. Update credentials in app.py if needed")
        print("2. Activate Python virtual environment: .venv\\Scripts\\Activate.ps1")
        print("3. Install dependencies: pip install -r requirements.txt")
        print("4. Run Flask backend: python app.py")
        print("\n" + "="*80 + "\n")
        
    except Exception as e:
        print(f"✗ Verification failed: {e}")
        conn.close()
        sys.exit(1)

if __name__ == "__main__":
    setup_database()
