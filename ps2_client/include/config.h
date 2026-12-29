#ifndef CONFIG_H
#define CONFIG_H

#define SCREEN_WIDTH          640
#define SCREEN_HEIGHT         448

/* Station world space (compact for PS2 32 MB EE RAM & fast collision) */
#define WORLD_WIDTH           1920
#define WORLD_HEIGHT          1200

#define MAX_PLAYERS           8
#define MAX_ROOMS             14
#define MAX_WALLS             48
#define MAX_TASKS_PER_GAME    8
#define MAX_WAYPOINTS         18
#define MAX_VENTS             8
#define MAX_BODIES            8
#define MAX_EVENT_LOG         6

/* Network modes selectable from the main menu */
#define NET_MODE_OFFLINE      0   /* No internet: 1 player vs AI bots */
#define NET_MODE_LAN_ETH      1   /* LAN / Internet via PS2 Ethernet (ps2ip/SMAP) */
#define NET_MODE_USB_AOA      2   /* Online via USB AOA cable to Android phone (OEA bridge) */

/* Independent free relay server (Termux / VPS / playit.gg / cloudflared) */
#define DEFAULT_SERVER_IP     "192.168.1.100"
#define DEFAULT_TCP_PORT      22024
#define DEFAULT_UDP_PORT      22025

/* Core Among Us tuning */
#define PLAYER_RADIUS         11.0f
#define PLAYER_SPEED          3.5f
#define BOT_SPEED             2.75f
#define KILL_RANGE            72.0f
#define REPORT_RANGE          88.0f
#define TASK_RANGE            76.0f
#define VENT_RANGE            68.0f
#define EMERGENCY_RANGE       78.0f
#define KILL_COOLDOWN_SEC     14.0f
#define EMERGENCY_COOLDOWN    20.0f
#define SABOTAGE_COOLDOWN     18.0f
#define SABOTAGE_TIMER_SEC    40.0f
#define MEETING_TIMER_SEC     45.0f
#define EJECT_TIMER_SEC       3.5f

#define VISION_CREW_NORMAL    175.0f
#define VISION_CREW_LIGHTS    88.0f
#define VISION_IMPOSTOR       240.0f

#define TICK_RATE_HZ          60
#define NET_SEND_INTERVAL     5   /* ~12 Hz UDP position updates */

#endif
