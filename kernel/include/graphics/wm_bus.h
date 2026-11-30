#ifndef WM_BUS_H
#define WM_BUS_H

typedef enum {
    WM_BUS_NONE = 0,
    WM_BUS_FOCUS_ONLY,     /* Unfocused window clicked (Focus acquired, click swallowed) */
    WM_BUS_BODY_CLICK,     /* Focused window body clicked (Pass to app) */
    WM_BUS_TITLEBAR_DRAG,  /* Titlebar clicked (Initiate drag) */
    WM_BUS_RESIZE_DRAG,    /* Resize grip clicked */
    WM_BUS_CLOSE_BOX,
    WM_BUS_MIN_BOX,
    WM_BUS_MAX_BOX,
    WM_BUS_WM_BUTTON,      /* Native WM button clicked */
    WM_BUS_WM_WIDGET,      /* Native WM widget clicked */
    WM_BUS_TASKBAR_TAB,
    WM_BUS_START_MENU,
    WM_BUS_MUTE_BUTTON,
    WM_BUS_DESKTOP_ICON,
    WM_BUS_DESKTOP_EMPTY,
    WM_BUS_TITLEBAR_CTX,   /* Right-click titlebar */
    WM_BUS_BODY_CTX,       /* Right-click body */
    WM_BUS_DESKTOP_CTX     /* Right-click desktop */
} wm_bus_action_t;

typedef struct {
    wm_bus_action_t action;
    int target_win;
    int target_id;
} wm_bus_event_t;

wm_bus_event_t wm_bus_dispatch_down(int x, int y);
wm_bus_event_t wm_bus_dispatch_right(int x, int y);

#endif