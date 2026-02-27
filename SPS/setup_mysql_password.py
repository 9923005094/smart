#!/usr/bin/env python3
"""
Interactive MySQL Password Setup
"""
import pymysql
import sys
import os
from pathlib import Path
import getpass

def main():
    print("\n" + "="*80)
    print(" SMART PARKING SYSTEM - MySQL Setup")
    print("="*80 + "\n")
    
    print("MySQL root password not found in common defaults.")
    print("Please provide your MySQL root password.\n")
    print("(This was set during MySQL8.0 installation)")
    print("-" * 80 + "\n")
    
    host = "localhost"
    port = 3306
    user = "root"
    
    # Get password from user
    password = getpass.getpass("Enter MySQL root password: ")
    
    print(f"\nAttempting to connect to {host}:{port} as {user}...")
    
    try:
        conn = pymysql.connect(
            host=host,
            port=port,
            user=user,
            password=password,
            charset='utf8mb4'
        )
        print("✓ Connection successful!\n")
        
        # Read and execute SQL
        workspace_path = Path(__file__).parent
        sql_file = workspace_path / "sql" / "setup_complete_database.sql"
        
        print(f"Reading schema from: {sql_file}\n")
        with open(sql_file, 'r', encoding='utf-8') as f:
            sql_content = f.read()
        
        print("Creating database and tables...")
        with conn.cursor() as cursor:
            statements = [s.strip() for s in sql_content.split(';') if s.strip() and not s.strip().startswith('--')]
            
            success = 0
            for i, stmt in enumerate(statements, 1):
                try:
                    cursor.execute(stmt)
                    success += 1
                except pymysql.err.OperationalError:
                    pass  # Skip "already exists" errors
                except Exception as e:
                    print(f"  Warning: {str(e)[:60]}")
                
                if i % 10 == 0:
                    print(f"  {i}/{len(statements)} statements processed...", end='\r')
            
            conn.commit()
            print(f"\n✓ Successfully executed {success}/{len(statements)} statements\n")
        
        # Verify
        cursor = conn.cursor(pymysql.cursors.DictCursor)
        cursor.execute("USE parking")
        cursor.execute("SHOW TABLES")
        tables = cursor.fetchall()
        
        print("✓ Database 'parking' created with tables:")
        for t in tables:
            t_name = t[list(t.keys())[0]]
            print(f"    - {t_name}")
        
        cursor.execute("SELECT COUNT(*) as cnt FROM users")
        print(f"\n✓ Test users created: {cursor.fetchone()['cnt']}")
        
        cursor.execute("SELECT COUNT(*) as cnt FROM parking_slots")
        print(f"✓ Parking slots created: {cursor.fetchone()['cnt']}")
        
        cursor.close()
        conn.close()
        
        print("\n" + "="*80)
        print(" ✓ DATABASE SETUP COMPLETE!")
        print("="*80)
        print("\nNext steps:")
        print("  1. .venv\\Scripts\\Activate.ps1")
        print("  2. pip install -r requirements.txt")
        print("  3. python app.py\n")
        print("="*80 + "\n")
        
        # Update app.py if password is custom
        if password != "password":
            print(f"⚠️  MySQL root password: '{password}'")
            print("    Update DB_CONFIG in app.py if needed\n")
        
        return 0
        
    except pymysql.Error as e:
        print(f"✗ Connection failed: {e}")
        print("\nVerify:")
        print("  - MySQL is running: NET START MySQL80")
        print("  - Password is correct")
        print("  - Run PowerShell as Administrator if access denied")
        return 1
    except Exception as e:
        print(f"✗ Error: {e}")
        return 1

if __name__ == "__main__":
    sys.exit(main())
