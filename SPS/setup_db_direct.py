#!/usr/bin/env python3
"""
Direct MySQL file execution
"""
import subprocess
import getpass
import sys
from pathlib import Path

def main():
    print("\n" + "="*80)
    print(" SMART PARKING SYSTEM - Database Setup (Direct Execution)")
    print("="*80 + "\n")
    
    print("Enter MySQL root password:")
    password = getpass.getpass("Password: ")
    
    sql_file = r"C:\Users\mahik\OneDrive\Desktop\SPS\sql\setup_complete_database.sql"
    mysql_path = r"C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql.exe"
    
    print(f"\nExecuting SQL file: {sql_file}")
    print("-" * 80)
    
    try:
        # Use stdin to pass SQL file content to mysql
        with open(sql_file, 'r', encoding='utf-8') as f:
            sql_content = f.read()
        
        # Execute using mysql.exe with pipe
        cmd = [
            mysql_path,
            '-h', 'localhost',
            '-u', 'root',
            f'-p{password}'
        ]
        
        result = subprocess.run(
            cmd,
            input=sql_content,
            text=True,
            capture_output=True,
            timeout=30
        )
        
        if result.returncode != 0:
            print(f"✗ Error: {result.stderr}")
            return 1
        
        print(result.stdout)
        print("\n✓ Setup completed!")
        
        # Verify
        print("\nVerifying database...")
        verify_cmd = [
            mysql_path,
            '-h', 'localhost',
            '-u', 'root',
            f'-p{password}',
            '-e', 'USE parking; SHOW TABLES; SELECT COUNT(*) FROM users;'
        ]
        
        verify_result = subprocess.run(verify_cmd, capture_output=True, text=True, timeout=10)
        print(verify_result.stdout)
        
        print("\n" + "="*80)
        print(" ✓ DATABASE SETUP COMPLETE!")
        print("="*80)
        print("\nNext steps:")
        print("  1. .venv\\Scripts\\Activate.ps1")
        print("  2. pip install -r requirements.txt")
        print("  3. python app.py\n")
        
        return 0
        
    except Exception as e:
        print(f"✗ Error: {e}")
        return 1

if __name__ == "__main__":
    sys.exit(main())
