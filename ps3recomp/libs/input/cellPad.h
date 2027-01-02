/*
 * ps3recomp - cellPad HLE
 *
 * Gamepad input: initialization, reading button/analog state.
 * Backend: XInput on Windows, SDL2 GameController elsewhere.
 */

#ifndef PS3RECOMP_CELL_PAD_H
#define PS3RECOMP_CELL_PAD_H

#include "ps3emu/ps3types.h"
#include "ps3emu/error_codes.h"
#include "pad_ps.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Constants
 * -----------------------------------------------------------------------*/

#define CELL_PAD_MAX_PORT_NUM       7
#define CELL_PAD_MAX_CODES          64
/* The pad table has 127 entries (libio, RPCS3 pad_types.h); only the first
 * CELL_PAD_MAX_PORT_NUM are reported in CellPadInfo arrays. */
#define CELL_MAX_PADS               127

/* Button bitmask constants (digital buttons, in button[2] low word) */
#define CELL_PAD_CTRL_SELECT        (1 << 0)
#define CELL_PAD_CTRL_L3            (1 << 1)
#define CELL_PAD_CTRL_R3            (1 << 2)
#define CELL_PAD_CTRL_START         (1 << 3)
#define CELL_PAD_CTRL_UP            (1 << 4)
#define CELL_PAD_CTRL_RIGHT         (1 << 5)
#define CELL_PAD_CTRL_DOWN          (1 << 6)
#define CELL_PAD_CTRL_LEFT          (1 << 7)
#define CELL_PAD_CTRL_L2            (1 << 8)
#define CELL_PAD_CTRL_R2            (1 << 9)
#define CELL_PAD_CTRL_L1            (1 << 10)
#define CELL_PAD_CTRL_R1            (1 << 11)
#define CELL_PAD_CTRL_TRIANGLE      (1 << 12)
#define CELL_PAD_CTRL_CIRCLE        (1 << 13)
#define CELL_PAD_CTRL_CROSS         (1 << 14)
#define CELL_PAD_CTRL_SQUARE        (1 << 15)

/* PS button (in button[3] high byte) */
#define CELL_PAD_CTRL_PS            (1 << 0)

/* Port setting flags */
#define CELL_PAD_SETTING_PRESS_ON       (1 << 1)
#define CELL_PAD_SETTING_SENSOR_ON      (1 << 2)
#define CELL_PAD_SETTING_PRESS_OFF      0
#define CELL_PAD_SETTING_SENSOR_OFF     0

/* Port status flags */
#define CELL_PAD_STATUS_DISCONNECTED    0
#define CELL_PAD_STATUS_CONNECTED       1
#define CELL_PAD_STATUS_ASSIGN_CHANGES  2

/* Device type */
#define CELL_PAD_DEV_TYPE_STANDARD      0
#define CELL_PAD_DEV_TYPE_BD_REMOCON    4
#define CELL_PAD_DEV_TYPE_LDD           5

/* Device capability flags */
#define CELL_PAD_CAPABILITY_PS3_CONFORMITY  (1 << 0)
#define CELL_PAD_CAPABILITY_PRESS_MODE      (1 << 1)
#define CELL_PAD_CAPABILITY_SENSOR_MODE     (1 << 2)
#define CELL_PAD_CAPABILITY_HP_ANALOG_STICK (1 << 3)
#define CELL_PAD_CAPABILITY_ACTUATOR        (1 << 4)

/* Standard data lengths */
#define CELL_PAD_LEN_NO_CHANGE          0
#define CELL_PAD_LEN_CHANGE_DEFAULT     8
#define CELL_PAD_LEN_CHANGE_PRESS_ON    24
#define CELL_PAD_LEN_CHANGE_SENSOR_ON   28

/* Pressure-sensitive button offsets in button[] array */
#define CELL_PAD_BTN_OFFSET_DIGITAL1    2
#define CELL_PAD_BTN_OFFSET_DIGITAL2    3
#define CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X  4
#define CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y  5
#define CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X   6
#define CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y   7
#define CELL_PAD_BTN_OFFSET_PRESS_RIGHT     8
#define CELL_PAD_BTN_OFFSET_PRESS_LEFT      9
#define CELL_PAD_BTN_OFFSET_PRESS_UP        10
#define CELL_PAD_BTN_OFFSET_PRESS_DOWN      11
#define CELL_PAD_BTN_OFFSET_PRESS_TRIANGLE  12
#define CELL_PAD_BTN_OFFSET_PRESS_CIRCLE    13
#define CELL_PAD_BTN_OFFSET_PRESS_CROSS     14
#define CELL_PAD_BTN_OFFSET_PRESS_SQUARE    15
#define CELL_PAD_BTN_OFFSET_PRESS_L1        16
#define CELL_PAD_BTN_OFFSET_PRESS_R1        17
#define CELL_PAD_BTN_OFFSET_PRESS_L2        18
#define CELL_PAD_BTN_OFFSET_PRESS_R2        19
#define CELL_PAD_BTN_OFFSET_SENSOR_X        20
#define CELL_PAD_BTN_OFFSET_SENSOR_Y        21
#define CELL_PAD_BTN_OFFSET_SENSOR_Z        22
#define CELL_PAD_BTN_OFFSET_SENSOR_G        23

/* Actuator (rumble) parameters */
#define CELL_PAD_ACTUATOR_MAX           2
#define CELL_PAD_ACTUATOR_PARAM_SMALL   0
#define CELL_PAD_ACTUATOR_PARAM_LARGE   1

/* ---------------------------------------------------------------------------
 * Structures
 * -----------------------------------------------------------------------*/

/*
 * CellPadData -- returned by cellPadGetData.
 *
 * Layout of the button[] array (each element is u16):
 *   [0] = data length (number of valid entries following)
 *   [1] = reserved
 *   [2] = digital buttons bitmask (CELL_PAD_CTRL_*)
 *   [3] = digital buttons bitmask continued (PS button, etc.)
 *   [4] = right analog stick X (0-255, center=128)
 *   [5] = right analog stick Y (0-255, center=128)
 *   [6] = left  analog stick X (0-255, center=128)
 *   [7] = left  analog stick Y (0-255, center=128)
 *   [8..19] = pressure-sensitive button values (0-255 each)
 *   [20..23] = sensor data (accel X, Y, Z, gyro)
 */
typedef struct CellPadData {
    s32 len;                          /* number of valid button entries */
    u16 button[CELL_PAD_MAX_CODES];   /* button/analog/sensor data */
} CellPadData;

/* Per-port info returned by cellPadGetInfo2 */
typedef struct CellPadInfo2 {
    u32 max_connect;
    u32 now_connect;
    u32 system_info;
    u32 port_status[CELL_PAD_MAX_PORT_NUM];
    u32 port_setting[CELL_PAD_MAX_PORT_NUM];
    u32 device_capability[CELL_PAD_MAX_PORT_NUM];
    u32 device_type[CELL_PAD_MAX_PORT_NUM];
} CellPadInfo2;

/* Peripheral-class view of the ports (cellPadPeriphGetInfo). Extends the
 * CellPadInfo2 field set with the peripheral class (guitar/drums/DJ/...);
 * a normal DUALSHOCK reports pclass_type STANDARD with no profile bits.
 * Layout must match SDK cell/pad/pad_codes.h -- all u32. */
typedef struct CellPadPeriphInfo {
    u32 max_connect;
    u32 now_connect;
    u32 system_info;
    u32 port_status[CELL_PAD_MAX_PORT_NUM];
    u32 port_setting[CELL_PAD_MAX_PORT_NUM];
    u32 device_capability[CELL_PAD_MAX_PORT_NUM];
    u32 device_type[CELL_PAD_MAX_PORT_NUM];
    u32 pclass_type[CELL_PAD_MAX_PORT_NUM];
    u32 pclass_profile[CELL_PAD_MAX_PORT_NUM];
} CellPadPeriphInfo;

/* Peripheral class types (SDK pad_codes.h) */
#define CELL_PAD_PCLASS_TYPE_STANDARD   0

/* Capability info for a specific port */
typedef struct CellPadCapabilityInfo {
    u32 info[CELL_PAD_MAX_CODES];
} CellPadCapabilityInfo;

/* Actuator (vibration) parameter */
typedef struct CellPadActParam {
    u8 motor[CELL_PAD_ACTUATOR_MAX];
} CellPadActParam;

/* ---------------------------------------------------------------------------
 * Functions
 * -----------------------------------------------------------------------*/

/* NID: 0x1CF98800 */
s32 cellPadInit(u32 max_connect);

/* NID: 0x4D9B75D5 */
s32 cellPadEnd(void);

/* NID: 0x8B72CBA1 */
s32 cellPadGetData(u32 port_no, CellPadData* data);

/* NID: 0x8B8013DA */
s32 cellPadGetInfo2(CellPadInfo2* info);
s32 cellPadPeriphGetInfo(CellPadPeriphInfo* info);

/* NID: 0xA703A51D */
s32 cellPadSetPortSetting(u32 port_no, u32 port_setting);
s32 cellPadInfoPressMode(u32 port_no);
s32 cellPadSetPressMode(u32 port_no, u32 mode);
s32 cellPadInfoSensorMode(u32 port_no);
s32 cellPadSetSensorMode(u32 port_no, u32 mode);

/* NID: 0x578E3C98 */
s32 cellPadGetCapabilityInfo(u32 port_no, CellPadCapabilityInfo* info);

/* NID: 0xBE5C3E81 */
s32 cellPadSetActDirect(u32 port_no, CellPadActParam* param);

/* NID: 0x3733EA3C */
s32 cellPadClearBuf(u32 port_no);

/* Internal: call once per frame to update pad state from host input */
void cellPad_poll(void);
/* What plays a port now: 0 the keyboard or nothing, 1 an Xbox controller, 2 DualShock 4, 3 DualSense, 4 Switch Pro. */
int cellPad_port_kind(u32 port);
/* Two at one PC with one controller. on 1: from now on the keyboard with the mouse is player 1 (port 0) alone and the controllers begin at port 1; 0: port 0 has both again; -1: only asks.
 * What it is now comes back: it stays 0 without a keyboard, or when every port has a controller. cellPad_controllers: how many there are (port 0 looks connected without one, too). */
int cellPad_keyboard_player(int on);
int cellPad_controllers(void);
/* A dead controller locks nobody out. The title says with every picture whose buttons the page on top takes (a bit for each port; not for a page that lies there while the match goes on). When none of
 * these controllers is there any more, what the others press goes to that port, the keyboard's and the pointer's first, until the page is closed. stands_for: which port that is now, -1 = none. */
void cellPad_page_asks(u32 ports);
int  cellPad_stands_for(void);
/* The keyboard and mouse (input.cfg key.*, drive.*, menu.*, mouse_*): see cellPad.c. */
/* A title's own, set before the first read. driving: 0 in menus, else PAD_DRIVE_*. action: what key action a (PAD_ACT_*) is on the
 * controller now: PS3 buttons, | LS_UP..RS_RIGHT as bits 16-23, | buttons it lets go for the moment << 32; held_ms: how long the key
 * is down (a double tap plays itself), PAD_ACT_ASK = asked for a prompt. */
enum { PAD_DRIVE_CAR = 1, PAD_DRIVE_FLIES = 2, PAD_DRIVE_MOUSE_Y = 4, PAD_DRIVE_MOUSE_UP = 8 /* the view only: up, and back down to level */,
       PAD_DRIVE_RIDES = 16 /* the mouse steers something that flies, with the left stick */, PAD_DRIVE_AIMS = 32 /* through a sight: the wheel zooms */,
       PAD_DRIVE_LOOK = 64 /* the title turns the view with cellPad_mouse_look: sideways the mouse moves no right stick */,
       PAD_DRIVE_DIRECT = 128 /* the title takes the mouse with cellPad_mouse_aim: it moves no stick at all */,
       PAD_DRIVE_WATCH = 256 /* he only watches a match: the keys are s_watch_act's (cellPad.c), whatever his own map says */ };
/* What somebody can do who watches: the words of input.cfg's lines watch.<key>= and watchpad.<button>= (cellPad.c, s_watch_act). From UP on: ways of the free camera; a controller has the first two of them, its stick the others. */
enum { PAD_WATCH_NEXT, PAD_WATCH_PREV, PAD_WATCH_CAMERA, PAD_WATCH_FREE, PAD_WATCH_DIRECTOR, PAD_WATCH_MAP, PAD_WATCH_BOARD, PAD_WATCH_NAMES, PAD_WATCH_KILLS, PAD_WATCH_PLATE, PAD_WATCH_CLEAN, PAD_WATCH_KEYS, PAD_WATCH_FAST,
       PAD_WATCH_UP, PAD_WATCH_DOWN, PAD_WATCH_FORWARD, PAD_WATCH_BACK, PAD_WATCH_LEFT, PAD_WATCH_RIGHT, PAD_WATCH_SLOW, PAD_WATCH_N };
enum { PAD_ACT_GAS, PAD_ACT_REVERSE, PAD_ACT_BRAKE, PAD_ACT_TURN, PAD_ACT_TURBO, PAD_ACT_JUMP, PAD_ACT_FIRE, PAD_ACT_SIDEARM, PAD_ACT_PREV, PAD_ACT_NEXT, PAD_ACT_SPECIAL, PAD_ACT_TARGET, PAD_ACT_DETONATE, PAD_ACT_FLYUP, PAD_ACT_FLYDOWN,
       PAD_ACT_DASH /* no button: a flick of the controller (pad_more.h). The title's hook is never asked about it. */, PAD_ACT_TALK /* nor about this one: cellPad_talk_held */ };
#define PAD_ACT_ASK 0xFFFFFFFFu
/* What takes two buttons on the console, or none is there for, on one of its own. The hook is asked about the first two (its buttons); the others the program does itself, by cellPad_acts and cellPad_act_presses. */
enum { PAD_ACT_REVTURBO = PAD_ACT_TALK + 1, PAD_ACT_DROP, PAD_ACT_REARVIEW, PAD_ACT_LIGHTS, PAD_ACT_DOORS, PAD_ACT_REARFREEZE, PAD_ACT_SUPERMINE, PAD_ACT_ABSORB, PAD_ACT_MAP };
/* The actions (bit PAD_ACT_*) held on a port now, by key or by button, and how often each was pressed so far (a press shorter than a picture is not lost). Nothing in menus, on pages and in films. */
u32 cellPad_acts(u32 port);
u32 cellPad_act_presses(u32 port, int act);
/* L3 alone, on this port now: 0 = it is something else, 1 = nothing to the title: it looks back at once, 2 = a short press means something: it looks back when it is held longer. Not asked with rear_view=0 or
 * when a button has REARVIEW in input.cfg (cellPad_rear_default: 1 = neither). */
extern int (*cellPad_rear_hook)(u32 port);
int cellPad_rear_default(void);
extern int (*cellPad_driving_hook)(void);
/* input.cfg's pad.* lines count while the player drives; in menus every controller has its usual buttons. Of this port: 1 = he drives, 0 = a page is before him, a film or a scene plays. Without
 * this hook cellPad_driving_hook says it for all of them; without that one the lines always count. */
extern int (*cellPad_port_drives_hook)(u32 port);
/* Something plays that CROSS skips: a key pressed freshly while the hook says its bit is CROSS then, and nothing else until it is let go. Keyboard only. */
enum { PAD_SKIP_ENTER = 1, PAD_SKIP_ESC = 2 };
extern int (*cellPad_skip_hook)(void);
extern unsigned long long (*cellPad_action_hook)(int action, unsigned held_ms, u32 port);
/* 1 = a match is there, a paused one too: every controller stays with its player. 0: when port 0 has no controller, the next one a
 * button is pressed on takes it. Without the hook they always stay. */
extern int (*cellPad_match_hook)(void);
/* 1 = the right stick of this port turns a view now (flying, a turret): input.cfg's invert_right_y counts. In a car the stick back is
 * reverse. Without the hook it always counts. */
extern int (*cellPad_view_hook)(u32 port);
/* 1 = this port plays in the match (it has a car, or sits in somebody's). */
extern int (*cellPad_seat_hook)(u32 port);
/* The title's own last word on the left stick of this port, as it goes to the title (0 to 255, 128 = the middle, 255 = right, back): for a controller, the keys and the mouse alike. Not while a page of
 * the program has the pad. Called with every report, on whatever thread asks for it: no more than a few numbers. */
extern void (*cellPad_left_stick_hook)(u32 port, u8* x, u8* y);
/* The controller somebody played with on this port is gone. 1 = press START for him once (his match runs and can wait); the title tells him why. */
extern int (*cellPad_lost_hook)(u32 port);
/* What must not stay behind the program: its motors stand still. exit() and ps3_stop call it, a title's crash filter should. */
void cellPad_at_end(void);
/* ---- what a PlayStation pad can do that a DualShock 3 could not (pad_ps.h) ----
 * The title says with every picture of a match what a player's triggers and light bar should do; half a second without a word (a pause, a menu, a loading screen, the end) and
 * the triggers are loose and the light has the player's own colour. Any thread. All of it is nothing for other controllers and while the player's settings say so. */
enum { PAD_FEELS_LIGHT = 1, PAD_FEELS_TRIGGERS = 2 };
int  cellPad_feels(u32 port, u16* lt, u16* rt);          /* PAD_FEELS_* of the controller that plays this port now, and which PS3 buttons its two triggers are while driving (NULL: not asked) */
void cellPad_feel(u32 port, const pad_feel* f);
int  cellPad_battery(u32 port, int* cable);              /* percent, -1 = it does not say */
u32  cellPad_touch_presses(u32 port);                    /* how often the touch pad was pressed so far, with input.cfg touch_pad=map */
u32  cellPad_mic_presses(void);                          /* how often the microphone button of any DualSense went down so far, while our window was in front or not */
void cellPad_mic_light(int on);                          /* its light: 1 = the microphone is off. Never called: left alone */
void cellPad_mouse_move(int dx, int dy);                 /* raw mouse counts, from the window */
void cellPad_mouse_wheel(int delta);                     /* WM_MOUSEWHEEL's */
int  cellPad_mouse_notches(void);                        /* how far it was turned since the last call, + = away from the player: for somebody who watches, whose wheel is no key */
int  cellPad_mouse_taken(void);
int  cellPad_mouse_look(double* counts, double* way);    /* for a view the title turns itself, once a frame: how far to the right since the last call, times mouse_speed;
                                                            and how far in all directions. 0 = the mouse does something else (a controller plays, mouse_stick) */
int  cellPad_mouse_aim(double* right, double* up);       /* for a sight, a gun, a steered weapon: how far since the last call, times mouse_speed, mouse_invert_y done. 0 = the mouse is not the player's */
int  cellPad_key_for(u16 button, int driving);           /* prompts: 0 = no key */
int  cellPad_key_bound(int key);                         /* 1 = the player's key map uses this key */
int  cellPad_key_doing(const char* to, int flies);       /* the same for a line's right side: GAS, LS_LEFT, L3... */
const char* cellPad_key_name(int key);
int  cellPad_key_down(int key);                          /* a key of the keyboard, for switches in tests */
const char* cellPad_pad_name_for(u16 button, int driving);      /* the controller's button (its pad.* name) that gives a PS3 button while driving or in a menu */
int  cellPad_pad_own(void);                              /* 1 = the player's own layout: the buttons while driving are not those of the menus */
int  cellPad_pad_classic(void);                          /* 1 = some of it names PS3 buttons, not actions: it is meant for the title's classic layout */
const char* cellPad_pad_name_doing(const char* to);      /* the controller's button with this action in input.cfg, "" = none */
int  cellPad_prompt_kind(void);
/* Talking to the other players while a button is held: a key (TALK in input.cfg) or a button of a controller (talk_button). The button keeps its own job: pressed for a moment it is itself, held longer it
 * is this one, and only while cellPad_talk_on is 1. cellPad_talk_arrows 1: BACK held with an arrow means something to the title, so the title gets both and nobody talks. held: from any thread, waits for nobody. key: the key for it while driving or in a menu, 0 = none; button: its pad.* name, "" = none. */
extern volatile int cellPad_talk_on, cellPad_talk_arrows;
int  cellPad_talk_held(void);
int  cellPad_talk_key(int driving);
const char* cellPad_talk_button(void);
/* A page of the program's own takes the pad: called with each report (buttons: CELL_PAD_CTRL_* bits, left stick); while
 * it returns non-zero the title sees an idle pad; CELL_PAD_UI_BUTTONS | buttons: it sees these buttons instead, all else as it is
 * (only SELECT and the arrows may differ). */
#define CELL_PAD_UI_BUTTONS 0x10000
typedef int (*cellPad_ui_hook_fn)(u32 port, u16 buttons, u8 left_x, u8 left_y);
void cellPad_set_ui_hook(cellPad_ui_hook_fn fn);
/* Somebody who only watches a match has buttons of his own: called with each report no page took, buttons: always the usual ones for what he wants (R1 the next player ...: s_watch_act), whatever key or button of his says it; sticks: left x, y, right x, y (128 = the middle), L2, R2 (255 = all the way). Non-zero: the title sees
 * START and nothing else of it. */
typedef int (*cellPad_watch_hook_fn)(u32 port, u16 buttons, const u8 sticks[6]);
void cellPad_set_watch_hook(cellPad_watch_hook_fn fn);
extern volatile int cellPad_keys_off;      /* 1: the keyboard is typing, it is no controller for now */
void cellPad_config_reload(void);   /* input.cfg was changed: read it again */
/* For a page that changes the keys. The lines of the map in use, the default one's too, as they stand in input.cfg ("drive.W=GAS"); 0 = there are no more. */
int cellPad_key_line(int i, char* out, u32 cap);
int cellPad_watch_line(int i, char* out, u32 cap);          /* the keys of one who watches: "watch.E=NEXT" */
int cellPad_watch_pad_line(int i, char* out, u32 cap);      /* and his buttons, all 16: "RB=NEXT"; START is always the menu */
unsigned cellPad_keys_sum(void);           /* another number when that map is another one */
/* Which key is pressed: start = 1 once, then 0 with every report. What is down at the start, or while the game is not in front, counts only after it was let go;
 * ALT counts when it is let go and nothing else was pressed with it. 0 = none yet, > 0 the key (cellPad_key_name knows it), -1 = one without a name in input.cfg. */
int cellPad_key_pressed(int start);
int cellPad_key_held(int key);             /* the end of it: 1 = that key is still down, ask again */
/* A line's input is more than a key or a button pressed once: "SHIFT+F", "F*2", "LS_DOWN", "LB+B" (cellPad.c); the controller's lines of that kind come after the 16 of its buttons. */
/* The same for the controller, for a page that changes its buttons: line i of the 16 ("LB=L1", "Y=DASH", "A=NONE"); the button pressed on any controller (its line's number + 1, 0 = none yet), start = 1 once;
 * 1 = some button is still down. */
int cellPad_pad_line(int i, char* out, u32 cap);
int cellPad_pad_pressed(int start);
int cellPad_pad_held(void);
int cellPad_key_asked(void);               /* 1 = somebody asked for a key a moment ago: the keyboard is no controller, the mouse's buttons and wheel are answers */
extern volatile unsigned cellPad_press;    /* held on port 0 (or the one it stands in for) beside what the player holds: low byte the first digital word, high byte the second (a click in the title's own menus) */
extern volatile int cellPad_pointer;       /* 1: the mouse is a pointer on a page of the title's own, its left and right button and its wheel are no keys */

#ifdef __cplusplus
}
#endif

#endif /* PS3RECOMP_CELL_PAD_H */
