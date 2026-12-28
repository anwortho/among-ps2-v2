#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include "net.h"

static int g_mode = NET_MODE_OFFLINE;
static int g_tcp_fd = -1;
static int g_udp_fd = -1;
static struct sockaddr_in g_udp_addr;
static int g_connected = 0;

/* USB AOA bridge state (matching OEA Android companion 0x4F43 protocol) */
static int g_aoa_ready = 0;

const char *net_mode_label(int mode) {
    switch (mode) {
        case NET_MODE_LAN_ETH: return "LAN / ETHERNET (PS2IP)";
        case NET_MODE_USB_AOA: return "USB AOA TO PHONE (OEA)";
        default:               return "OFFLINE (VS AI BOTS)";
    }
}

int net_get_mode(void) {
    return g_mode;
}

static int net_init_lan_eth(const char *server_ip, int tcp_port, int udp_port) {
    g_tcp_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_tcp_fd < 0) return -1;

    struct sockaddr_in tcp_addr;
    memset(&tcp_addr, 0, sizeof(tcp_addr));
    tcp_addr.sin_family = AF_INET;
    tcp_addr.sin_port = htons((uint16_t)tcp_port);
    if (inet_pton(AF_INET, server_ip, &tcp_addr.sin_addr) <= 0) {
        close(g_tcp_fd);
        g_tcp_fd = -1;
        return -1;
    }

    if (connect(g_tcp_fd, (struct sockaddr *)&tcp_addr, sizeof(tcp_addr)) < 0) {
        close(g_tcp_fd);
        g_tcp_fd = -1;
        return -1;
    }

    int flags = fcntl(g_tcp_fd, F_GETFL, 0);
    fcntl(g_tcp_fd, F_SETFL, flags | O_NONBLOCK);

    g_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_udp_fd >= 0) {
        int uflags = fcntl(g_udp_fd, F_GETFL, 0);
        fcntl(g_udp_fd, F_SETFL, uflags | O_NONBLOCK);
    }
    memset(&g_udp_addr, 0, sizeof(g_udp_addr));
    g_udp_addr.sin_family = AF_INET;
    g_udp_addr.sin_port = htons((uint16_t)udp_port);
    inet_pton(AF_INET, server_ip, &g_udp_addr.sin_addr);

    g_connected = 1;
    return 0;
}

/*
 * USB AOA transport stub ready to bind to usb_aoa.irx SIF RPC:
 * Uses exact 8-byte header matching OEA BridgeProtocol.kt:
 *   [0..1] magic    = 0x4F43 ("OC") little-endian
 *   [2]    cmd      = CMD_CONNECT_TCP / CMD_CONNECT_UDP / CMD_DATA / CMD_CLOSE
 *   [3]    socketId = 0 (TCP), 1 (UDP)
 *   [4..5] length   = payload bytes (<= 1400)
 *   [6..7] flags    = 0
 */
static int aoa_encode_frame(uint8_t *out, uint8_t cmd, uint8_t sock_id, const uint8_t *payload, uint16_t len) {
    if (!out || len > 1400) return -1;
    out[0] = (uint8_t)(AOA_MAGIC & 0xFFu);
    out[1] = (uint8_t)((AOA_MAGIC >> 8) & 0xFFu);
    out[2] = cmd;
    out[3] = sock_id;
    out[4] = (uint8_t)(len & 0xFFu);
    out[5] = (uint8_t)((len >> 8) & 0xFFu);
    out[6] = 0;
    out[7] = 0;
    if (payload && len > 0) memcpy(out + 8, payload, len);
    return (int)(8 + len);
}

static int net_init_usb_aoa(const char *server_ip, int tcp_port, int udp_port) {
    (void)udp_port;
    /* Prepare exact CONNECT_TCP frame payload expected by OEA app */
    uint8_t connect_payload[64];
    uint8_t frame[128];
    size_t ip_len = strlen(server_ip);
    if (ip_len == 0 || ip_len > 60) return -1;
    connect_payload[0] = (uint8_t)(tcp_port & 0xFF);
    connect_payload[1] = (uint8_t)((tcp_port >> 8) & 0xFF);
    connect_payload[2] = (uint8_t)ip_len;
    memcpy(connect_payload + 3, server_ip, ip_len);
    (void)aoa_encode_frame(frame, AOA_CMD_CONNECT_TCP, 0, connect_payload, (uint16_t)(3 + ip_len));

    /*
     * On real PS2 with usb_aoa.irx loaded in data/irx/:
     * replace this check with your SifCallRpc TX/RX to AOA worker thread.
     * Until usb_aoa.irx is linked in Makefile, return -1 cleanly so game
     * notifies user instead of hanging or crashing.
     */
    g_aoa_ready = 0;
    return g_aoa_ready ? 0 : -1;
}

int net_init(int mode, const char *server_ip, int tcp_port, int udp_port) {
    net_shutdown();
    g_mode = mode;
    if (mode == NET_MODE_OFFLINE) return 0;
    if (mode == NET_MODE_LAN_ETH) return net_init_lan_eth(server_ip, tcp_port, udp_port);
    if (mode == NET_MODE_USB_AOA) return net_init_usb_aoa(server_ip, tcp_port, udp_port);
    return -1;
}

void net_shutdown(void) {
    if (g_tcp_fd >= 0) close(g_tcp_fd);
    if (g_udp_fd >= 0) close(g_udp_fd);
    g_tcp_fd = -1;
    g_udp_fd = -1;
    g_connected = 0;
    g_aoa_ready = 0;
}

int net_is_connected(void) {
    return g_connected;
}

void net_send_pos(const Player *p) {
    if (!g_connected || g_udp_fd < 0) return;
    UdpPosPacket pkt;
    pkt.type = PKT_POS;
    pkt.player_id = p->id;
    pkt.color_id = p->color_id;
    pkt.flags = (uint8_t)((p->alive ? 1 : 0) |
                          (p->in_vent ? 2 : 0) |
                          (p->is_moving ? 4 : 0) |
                          (p->facing < 0.0f ? 8 : 0));
    pkt.x = p->x;
    pkt.y = p->y;
    sendto(g_udp_fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&g_udp_addr, sizeof(g_udp_addr));
}

void net_send_event(uint8_t type, uint8_t actor_id, int8_t target_id, uint8_t value) {
    if (!g_connected || g_tcp_fd < 0) return;
    TcpEventPacket evt;
    evt.type = type;
    evt.actor_id = actor_id;
    evt.target_id = target_id;
    evt.value = value;
    send(g_tcp_fd, &evt, sizeof(evt), 0);
}

void net_poll(GameState *gs) {
    if (!g_connected) return;

    /* Poll UDP positions for smooth remote player rendering */
    if (g_udp_fd >= 0) {
        UdpPosPacket pos;
        for (int i = 0; i < 8; i++) {
            int r = recvfrom(g_udp_fd, &pos, sizeof(pos), 0, NULL, NULL);
            if (r != (int)sizeof(pos)) break;
            if (pos.type == PKT_POS && pos.player_id < MAX_PLAYERS && pos.player_id != gs->local_player_id) {
                Player *rp = &gs->players[pos.player_id];
                rp->active = 1;
                rp->is_bot = 0;
                rp->color_id = pos.color_id;
                rp->alive = (pos.flags & 1) ? 1 : 0;
                rp->in_vent = (pos.flags & 2) ? 1 : 0;
                rp->is_moving = (pos.flags & 4) ? 1 : 0;
                rp->facing = (pos.flags & 8) ? -1.0f : 1.0f;
                rp->x = pos.x;
                rp->y = pos.y;
                if (rp->is_moving) rp->walk_anim += 0.22f;
            }
        }
    }

    /* Poll TCP reliable events */
    if (g_tcp_fd >= 0) {
        TcpEventPacket evt;
        for (int i = 0; i < 8; i++) {
            int r = recv(g_tcp_fd, &evt, sizeof(evt), 0);
            if (r != (int)sizeof(evt)) break;
            switch (evt.type) {
                case PKT_JOIN_ACK:
                    if (evt.actor_id < MAX_PLAYERS) gs->local_player_id = evt.actor_id;
                    break;
                case PKT_START:
                    game_start_match(gs);
                    break;
                case PKT_KILL:
                    game_kill_player(gs, evt.actor_id, (uint8_t)evt.target_id);
                    break;
                case PKT_REPORT:
                    game_trigger_meeting(gs, evt.actor_id, evt.target_id);
                    break;
                case PKT_VOTE:
                    game_cast_vote(gs, evt.actor_id, evt.target_id);
                    break;
                case PKT_SABOTAGE:
                    game_trigger_sabotage(gs, evt.value);
                    break;
                case PKT_FIX_SAB:
                    game_fix_sabotage(gs);
                    break;
                case PKT_TASK_DONE:
                    if (evt.value < MAX_TASKS_PER_GAME) gs->tasks[evt.value].done = 1;
                    gs->total_tasks_done++;
                    break;
                default:
                    break;
            }
        }
    }
}
