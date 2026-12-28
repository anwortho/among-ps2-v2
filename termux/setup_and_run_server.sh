#!/data/data/com.termux/files/usr/bin/bash
set -e
pkg update -y
pkg install -y python git
echo "Starting free Station Deduction PS2 relay server..."
cd "$(dirname "$0")/../server"
python server.py
