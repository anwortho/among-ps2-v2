#!/usr/bin/env python3
"""
Upgraded Zero-Dependency Relay & Slot Server for Among PS2 v2.
Works on Termux (Android), Linux VPS, Windows, macOS, or via playit.gg / cloudflared.
TCP 22024: Reliable game events (4-byte TcpEventPacket)
UDP 22025: Fast player positions (12-byte UdpPosPacket)
"""
import signal
import socket
import struct
import sys
import threading

TCP_PORT = 22024
UDP_PORT = 22025
HOST = "0.0.0.0"
MAX_PLAYERS = 8

PKT_JOIN = 2
PKT_JOIN_ACK = 3
PKT_LEAVE = 11

clients_lock = threading.Lock()
clients_tcp = {}  # sock -> slot_id (0..MAX_PLAYERS-1)
udp_lock = threading.Lock()
udp_peers = set()
running = True


def handle_sigint(sig, frame):
    global running
    running = False
    print("\n[Server] Shutting down...")
    sys.exit(0)


def alloc_slot():
    used = set(clients_tcp.values())
    for i in range(MAX_PLAYERS):
        if i not in used:
            return i
    return -1


def broadcast_tcp(data: bytes, sender_sock=None):
    with clients_lock:
        dead = []
        for c in list(clients_tcp.keys()):
            if c is sender_sock:
                continue
            try:
                c.sendall(data)
            except OSError:
                dead.append(c)
        for d in dead:
            clients_tcp.pop(d, None)
            try:
                d.close()
            except OSError:
                pass


def handle_tcp_client(conn: socket.socket, addr):
    with clients_lock:
        slot = alloc_slot()
        if slot < 0:
            conn.close()
            print(f"[TCP!] Rejected {addr} (server full)")
            return
        clients_tcp[conn] = slot

    print(f"[TCP+] {addr} assigned slot #{slot}")
    try:
        # Send PKT_JOIN_ACK so client learns its unique player slot
        ack = struct.pack("<BBbB", PKT_JOIN_ACK, slot, -1, slot)
        conn.sendall(ack)
    except OSError:
        pass

    buf = bytearray()
    try:
        while running:
            chunk = conn.recv(64)
            if not chunk:
                break
            buf.extend(chunk)
            while len(buf) >= 4:
                pkt = bytes(buf[:4])
                del buf[:4]
                ptype = pkt[0]
                if ptype == PKT_JOIN:
                    # Re-broadcast join with authoritative slot id
                    pkt = struct.pack("<BBbB", PKT_JOIN, slot, -1, pkt[3])
                broadcast_tcp(pkt, conn)
    except OSError:
        pass
    finally:
        with clients_lock:
            clients_tcp.pop(conn, None)
        try:
            conn.close()
        except OSError:
            pass
        broadcast_tcp(struct.pack("<BBbB", PKT_LEAVE, slot, -1, 0), None)
        print(f"[TCP-] Slot #{slot} ({addr}) disconnected")


def run_tcp_server():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, TCP_PORT))
    s.listen(16)
    print(f"[TCP] Listening on {HOST}:{TCP_PORT}")
    while running:
        try:
            conn, addr = s.accept()
            t = threading.Thread(target=handle_tcp_client, args=(conn, addr), daemon=True)
            t.start()
        except OSError:
            break


def run_udp_server():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((HOST, UDP_PORT))
    print(f"[UDP] Listening on {HOST}:{UDP_PORT}")
    while running:
        try:
            data, addr = s.recvfrom(64)
            if len(data) == 12:
                with udp_lock:
                    udp_peers.add(addr)
                    peers = list(udp_peers)
                for p in peers:
                    if p != addr:
                        try:
                            s.sendto(data, p)
                        except OSError:
                            pass
        except OSError:
            break


if __name__ == "__main__":
    signal.signal(signal.SIGINT, handle_sigint)
    print("=== Among PS2 v2 Free Relay Server (No Dependencies) ===")
    print(f"TCP Events Port: {TCP_PORT} | UDP Positions Port: {UDP_PORT}")
    threading.Thread(target=run_tcp_server, daemon=True).start()
    run_udp_server()
