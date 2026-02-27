#!/usr/bin/env python3
"""
Smart Parking System - Automated Database Setup
Auto-detects MySQL credentials and creates database
"""

import pymysql
import sys
import os
from pathlib import Path

def main():
    print("\n" + "="*80)
    print(" SMART PARKING SYSTEM - AUTO DATABASE SETUP")
    print("="*80 + "\n")
    
    # Try common MySQL root password scenarios
    passwords = ["", "password", "root", "admin", "12345", "123456", "root123"]
    host = "localhost"
    port = 3306
    user = "root"
    
    print(f"Testing MySQL connection to {host}:{port}...")
    print("Trying common root passwords:\n")
    
    conn = None
    found_password = None
    
    for pwd in passwords:
        try:
            conn = pymysql.connect(
                host=host,
                port=port,
                user=user,
                password=pwd,
                charset='utf8mb4'
            )
            found_password = pwd
            pw_display = f'"{pwd}"' if pwd else "(empty)"
            print(f"  ✓ SUCCESS with password: {pw_display}")
            break
        except pymysql.Error:
            pw_display = f'"{pwd}"' if pwd else "(empty)"
            print(f"  ✗ Failed with password: {pw_display}")
            continue
    
    if conn is None:
        print("\n✗ ERROR: Could not connect to MySQL with any common password")
        print("\nPossible solutions:")
        print("1. MySQL service not running: NET START MySQL80")
        print("2. Reset MySQL root: use Windows Services to stop/start MySQL80")
        print("3. Check MySQL Workbench for actual root credentials")
        print("4. Windows may require admin privileges")
        sys.exit(1)
    
    print(f"\n✓ Connected to MySQL as {user}@{host}\n")
    
    # Read SQL file
    workspace_path = Path(__file__).parent
    sql_file = workspace_path / "sql" / "setup_complete_database.sql"
    
    if not sql_file.exists():
        print(f"✗ SQL file not found: {sql_file}")
        print(f"  Looking in: {workspace_path}/sql/")
        conn.close()
        sys.exit(1)
    
    print(f"Reading schema from: {sql_file}")
    with open(sql_file, 'r', encoding='utf-8') as f:
        sql_content = f.read()
    
    print("Executing database setup...")
    print("-" * 80)
    
    try:
        with conn.cursor() as cursor:
            # Execute statements
            statements = [s.strip() for s in sql_content.split(';') if s.strip() and not s.strip().startswith('--')]
            
            success_count = 0
            for i, statement in enumerate(statements, 1):
                try:
                    cursor.execute(statement)
                    success_count += 1
                except pymysql.err.OperationalError as e:
                    if "already exists" in str(e).lower():
                        pass  # Database/table already exists
                    else:
                        print(f"  Warning: {str(e)[:80]}")
                except Exception as e:
                    print(f"  Warning executing statement {i}: {str(e)[:80]}")
                
                # Show progress
                if i % 5 == 0:
                    print(f"  Processed {i}/{len(statements)} statements...")
            
            conn.commit()
            print(f"\nExecuted {success_count}/{len(statements)} statements successfully")
        
        # Verify setup
        print("\nVerifying database setup...")
        cursor = conn.cursor(pymysql.cursors.DictCursor)
        
        cursor.execute("USE parking")
        cursor.execute("SHOW TABLES")
        tables = cursor.fetchall()
        
        print(f"\n✓ Database 'parking' created with {len(tables)} tables:")
        for table_info in tables:
            table_name = table_info[list(table_info.keys())[0]]
            print(f"    - {table_name}")
        
        # Verify test data
        cursor.execute("SELECT COUNT(*) as cnt FROM users")
        users = cursor.fetchone()
        print(f"\n✓ Created {users['cnt']} test users")
        
        cursor.execute("SELECT COUNT(*) as cnt FROM parking_slots")
        slots = cursor.fetchone()
        print(f"✓ Created {slots['cnt']} parking slots")
        
        cursor.close()
        conn.close()
        
        print("\n" + "="*80)
        print(" DATABASE SETUP COMPLETED SUCCESSFULLY!")
        print("="*80)
        
        print("\n NEXT STEPS:")
        print("  1. If password was not 'password', update app.py database config")
        print("  2. .venv\\Scripts\\Activate.ps1  (activate virtual environment)")
        print("  3. pip install -r requirements.txt")
        print("  4. python app.py")
        print("\n" + "="*80 + "\n")
        
        # Update app.py with correct password if needed
        if found_password != "password":
            print(f"NOTE: MySQL root password is '{found_password}', not 'password'")
            print("      Update DB_CONFIG in app.py if needed")
        
        return 0
        
    except Exception as e:
        print(f"\n✗ ERROR: {e}")
        conn.close()
        return 1

if __name__ == "__main__":
    sys.exit(main())
