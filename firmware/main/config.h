#ifndef TOUCHDECK_CONFIG_H
#define TOUCHDECK_CONFIG_H
#include <stdint.h>
#include "touchdeck.h"

/* A saved configuration is loaded once, before the LVGL task uses its pointers. */
bool td_config_load(TouchDeck *deck);
unsigned td_bar_height(size_t profile);
bool td_bar_update(TouchDeck *deck, bool enabled, unsigned height);
bool td_config_save(const char *json);
bool td_config_move_tile(TouchDeck *deck, bool bar, size_t index, int x, int y, int drop_x, int drop_y);
bool td_config_update_tile(const TouchDeck *deck, bool bottom_bar, size_t tile_index,
                           const char *label, bool confirm);
char *td_config_export(const TouchDeck *deck);
typedef struct {
    TdAction action;
    unsigned delay_ms;
} TdMacroStep;
#define TD_MACRO_LIMIT 24
typedef struct {
    TdMacroStep steps[12];
    size_t count;
} TdMacro;
const TdMacro *td_config_macro(unsigned index);
unsigned td_config_standby_seconds(void);
bool td_config_follow_usb(void);

/* Screen colours (0xRRGGBB), from "device"."theme" in the layout. */
typedef struct {
    uint32_t screen, button, text, icon, large_button, large_text;
    bool highlight_large; /* buttons of 4x3 or larger use large_button / large_text */
} TdTheme;
const TdTheme *td_config_theme(void);
/* Seconds between "keep awake" mouse nudges (device.activitySeconds, default 15). */
unsigned td_config_activity_seconds(void);
/* Replace one member of the layout's "device" object (takes ownership of value), save and reload. */
struct cJSON;
bool td_config_set_device(TouchDeck *deck, const char *key, struct cJSON *value);
/* Size of the saved layout in bytes. */
size_t td_config_size(const TouchDeck *deck);
#define TD_CONFIG_LIMIT 7000
#define TD_PROFILE_LIMIT 6
#define TD_PAGE_LIMIT 8
#endif
