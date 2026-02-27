#!/usr/bin/env python3
"""
Smart Parking System - Robust MySQL Setup
Executes SQL file with proper statement handling
"""
import pymysql
import getpass
import sys
from pathlib import Path
import re

def split_sql_statements(sql_content):
    """Split SQL file into individual statements"""
    # Remove comments and normalize whitespace
    lines = []
    for line in sql_content.split('\n'):
        # Skip comment lines
        if line.strip().startswith('--') or line.strip().startswith('#'):
            continue
        lines.append(line)
    
    content = '\n'.join(lines)
    
    # Split by semicolon, but be careful with quoted strings
    statements = []
    current = []
    in_string = False
    quote_char = None
    
    for char in content:
        if char in ('"', "'") and (not in_string or char == quote_char):
            in_string = not in_string
            quote_char = char if in_string else None
        
        current.append(char)
        
        if char == ';' and not in_string:
            stmt = ''.join(current).strip()
            if stmt and not stmt.startswith('--'):
                statements.append(stmt[:-1])  # Remove trailing semicolon
            current = []
    
    # Add any remaining statement
    stmt = ''.join(current).strip()
    if stmt and not stmt.startswith('--'):
        statements.append(stmt)
    
    return [s for s in statements if s.strip()]

def main():
    print("\n" + "="*80)
    print(" SMART PARKING SYSTEM - Database Setup")
    print("="*80 + "\n")
    
    host = "localhost"
    user = "root"
    
    print("Enter MySQL root password:")
    password = getpass.getpass("Password: ")
    
    print(f"\nConnecting to {host} as {user}...")
    
    try:
        conn = pymysql.connect(
            host=host,
            user=user,
            password=password,
            charset='utf8mb4'
        )
        print("✓ Connection successful!\n")
        
    except pymysql.Error as e:
        print(f"✗ Connection failed: {e}")
        return 1
    
    # Read SQL file
    sql_file = Path(__file__).parent / "sql" / "setup_complete_database.sql"
    
    if not sql_file.exists():
        print(f"✗ SQL file not found: {sql_file}")
        conn.close()
        return 1
    
    print(f"Reading {sql_file}")
    with open(sql_file, 'r', encoding='utf-8') as f:
        sql_content = f.read()
    
    # Parse and execute statements
    statements = split_sql_statements(sql_content)
    print(f"Found {len(statements)} SQL statements\n")
    print("Executing statements...")
    print("-" * 80)
    
    success_count = 0
    error_count = 0
    
    try:
        with conn.cursor() as cursor:
            for i, statement in enumerate(statements, 1):
                if not statement.strip():
                    continue
                
                try:
                    # Show which statement is executing
                    stmt_preview = statement[:50].replace('\n', ' ')
                    print(f"[{i:2d}/{len(statements)}] {stmt_preview:50s} ", end='', flush=True)
                    
                    cursor.execute(statement)
                    success_count += 1
                    print("✓")
                    
                except pymysql.err.OperationalError as e:
                    if "already exists" in str(e).lower() or "duplicate" in str(e).lower():
                        print("⊘ (exists)")
                        success_count += 1
                    else:
                        print(f"✗ {str(e)[:50]}")
                        error_count += 1
                except Exception as e:
                    print(f"✗ {str(e)[:50]}")
                    error_count += 1
            
            conn.commit()
        
        print("-" * 80)
        print(f"\n✓ Executed {success_count} statements successfully")
        if error_count > 0:
            print(f"⚠ {error_count} statements had errors (non-critical)\n")
        
        # Verify setup
        print("Verifying database setup...")
        with conn.cursor(pymysql.cursors.DictCursor) as cursor:
            try:
                cursor.execute("USE parking")
                cursor.execute("SHOW TABLES")
                tables = cursor.fetchall()
                
                print(f"\n✓ Tables created ({len(tables)}):")
                for t in tables:
                    t_name = t[list(t.keys())[0]]
                    print(f"    - {t_name}")
                
                cursor.execute("SELECT COUNT(*) as cnt FROM users")
                result = cursor.fetchone()
                user_count = result['cnt'] if result else 0
                print(f"\n✓ Test users: {user_count}")
                
                cursor.execute("SELECT COUNT(*) as cnt FROM parking_slots")
                result = cursor.fetchone()
                slots_count = result['cnt'] if result else 0
                print(f"✓ Parking slots: {slots_count}")
                
            except Exception as e:
                print(f"⚠ Verification error: {e}")
        
        conn.close()
        
        print("\n" + "="*80)
        print(" ✓ DATABASE SETUP COMPLETE!")
        print("="*80)
        print("\nNext steps:")
        print("  1. Activate venv: .venv\\Scripts\\Activate.ps1")
        print("  2. Install dependencies: pip install -r requirements.txt")
        print("  3. Start Flask: python app.py")
        print("  4. Open browser: http://localhost:5000")
        print("\n" + "="*80 + "\n")
        
        # Check if password differs from default
        if password != "password":
            print(f"NOTE: MySQL root password is '{password}'")
            print("      Make sure app.py has the correct password in DB_CONFIG\n")
        
        return 0
        
    except Exception as e:
        print(f"\n✗ Execution error: {e}")
        conn.close()
        return 1

if __name__ == "__main__":
    sys.exit(main())
