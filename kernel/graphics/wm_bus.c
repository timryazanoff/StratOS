#include <graphics/wm_bus.h>
#include <graphics/wm.h>

/* 
 * The Shadow Router. 
 * Currently runs in parallel to the legacy main.c cascade.
 * It does not execute actions; it only returns the mathematical intent.
 */
wm_bus_event_t wm_bus_dispatch_down(int x, int y) {
    wm_bus_event_t ev;
    ev.action = WM_BUS_NONE;
    ev.target_win = -1;
    ev.target_id = -1;

    /* 1. Global OS Chrome (Taskbar & Start Menu) */
    if (wm_start_click(x, y)) {
        ev.action = WM_BUS_START_MENU;
        return ev;
    }
    if (wm_mute_at(x, y)) {
        ev.action = WM_BUS_MUTE_BUTTON;
        return ev;
    }
    int tab = wm_taskbar_at(x, y);
    if (tab >= 0) {
        ev.action = WM_BUS_TASKBAR_TAB;
        ev.target_win = tab;
        return ev;
    }

    /* 2. Desktop Icons */
    int icon = wm_icon_at(x, y);
    if (icon >= 0) {
        ev.action = WM_BUS_DESKTOP_ICON;
        ev.target_id = icon;
        return ev;
    }

    /* 3. Window Z-Order Cascade (Top to Bottom) */
    /* We check the absolute topmost window first via wm_window_at */
    int top_win = wm_window_at(x, y);
    if (top_win >= 0) {
        ev.target_win = top_win;
        int focused = wm_get_focused();
        int was_focused = (top_win == focused);

        /* Chrome Hit-Testing */
        if (wm_closebox_at(x, y) == top_win) { ev.action = WM_BUS_CLOSE_BOX; return ev; }
        if (wm_minbox_at(x, y) == top_win)   { ev.action = WM_BUS_MIN_BOX; return ev; }
        if (wm_maxbox_at(x, y) == top_win)   { ev.action = WM_BUS_MAX_BOX; return ev; }
        if (wm_resize_at(x, y) == top_win)   { ev.action = WM_BUS_RESIZE_DRAG; return ev; }
        if (wm_titlebar_at(x, y) == top_win) { 
            ev.action = was_focused ? WM_BUS_TITLEBAR_DRAG : WM_BUS_FOCUS_ONLY; 
            return ev; 
        }

        /* WM Native Buttons & Widgets */
        /* Note: wm_mouse_press and wm_widget_press currently execute the click. 
           In Phase 2, we will split them into pure hit-testers. For now, 
           if it's not the body, we assume it's a WM element or body. */
        
        /* Body Hit-Testing (The Ghost Click Killer) */
        if (wm_body_at(x, y) == top_win) {
            if (!was_focused) {
                /* THE KILL SHOT: Window was NOT focused. 
                   Bring to front, but DO NOT pass click to app. */
                ev.action = WM_BUS_FOCUS_ONLY;
            } else {
                /* Window WAS focused. Pass the click to the app's canvas. */
                ev.action = WM_BUS_BODY_CLICK;
            }
            return ev;
        }

        /* If it hit the window bounding box but not body/chrome, 
           it's likely a WM button/widget. We classify it generically for now. */
        ev.action = was_focused ? WM_BUS_WM_BUTTON : WM_BUS_FOCUS_ONLY;
        return ev;
    }

    /* 4. The Void */
    ev.action = WM_BUS_DESKTOP_EMPTY;
    return ev;
}