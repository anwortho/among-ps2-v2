#ifndef NET_H
#define NET_H

#include <stdint.h>
#include "game.h"

typedef enum {
    PKT_POS       = 1,
    PKT_JOIN      = 2,
    PKT_JOIN_ACK  = 3,
    PKT_START     = 4,
    PKT_KILL      = 5,
    PKT_REPORT    = 6,
    PKT_VOTE      = 7,
    PKT_SABOTAGE  = 8,
    PKT_FIX_SAB   = 9,
    PKT_TASK_DONE = 10,
    PKT_LEAVE     = 11
} PacketType;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t player_id;
    uint8_t color_id;
    uint8_t flags; /* bit0: alive, bit1: in_vent, bit2: moving, bit3: facing_left */
    float x;
    float y;
} UdpPosPacket;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t actor_id;
    int8_t target_id;
    uint8_t value;
} TcpEventPacket;

/* USB AOA framing protocol matching OEA Android bridge (0x4F43 "OC") */
#define AOA_MAGIC           0x4F43u
#define AOA_CMD_CONNECT_TCP 0x01u
#define AOA_CMD_CONNECT_UDP 0x02u
#define AOA_CMD_DATA        0x03u
#define AOA_CMD_CLOSE       0x04u
#define AOA_CMD_PING        0x05u
#define AOA_CMD_CONNECT_OK  0x81u
#define AOA_CMD_CONNECT_ERR 0x82u

int net_init(int mode, const char *server_ip, int tcp_port, int udp_port);
void net_shutdown(void);
int net_is_connected(void);
int net_get_mode(void);
const char *net_mode_label(int mode);
void net_send_pos(const Player *p);
void net_send_event(uint8_t type, uint8_t actor_id, int8_t target_id, uint8_t value);
void net_poll(GameState *gs);

#endif
