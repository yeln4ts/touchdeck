#ifndef TOUCHDECK_H
#define TOUCHDECK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    TD_NONE, TD_KEYBOARD, TD_MEDIA, TD_PAGE, TD_PROFILE, TD_MACRO, TD_ACTIVITY, TD_SLEEP, TD_POWER_OFF
} TdActionKind;

typedef struct {
    TdActionKind kind;
    unsigned value;
    unsigned modifiers;
} TdAction;

typedef struct {
    const char *label;
    const char *icon;
    unsigned x, y, width, height;
    TdAction tap, hold;
    bool confirm;
    unsigned appearance; /* 0 both, 1 label, 2 icon */
    const char *background;
    const char *icon_color; /* "#rrggbb" or NULL for the theme colour */
} TdTile;

typedef struct {
    const char *name;
    const TdTile *tiles;
    size_t tile_count;
} TdPage;

typedef struct {
    const char *name;
    const TdPage *pages;
    size_t page_count;
    size_t default_page;
    const TdPage *bottom_bar;
} TdProfile;

/* Media value that sends the USB Telephony "Phone Mute" control, which hosts treat as the mic-mute key. */
#define TD_MEDIA_MIC_MUTE 0xffffu

typedef enum { TD_IGNORED, TD_CHANGED, TD_CONFIRM, TD_EDIT, TD_SEND } TdResult;

typedef struct {
    const TdProfile *profiles;
    size_t profile_count, profile, page;
    bool editing, usb_ready, standby;
    bool pressed, dragged;
    int start_x, start_y;
    uint32_t start_ms;
    const TdTile *pressed_tile;
    TdAction pending, output;
    const TdTile *edit_tile;
} TouchDeck;

bool td_select_profile(TouchDeck *deck, size_t profile);
bool td_select_page(TouchDeck *deck, size_t page);
void td_set_context(TouchDeck *deck, bool editing, bool usb_ready, bool standby);
void td_press(TouchDeck *deck, const TdTile *tile, int x, int y, uint32_t now);
void td_move(TouchDeck *deck, int x, int y);
void td_cancel(TouchDeck *deck);
TdResult td_release(TouchDeck *deck, int x, int y, uint32_t now);
TdResult td_confirm(TouchDeck *deck, bool accepted);

extern const TdProfile td_defaults[];
extern const size_t td_default_count;
#endif
