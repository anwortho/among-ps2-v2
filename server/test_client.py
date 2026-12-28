#!/usr/bin/env python3
"""Quick test client to verify the PS2 relay server works from Termux/PC."""
import socket
import struct
import time

HOST = "127.0.0.1"
TCP_PORT = 22024
UDP_PORT = 22025

udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
# UdpPosPacket: type=1, id=0, color=0, flags=1, x=320.0, y=100.0
pkt = struct.pack("<BBBBff", 1, 0, 0, 1, 320.0, 100.0)
udp.sendto(pkt, (HOST, UDP_PORT))
print("[OK] Sent UDP position packet to", HOST, UDP_PORT)

tcp = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
tcp.connect((HOST, TCP_PORT))
# TcpEventPacket: type=8 (TASK_DONE), actor=0, target=-1, value=1
evt = struct.pack("<BBbB", 8, 0, -1, 1)
tcp.sendall(evt)
print("[OK] Sent TCP event packet to", HOST, TCP_PORT)
time.sleep(0.2)
tcp.close()
udp.close()
