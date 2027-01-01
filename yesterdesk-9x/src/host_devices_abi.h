/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fixed-width, pointer-free interface shared by the host and the Win32 app. */
#ifndef NEO98_HOST_DEVICES_ABI_H
#define NEO98_HOST_DEVICES_ABI_H
#define AH_VERSION 4u
#define AH_IOCTL_STATUS 0x41480001u
#define AH_IOCTL_ACTION 0x41480002u
#define AH_IOCTL_FRAME  0x41480003u
#define AH_IOCTL_DESKTOP 0x41480004u
#define AH_MAX_NETWORKS 64
#define AH_MAX_DEVICES 64
#define AH_MAX_MEDIA 24
#define AH_MAX_JOYS 8
#define AH_MAX_ADAPTERS 4
#define AH_FRAME_BYTES (640u * 480u * 4u)
enum AH_Action { AH_SCAN=1, AH_CONNECT, AH_DISCONNECT, AH_WIFI_ON, AH_WIFI_OFF, AH_FORGET,
                 AH_ATTACH, AH_DETACH, AH_EJECT, AH_CAMERA_START, AH_CAMERA_STOP,
                 AH_CONNECT_HIDDEN, AH_SELECT_ADAPTER, AH_RUMBLE };
enum AH_Feature { AH_WIFI=1, AH_MEDIA=2, AH_CAMERA=4, AH_JOYSTICK=8, AH_USB=16 };
enum AH_NetworkFlags { AH_NET_ACTIVE=1, AH_NET_SAVED=2, AH_NET_SECURE=4, AH_NET_ENTERPRISE=8, AH_NET_SAE=16, AH_NET_WEP=32 };
/* AH_CONNECT_HIDDEN: ssid names the network, password the key; flags bit 0
   keeps the profile on the host, bit 1 asks for WPA personal security.
   AH_SELECT_ADAPTER: id is the index into adapter_name. */
enum AH_HiddenFlags { AH_HIDDEN_SAVE=1, AH_HIDDEN_SECURE=2 };
/* AH_RUMBLE: id is the joystick index, low and high the two motors
   (0 to 65535) and flags the duration in milliseconds. */
enum AH_JoystickFlags { AH_JOY_RUMBLE=1 };
/* What the camera does, for the Camera program: off; opening; waiting for
   the user's answer to the host's question for camera access; running
   (frames arrive); access denied by the host; failed to start (the reason
   in camera_message). */
enum AH_CameraState { AH_CAMERA_OFF=0, AH_CAMERA_OPENING, AH_CAMERA_ASKING, AH_CAMERA_RUNNING, AH_CAMERA_DENIED, AH_CAMERA_FAILED };
enum AH_MediaFlags { AH_MEDIA_OPTICAL=1, AH_MEDIA_FLOPPY=2, AH_MEDIA_READONLY=4, AH_MEDIA_MOUNTED=8 };
#pragma pack(push,4)
typedef struct AH_Power { unsigned char ac, flags, percent, reserved; unsigned seconds, full_seconds; } AH_Power;
typedef struct AH_Network { unsigned id, flags, signal, ssid_bytes; unsigned char ssid[32]; char name[128]; } AH_Network;
typedef struct AH_Device { unsigned id, vendor, product; char name[192], kind[48]; } AH_Device;
typedef struct AH_Medium { unsigned id, flags, letter; char name[192]; } AH_Medium;
typedef struct AH_Joystick { unsigned id, axes, buttons, pov; unsigned axis[6], pressed, flags; char name[128]; } AH_Joystick;
typedef struct AH_Status {
    unsigned version, features, generation, busy, last_action, error, wifi_on, wifi_connected;
    AH_Power power;
    char message[256], wifi_name[128];
    unsigned networks, devices, media, joysticks, camera_id;
    AH_Network network[AH_MAX_NETWORKS];
    AH_Device device[AH_MAX_DEVICES];
    AH_Medium medium[AH_MAX_MEDIA];
    AH_Joystick joystick[AH_MAX_JOYS];
    /* The connection of the selected adapter: kbit/s, and the IPv4 address
       with its first byte in the low byte (0 without one). */
    unsigned wifi_bitrate, wifi_address, adapters, adapter;
    char adapter_name[AH_MAX_ADAPTERS][64];
    unsigned camera_state, camera_error;
    char camera_message[256];
} AH_Status;
typedef struct AH_Request { unsigned version, action, id, flags; char password[128], ssid[33]; unsigned short low, high; } AH_Request;
typedef struct AH_Frame { unsigned width, height, stride, sequence, bytes; unsigned char pixels[AH_FRAME_BYTES]; } AH_Frame;
/* The desktop session (docs/DESKTOP-SESSION.md): LINUX.EXE shows the windows
   and tray icons of Linux programs in Explorer's taskbar. One AH_Desktop goes in
   with what the agent has to say, one comes out for AH_DESK_NEXT. */
enum AH_DesktopOp {
    /* The host to the agent. MENU_ITEM: id the item, parent its menu (0 the
       root), in order; MENU_SHOW ends the list, id is the tray icon.
       SWITCH: Alt+Tab, x is 1 or -1; SWITCH_END: id 1 goes to the window, 0 not.
       DROP_FILE: text is a file, 256 at most; DROP ends the list and lets them
       go where the mouse is. FILE_DIALOG: "LINUX.EXE /dialog id" is to show one. */
    AH_DESK_NONE=0, AH_DESK_WINDOW, AH_DESK_WINDOW_GONE, AH_DESK_TRAY, AH_DESK_TRAY_GONE, AH_DESK_MENU_ITEM, AH_DESK_MENU_SHOW,
    AH_DESK_SWITCH, AH_DESK_SWITCH_END, AH_DESK_DROP_FILE, AH_DESK_DROP, AH_DESK_BEEP, AH_DESK_FILE_DIALOG,
    /* The rows of the control hwnd, for tools/host_automation_linux.h: id its
       kind, parent 0 or the row to select, from 1. */
    AH_DESK_ROWS,
    /* A tip at the top of the screen says text, until one comes without text. */
    AH_DESK_NOTICE,
    /* "LINUX.EXE /window id" is to show a window of the toolkit (tools/host_window_linux.h). */
    AH_DESK_GUI_START,
    /* The system colour id, named text in the registry, becomes parent; flags 1 ends the list. */
    AH_DESK_COLOR,
    /* The Linux program of the window id, here its proxy, did not close nor answer. */
    AH_DESK_HUNG,
    /* The agent to the host. READY: text is the Programs folder of the Start
       menu. PROXY: hwnd is the window around the Linux window id. CLOSE: the
       user closes it.
       RUN: text is the id of a .desktop file. OPEN: text is a file or nothing,
       the bytes of pixels the name of the program, or nothing for the default
       one of Linux. TRAY_CLICK: flags the button.
       Of the file dialog id (tools/host_dialog_linux.h), by the LINUX.EXE that
       shows it. ASK: parent 0 is for the title, AH_DIALOG flags, the owner in
       hwnd, w filters of which h is on; 1 for the folder; 2 for the name; 3 and
       on for a filter, its patterns in the bytes of pixels. AH_DIALOG_CONTROL and
       on is for a control that the program adds, of min_w in part 0: h is what is on,
       min_w its rows or 0 for a check box, in the bytes of pixels w of them, from the
       one asked for in w. FILE: text is one chosen; or, with a parent, control
       parent - 1 is set to w. END: flags 1 chosen, 0 cancelled; parent the filter.
       With AH_DIALOG_MESSAGE it is a message box: w its type, part 1
       the text in the bytes of pixels; END has its answer in parent. */
    AH_DESK_READY=32, AH_DESK_NEXT, AH_DESK_RUN, AH_DESK_PROXY, AH_DESK_CLOSE, AH_DESK_TRAY_CLICK, AH_DESK_MENU_PICK, AH_DESK_OPEN,
    AH_DESK_DIALOG_ASK, AH_DESK_DIALOG_FILE, AH_DESK_DIALOG_END,
    /* Windows ends: succeeds when that closes the Linux programs. */
    AH_DESK_LEAVING,
    /* One of those rows: id its number, parent its depth, flags of AH_RowFlags,
       x,y,w,h inside the control, w 0 without a place. END: flags 0 when the
       program did not answer. */
    AH_DESK_ROW, AH_DESK_ROWS_END,
    /* Of the login screen (tools/host_devices/logon.c): text is the password that
       was typed, the bytes of pixels the user. It returns only when that was
       wrong, with a reason in text or none. */
    AH_DESK_LOGON,
    /* Of the window id of the toolkit, by the LINUX.EXE that shows it
       (tools/host_devices/window.h); parent is a part, 0 the window. All texts are in
       the bytes of pixels. PART: id comes back as the kind, hwnd as the part
       it is in, flags of AH_GuiFlags, x,y the least and the most, w the width, h the
       lines, text the value; of the window id as the count of parts, hwnd as its owner.
       ITEM: flags the number of a row. OPENED: hwnd. CHANGED: the new value.
       NEXT: a change, flags what, or flags 0; it fails once the window is closed.
       END: the user closed it, parent the button or 0. */
    AH_DESK_GUI_PART, AH_DESK_GUI_ITEM, AH_DESK_GUI_OPENED, AH_DESK_GUI_CHANGED, AH_DESK_GUI_NEXT, AH_DESK_GUI_END,
    /* Flags 1: Windows asks about the program of the proxy id with its own "End
       Program", whose answer the host gets in parent (3 End Task). 0: it could not. */
    AH_DESK_END_TASK };
enum AH_GuiKind { AH_GUI_WINDOW=1, AH_GUI_ROW, AH_GUI_COLUMN, AH_GUI_GROUP, AH_GUI_TEXT, AH_GUI_ICON, AH_GUI_LINE, AH_GUI_BUTTON, AH_GUI_CHECK,
    AH_GUI_RADIO, AH_GUI_EDIT, AH_GUI_LIST, AH_GUI_COMBO, AH_GUI_SLIDER, AH_GUI_PROGRESS, AH_GUI_KINDS };
enum AH_GuiFlags { AH_GUI_DISABLED=1, AH_GUI_DEFAULT=2, AH_GUI_CANCEL=4, AH_GUI_STAYS=8, AH_GUI_PASSWORD=16, AH_GUI_READONLY=32,
    AH_GUI_WIDE=64, AH_GUI_RIGHT=128, AH_GUI_CENTER=256, AH_GUI_QUIET=512 };
enum AH_GuiChange { AH_GUI_SET_LABEL=1, AH_GUI_SET_VALUE, AH_GUI_SET_ENABLED, AH_GUI_SET_ITEMS };
enum AH_RowKind { AH_ROWS_LISTVIEW=1, AH_ROWS_TREE, AH_ROWS_TABS, AH_ROWS_TOOLBAR, AH_ROWS_LISTBOX, AH_ROWS_COMBO, AH_ROWS_STATUS };
enum AH_RowFlags { AH_ROW_SELECTED=1, AH_ROW_DISABLED=2, AH_ROW_CLOSED=4 };
enum AH_DialogFlags { AH_DIALOG_SAVE=1, AH_DIALOG_FOLDER=2, AH_DIALOG_SEVERAL=4, AH_DIALOG_MESSAGE=8, AH_DIALOG_CONTROL=0x1000 };
/* Of a window: FIXED has one size; DIALOG no button in the taskbar; BARE no
   frame; PLACED chose x and y itself; SIZED and MOVED ask for w,h and x,y. */
enum AH_DesktopFlags { AH_DESK_FIXED=1, AH_DESK_ICON=2, AH_DESK_SEPARATOR=4, AH_DESK_DISABLED=8, AH_DESK_CHECKED=16, AH_DESK_SUBMENU=32,
    AH_DESK_DIALOG=64, AH_DESK_BARE=128, AH_DESK_PLACED=256, AH_DESK_SIZED=512, AH_DESK_MOVED=1024,
    AH_DESK_PLAIN=2048 };
typedef struct AH_Desktop {
    unsigned version, op, id, parent, flags, hwnd; int x, y;
    int w, h, min_w, min_h, max_w, max_h; /* of the client area; a limit of 0 is none */
    int base_w, base_h, step_w, step_h; /* it grows by steps from the base */
    char text[260];
    unsigned pixels[256]; unsigned char mask[32]; /* 16x16, as CreateIcon takes them */
} AH_Desktop;
#pragma pack(pop)
#ifdef __cplusplus
static_assert(sizeof(AH_Power)==12 && sizeof(unsigned)==4, "host device ABI");
#endif
#endif
