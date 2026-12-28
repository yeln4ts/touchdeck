#include "soc/rtc_cntl_reg.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_app_desc.h"
#include "esp_partition.h"
#include "nvs.h"
#include "esp_system.h"
#include "usb_actions.h"
#include "tusb.h"
#include "driver/i2c.h"
#include "config.h"
#include "clock.h"
#include "waveshare_rgb_lcd_port.h"
#include "nvs_flash.h"
#include "lvgl.h"
#include "touchdeck.h"

static TouchDeck deck;
static lv_obj_t *screen;
/* Theme colours. */
enum { ACCENT = 0x5fd4bd, AMBER = 0xf0b35a, DANGER = 0xef7b7b, PANEL = 0x1b2426, LINE = 0x354459, DIM = 0x8fa3bb };
enum { PAGE_TOP = 76, HEADER_Y = 16, HEADER_H = 46 };

/* Blend two 0xRRGGBB colours: amount 0 gives a, 255 gives b. */
static uint32_t mix(uint32_t a, uint32_t b, unsigned amount)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        unsigned x = (a >> shift) & 0xff, y = (b >> shift) & 0xff;
        out |= ((x * (255 - amount) + y * amount) / 255) << shift;
    }
    return out;
}

/* Colours of the controls around the buttons (header, tabs, menus), derived from the theme. */
#define T (td_config_theme())
#define UI_SURFACE  mix(T->screen, T->button, 190)
#define UI_CURRENT  mix(T->button, T->icon, 40)
#define UI_PRESSED  mix(T->button, T->text, 50)
#define UI_BORDER   mix(T->button, T->text, 36)
#define UI_TEXT     (T->text)
#define UI_DIM      mix(T->text, T->button, 90)
#define UI_ACCENT   (T->icon)

static lv_obj_t *pressed_obj;   /* tile under the finger; cleared whenever render() rebuilds the screen */
static lv_obj_t *hold_bar;
static lv_obj_t *toast_label;
static lv_timer_t *toast_timer;
static const char *confirm_label;
static int header_shown = -1;
/* Mic state is shown only when the host reports it and the report is trusted. */
static bool mic_trusted;
static uint32_t mic_differ_since;
static lv_obj_t *rename_overlay;
static lv_obj_t *page_field;
static nvs_handle_t settings;
static bool settings_ready;
static char page_names[TD_PROFILE_LIMIT][TD_PAGE_LIMIT][37];
static lv_obj_t *profile_picker;
static bool settings_open;
static lv_obj_t *tile_editor;
static lv_obj_t *tile_field;
static lv_obj_t *tile_confirm;
static lv_obj_t *tile_error;
static bool editing_bar;
static size_t editing_tile;
static void edit_tile(const TdTile *tile);
static uint32_t last_touch;
static bool usb_sleep;
/* Powered but no computer attached (port kept powered after shutdown, charger, dock):
   the backlight turns off after NO_HOST_MS; a tap lights it again for another period. */
enum { NO_HOST_MS = 120000 };
static bool no_host_dark;
/* Set by the deck's Sleep action: mouse activity pauses and the screen stays dark until the deck
   is tapped again or the computer is seen waking from a USB suspend. */
static bool sleep_pause;
static uint32_t no_host_since;
static lv_obj_t *wake_layer;
static lv_obj_t *clock_label;
/* Mouse activity is one switch for the whole deck, shown on every button that toggles it. */
static bool activity_on;
static uint32_t activity_sent_at;
static uint32_t clock_read_at;

static lv_color_t color(uint32_t value)
{
    return lv_color_hex(value);
}

static const char *page_name(size_t index)
{
    const char *saved = page_names[deck.profile][index];
    return saved[0] ? saved : deck.profiles[deck.profile].pages[index].name;
}

static void page_key(char *key, size_t size, size_t profile, size_t page)
{
    uint32_t hash = 2166136261u;
    const char *name = deck.profiles[profile].pages[page].name;
    for (const unsigned char *byte = (const unsigned char *)name; *byte; ++byte)
        hash = (hash ^ *byte) * 16777619u;
    snprintf(key, size, "p%u%u_%08lx", (unsigned)profile, (unsigned)page, (unsigned long)hash);
}

static void remember_location(void)
{
    if (!settings_ready)
        return;
    esp_err_t result = nvs_set_u8(settings, "profile", deck.profile);
    if (result == ESP_OK)
        result = nvs_set_u8(settings, "page", deck.page);
    if (result == ESP_OK)
        result = nvs_commit(settings);
    if (result != ESP_OK)
        ESP_LOGW("touchdeck", "Could not save navigation: %s", esp_err_to_name(result));
}

static void restore_settings(void)
{
    if (nvs_flash_init() != ESP_OK)
        return;
    bool custom = td_config_load(&deck);
    if (custom)
        td_select_profile(&deck, 0);
    settings_ready = nvs_open("touchdeck", NVS_READWRITE, &settings) == ESP_OK;
    if (!settings_ready)
        return;
    uint8_t state = 0;
    nvs_get_u8(settings, "activity", &state);
    activity_on = state == 1;
    uint8_t profile = 0;
    uint8_t page = 0;
    uint8_t fixed = 0;
    nvs_get_u8(settings, "start", &fixed);
    nvs_get_u8(settings, fixed ? "sprofile" : "profile", &profile);
    nvs_get_u8(settings, fixed ? "spage" : "page", &page);
    if (td_select_profile(&deck, profile))
        td_select_page(&deck, page);
    for (size_t p = 0; p < deck.profile_count; ++p) {
        for (size_t i = 0; i < deck.profiles[p].page_count; ++i) {
            char key[16];
            page_key(key, sizeof(key), p, i);
            size_t length = sizeof(page_names[p][i]);
            esp_err_t result = nvs_get_str(settings, key, page_names[p][i], &length);
            if (result == ESP_ERR_NVS_NOT_FOUND && !custom) {
                snprintf(key, sizeof(key), "page%u_%u", (unsigned)p % TD_PROFILE_LIMIT, (unsigned)i % TD_PAGE_LIMIT);
                length = sizeof(page_names[p][i]);
                result = nvs_get_str(settings, key, page_names[p][i], &length);
            }
            if (result != ESP_OK)
                page_names[p][i][0] = '\0';
        }
    }
}

static void render(void *unused);
static void cover_screen(void);

static void hide_toast(lv_timer_t *timer)
{
    (void)timer;
    toast_timer = NULL;
    if (toast_label) {
        lv_obj_delete(toast_label);
        toast_label = NULL;
    }
}

/* A short message near the bottom of the screen that disappears by itself. */
static void toast(const char *text, bool error)
{
    if (!toast_label) {
        toast_label = lv_label_create(lv_layer_top());
        lv_obj_set_style_text_font(toast_label, &lv_font_montserrat_20, 0);
        lv_obj_set_style_bg_opa(toast_label, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(toast_label, 14, 0);
        lv_obj_set_style_pad_hor(toast_label, 22, 0);
        lv_obj_set_style_pad_ver(toast_label, 12, 0);
        lv_obj_set_style_border_width(toast_label, 1, 0);
    }
    lv_obj_set_style_bg_color(toast_label, color(error ? 0x4a1f24 : 0x22343a), 0);
    lv_obj_set_style_border_color(toast_label, color(error ? DANGER : LINE), 0);
    lv_obj_set_style_text_color(toast_label, color(error ? 0xffd9d9 : 0xe5edf9), 0);
    lv_label_set_text(toast_label, text);
    lv_obj_align(toast_label, LV_ALIGN_BOTTOM_MID, 0, -70);
    if (toast_timer) {
        lv_timer_reset(toast_timer);
    } else if ((toast_timer = lv_timer_create(hide_toast, 2200, NULL))) {
        lv_timer_set_repeat_count(toast_timer, 1);
    }
}

/* A child covering the whole tile, including its padding. */
static lv_obj_t *tile_layer(lv_obj_t *tile)
{
    lv_obj_t *layer = lv_obj_create(tile);
    lv_obj_remove_style_all(layer);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_IGNORE_LAYOUT);
    int border = lv_obj_get_style_border_width(tile, 0);
    lv_obj_set_pos(layer, -lv_obj_get_style_pad_left(tile, 0) - border,
                   -lv_obj_get_style_pad_top(tile, 0) - border);
    lv_obj_set_size(layer, lv_obj_get_width(tile), lv_obj_get_height(tile));
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
    return layer;
}

static void anim_opa(void *object, int32_t value)
{
    lv_obj_set_style_bg_opa(object, (lv_opa_t)value, 0);
}

static void anim_width(void *object, int32_t value)
{
    lv_obj_set_width(object, value);
}

static void anim_delete(lv_anim_t *anim)
{
    lv_obj_delete_async(lv_anim_get_user_data(anim));
}

/* Briefly tint the tapped tile: teal when the shortcut went out, red when it could not. */
static void flash(lv_obj_t *tile, uint32_t tint)
{
    if (!tile)
        return;
    lv_obj_t *veil = tile_layer(tile);
    lv_obj_set_style_radius(veil, lv_obj_get_style_radius(tile, 0), 0);
    lv_obj_set_style_bg_color(veil, color(tint), 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, veil);
    lv_anim_set_user_data(&anim, veil);
    lv_anim_set_values(&anim, 170, 0);
    lv_anim_set_duration(&anim, 450);
    lv_anim_set_exec_cb(&anim, anim_opa);
    lv_anim_set_completed_cb(&anim, anim_delete);
    lv_anim_start(&anim);
}

static void hold_ready(lv_anim_t *anim)
{
    lv_obj_set_style_bg_color(lv_anim_get_user_data(anim), color(0xffffff), 0);
}

/* A bar that fills along the bottom of the tile while a long press is building up. */
static void start_hold_bar(lv_obj_t *tile)
{
    hold_bar = tile_layer(tile);
    int width = lv_obj_get_width(tile);
    lv_obj_set_y(hold_bar, lv_obj_get_y(hold_bar) + lv_obj_get_height(tile) - 6);
    lv_obj_set_size(hold_bar, 0, 6);
    lv_obj_set_style_bg_color(hold_bar, color(UI_ACCENT), 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, hold_bar);
    lv_anim_set_user_data(&anim, hold_bar);
    lv_anim_set_values(&anim, 0, width);
    lv_anim_set_delay(&anim, 120);
    lv_anim_set_duration(&anim, 430);
    lv_anim_set_exec_cb(&anim, anim_width);
    lv_anim_set_completed_cb(&anim, hold_ready);
    lv_anim_start(&anim);
}

static void stop_hold_bar(void)
{
    if (hold_bar) {
        lv_obj_delete(hold_bar);
        hold_bar = NULL;
    }
}

static void pause_for_sleep(void)
{
    sleep_pause = true;
    td_set_context(&deck, false, td_usb_ready(), true);
    cover_screen();
    waveshare_rgb_lcd_backlight_off();
}

static void set_activity(bool on)
{
    activity_on = on;
    if (settings_ready && nvs_set_u8(settings, "activity", activity_on) == ESP_OK)
        nvs_commit(settings);
    toast(on ? "Mouse activity on" : "Mouse activity off", false);
    lv_async_call(render, NULL);
}

static void send_feedback(bool sent)
{
    if (sent) {
        flash(pressed_obj, UI_ACCENT);
        return;
    }
    flash(pressed_obj, DANGER);
    toast(!td_usb_active() ? "USB is off. Tap \"Enable USB\" at the top."
          : !td_usb_ready() ? "Not connected to a computer"
          : "Busy, try again in a moment", true);
}

static void report(TdResult result)
{
    switch (result) {
    case TD_CHANGED:
        remember_location();
        lv_async_call(render, NULL);
        break;
    case TD_CONFIRM:
        break;
    case TD_EDIT:
        edit_tile(deck.edit_tile);
        break;
    case TD_SEND:
        if (deck.output.kind == TD_ACTIVITY) {
            set_activity(deck.output.value == 1 ? true : deck.output.value == 2 ? false : !activity_on);
            return;
        }
        if (deck.output.kind == TD_SLEEP || deck.output.kind == TD_POWER_OFF) {
            if (!td_usb_send(deck.output)) {
                send_feedback(false);
                return;
            }
            pause_for_sleep();
            return;
        }
        send_feedback(td_usb_send(deck.output));
        break;
    default:
        break;
    }
}

/* Steps of a macro that act on the TouchDeck itself (see td_usb_set_step_hook). */
static void macro_step(TdAction action)
{
    switch (action.kind) {
    case TD_PAGE:
        if (td_select_page(&deck, action.value)) {
            remember_location();
            lv_async_call(render, NULL);
        }
        break;
    case TD_PROFILE:
        if (td_select_profile(&deck, action.value)) {
            remember_location();
            lv_async_call(render, NULL);
        }
        break;
    case TD_ACTIVITY:
        set_activity(action.value == 1 ? true : action.value == 2 ? false : !activity_on);
        break;
    case TD_SLEEP:
    case TD_POWER_OFF:
        pause_for_sleep();
        break;
    default:
        break;
    }
}

static bool drag_grid(const TdTile *tile, bool *bar, int *top, int *row, size_t *index)
{
    const TdProfile *p = &deck.profiles[deck.profile];
    int height = p->bottom_bar ? (int)td_bar_height(deck.profile) : 0;
    const TdPage *containers[] = {&p->pages[deck.page], p->bottom_bar};
    for (int k = 0; k < 2; ++k) {
        if (!containers[k]) continue;
        for (size_t n = 0; n < containers[k]->tile_count; ++n) {
            if (&containers[k]->tiles[n] != tile) continue;
            *bar = k == 1;
            *top = *bar ? 552-height : PAGE_TOP;
            *row = *bar ? height : (552-height-PAGE_TOP-(height ? 12 : 0))/6;
            *index = n;
            return true;
        }
    }
    return false;
}

static bool drag_tile(lv_event_t *event, lv_point_t point, bool release)
{
    if (!deck.editing || !deck.dragged || !deck.pressed_tile) return false;
    bool bar;
    int top, row;
    size_t index;
    const TdTile *tile = deck.pressed_tile;
    if (!drag_grid(tile,&bar,&top,&row,&index)) return false;
    int dx = point.x-deck.start_x, dy = point.y-deck.start_y;
    if (!release) {
        lv_obj_t *object = lv_event_get_current_target(event);
        lv_obj_move_foreground(object);
        lv_obj_set_pos(object,16+(int)tile->x*100+dx,top+(int)tile->y*row+dy);
        return true;
    }
    int x = (int)tile->x + (dx+(dx>=0 ? 50 : -50))/100;
    int y = (int)tile->y + (dy+(dy>=0 ? row/2 : -row/2))/row;
    td_cancel(&deck);
    bool ok = point.x >= 16 && point.y >= top &&
        td_config_move_tile(&deck,bar,index,x,y,(point.x-16)/100,(point.y-top)/row);
    lv_async_call(render,NULL);
    if (!ok) ESP_LOGI("touchdeck","Layout drop outside available cells");
    return true;
}

static void gesture(lv_event_t *event)
{
    lv_indev_t *input = lv_indev_active();
    if (!input)
        return;
    lv_point_t point;
    lv_indev_get_point(input, &point);
    last_touch = lv_tick_get();
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED: {
        const TdTile *tile = lv_event_get_user_data(event);
        bool idle = !deck.pressed;
        td_press(&deck, tile, point.x, point.y, lv_tick_get());
        if (idle && tile) {
            pressed_obj = lv_event_get_current_target(event);
            stop_hold_bar();
            if (tile->hold.kind != TD_NONE && !deck.editing && !deck.standby)
                start_hold_bar(pressed_obj);
        }
        break;
    }
    case LV_EVENT_PRESSING:
        td_move(&deck, point.x, point.y);
        if (deck.dragged) stop_hold_bar();
        drag_tile(event, point, false);
        break;
    case LV_EVENT_RELEASED: {
        stop_hold_bar();
        td_move(&deck, point.x, point.y);
        if (drag_tile(event, point, true)) break;
        int dx = point.x - deck.start_x, dy = point.y - deck.start_y;
        bool swipe = deck.pressed && deck.dragged && !deck.editing && !deck.standby &&
                     abs(dx) >= 72 && abs(dx) > abs(dy);
        size_t page = deck.page;
        const TdTile *tile = deck.pressed_tile;
        TdResult result = td_release(&deck, point.x, point.y, lv_tick_get());
        if (result == TD_CONFIRM)
            confirm_label = tile ? tile->label : NULL;
        report(result);
        if (swipe && result == TD_IGNORED && deck.page == page &&
            deck.profiles[deck.profile].page_count > 1)
            toast(dx < 0 ? "This is the last page" : "This is the first page", false);
        break;
    }
    case LV_EVENT_PRESS_LOST:
        stop_hold_bar();
        if (deck.editing && deck.dragged) lv_async_call(render,NULL);
        td_cancel(&deck);
        break;
    default:
        break;
    }
}

static void add_gesture(lv_obj_t *object, const TdTile *tile)
{
    lv_obj_add_flag(object, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(object, gesture, LV_EVENT_ALL, (void *)tile);
}

static lv_obj_t *button_in(lv_obj_t *parent, const char *name, int x, int y, int width, int height)
{
    lv_obj_t *object = lv_button_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_radius(object, 14, 0);
    lv_obj_set_style_bg_color(object, color(UI_SURFACE), 0);
    lv_obj_set_style_bg_color(object, color(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, color(UI_BORDER), 0);
    lv_obj_set_style_shadow_width(object, 0, 0);
    lv_obj_set_style_text_color(object, color(UI_TEXT), 0);
    lv_obj_t *label = lv_label_create(object);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_set_width(label, width - 16);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_label_set_text(label, name);
    lv_obj_center(label);
    return object;
}

static lv_obj_t *button(const char *name, int x, int y, int width, int height)
{
    return button_in(screen, name, x, y, width, height);
}

static void select_page(lv_event_t *event)
{
    td_select_page(&deck, (uintptr_t)lv_event_get_user_data(event));
    remember_location();
    lv_async_call(render, NULL);
}

static void close_profiles(lv_event_t *event)
{
    size_t choice = (uintptr_t)lv_event_get_user_data(event);
    if (choice && td_select_profile(&deck, choice - 1))
        remember_location();
    lv_obj_delete_async(profile_picker);
    profile_picker = NULL;
    lv_async_call(render, NULL);
}

static void select_profile(lv_event_t *event)
{
    (void)event;
    if (profile_picker || deck.standby || deck.pending.kind != TD_NONE)
        return;
    last_touch = lv_tick_get();
    td_cancel(&deck);
    /* Dimmed backdrop: tapping anywhere outside the menu closes it. */
    profile_picker = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(profile_picker);
    lv_obj_set_size(profile_picker, 1024, 600);
    lv_obj_set_style_bg_color(profile_picker, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(profile_picker, LV_OPA_40, 0);
    lv_obj_add_flag(profile_picker, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(profile_picker, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(profile_picker, close_profiles, LV_EVENT_CLICKED, NULL);
    lv_obj_t *menu = lv_obj_create(profile_picker);
    lv_obj_set_pos(menu, 16, HEADER_Y + HEADER_H + 6);
    lv_obj_set_size(menu, 340, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(menu, color(UI_SURFACE), 0);
    lv_obj_set_style_border_color(menu, color(UI_BORDER), 0);
    lv_obj_set_style_border_width(menu, 1, 0);
    lv_obj_set_style_radius(menu, 16, 0);
    lv_obj_set_style_pad_all(menu, 8, 0);
    lv_obj_set_style_pad_row(menu, 6, 0);
    lv_obj_set_flex_flow(menu, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(menu, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = lv_label_create(menu);
    lv_label_set_text(title, "Switch profile");
    lv_obj_set_style_text_color(title, color(DIM), 0);
    lv_obj_set_style_pad_all(title, 6, 0);
    for (size_t i = 0; i < deck.profile_count; ++i) {
        bool current = i == deck.profile;
        lv_obj_t *row = lv_button_create(menu);
        lv_obj_set_size(row, LV_PCT(100), 60);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_bg_color(row, color(current ? UI_CURRENT : T->button), 0);
        lv_obj_set_style_bg_color(row, color(UI_PRESSED), LV_STATE_PRESSED);
        lv_obj_t *name = lv_label_create(row);
        lv_obj_set_width(name, 200);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(name, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(name, color(current ? UI_ACCENT : UI_TEXT), 0);
        lv_label_set_text(name, deck.profiles[i].name);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, -8);
        lv_obj_t *detail = lv_label_create(row);
        lv_obj_set_style_text_font(detail, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(detail, color(DIM), 0);
        lv_label_set_text_fmt(detail, "%u page%s", (unsigned)deck.profiles[i].page_count,
                              deck.profiles[i].page_count == 1 ? "" : "s");
        lv_obj_align(detail, LV_ALIGN_LEFT_MID, 0, 13);
        if (current) {
            lv_obj_t *tick = lv_label_create(row);
            lv_obj_set_style_text_color(tick, color(UI_ACCENT), 0);
            lv_label_set_text(tick, LV_SYMBOL_OK);
            lv_obj_align(tick, LV_ALIGN_RIGHT_MID, 0, 0);
        }
        lv_obj_add_event_cb(row, close_profiles, LV_EVENT_CLICKED, (void *)(uintptr_t)(i + 1));
    }
}

static void confirm(lv_event_t *event)
{
    report(td_confirm(&deck, lv_event_get_user_data(event) != NULL));
    lv_async_call(render, NULL);
}

static void close_rename(void *unused)
{
    (void)unused;
    lv_obj_delete(rename_overlay);
    rename_overlay = NULL;
    render(NULL);
}

static void finish_rename(lv_event_t *event)
{
    const char *name = lv_textarea_get_text(page_field);
    if (lv_event_get_code(event) == LV_EVENT_READY && name[0]) {
        char *saved = page_names[deck.profile][deck.page];
        if (strlen(name) < sizeof(page_names[0][0])) {
            strcpy(saved, name);
            if (settings_ready) {
                char key[16];
                page_key(key, sizeof(key), deck.profile, deck.page);
                esp_err_t result = nvs_set_str(settings, key, saved);
                if (result == ESP_OK)
                    result = nvs_commit(settings);
                if (result != ESP_OK)
                    ESP_LOGW("touchdeck", "Could not save page name: %s", esp_err_to_name(result));
            }
        }
    }
    lv_async_call(close_rename, NULL);
}

static void rename_page(lv_event_t *event)
{
    if (deck.pending.kind != TD_NONE || rename_overlay || deck.standby)
        return;
    (void)event;
    td_cancel(&deck);
    rename_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(rename_overlay, 1024, 600);
    lv_obj_set_style_bg_color(rename_overlay, color(0x101722), 0);
    lv_obj_set_style_border_width(rename_overlay, 0, 0);
    lv_obj_clear_flag(rename_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *heading = lv_label_create(rename_overlay);
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_20, 0);
    lv_label_set_text(heading, "Rename page   " LV_SYMBOL_OK " saves,  " LV_SYMBOL_KEYBOARD " cancels");
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 8);
    page_field = lv_textarea_create(rename_overlay);
    lv_textarea_set_one_line(page_field, true);
    lv_textarea_set_max_length(page_field, 36);
    lv_textarea_set_text(page_field, page_name(deck.page));
    lv_obj_set_width(page_field, 650);
    lv_obj_align(page_field, LV_ALIGN_TOP_MID, 0, 56);

    lv_obj_t *keyboard = lv_keyboard_create(rename_overlay);
    lv_obj_set_size(keyboard, 990, 350);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_keyboard_set_textarea(keyboard, page_field);
    lv_obj_add_event_cb(keyboard, finish_rename, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, finish_rename, LV_EVENT_CANCEL, NULL);
}

static void close_tile_editor(void *unused)
{
    (void)unused;
    lv_obj_delete(tile_editor);
    tile_editor = NULL;
    render(NULL);
}

static void finish_tile_edit(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_READY) {
        const char *title = lv_textarea_get_text(tile_field);
        bool confirm = lv_obj_has_state(tile_confirm, LV_STATE_CHECKED);
        if (!td_config_update_tile(&deck, editing_bar, editing_tile, title, confirm)) {
            lv_label_set_text(tile_error, "Enter a shorter label or free space in Studio.");
            return;
        }
        if (!td_config_load(&deck)) {
            lv_label_set_text(tile_error, "Saved. Restart to apply.");
            return;
        }
        td_cancel(&deck);
    }
    lv_async_call(close_tile_editor, NULL);
}

static void edit_tile(const TdTile *tile)
{
    if (!tile || tile_editor)
        return;
    const TdProfile *profile = &deck.profiles[deck.profile];
    const TdPage *page = &profile->pages[deck.page];
    bool found = false;
    for (size_t i = 0; i < page->tile_count; ++i) {
        if (&page->tiles[i] == tile) {
            editing_bar = false;
            editing_tile = i;
            found = true;
        }
    }
    if (!found && profile->bottom_bar) {
        for (size_t i = 0; i < profile->bottom_bar->tile_count; ++i) {
            if (&profile->bottom_bar->tiles[i] == tile) {
                editing_bar = true;
                editing_tile = i;
                found = true;
            }
        }
    }
    if (!found)
        return;
    tile_editor = lv_obj_create(lv_layer_top());
    lv_obj_set_size(tile_editor, 1024, 600);
    lv_obj_clear_flag(tile_editor, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *heading = lv_label_create(tile_editor);
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_20, 0);
    lv_label_set_text(heading, "Edit button   " LV_SYMBOL_OK " saves,  " LV_SYMBOL_KEYBOARD " cancels");
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 24, 30);
    tile_field = lv_textarea_create(tile_editor);
    lv_textarea_set_one_line(tile_field, true);
    lv_textarea_set_max_length(tile_field, 47);
    lv_textarea_set_text(tile_field, tile->label);
    lv_obj_set_width(tile_field, 560);
    lv_obj_align(tile_field, LV_ALIGN_TOP_RIGHT, -24, 20);
    tile_confirm = lv_checkbox_create(tile_editor);
    lv_checkbox_set_text(tile_confirm, "Require confirmation");
    if (tile->confirm)
        lv_obj_add_state(tile_confirm, LV_STATE_CHECKED);
    lv_obj_align(tile_confirm, LV_ALIGN_TOP_MID, 0, 92);
    tile_error = lv_label_create(tile_editor);
    lv_label_set_text(tile_error, "");
    lv_obj_align(tile_error, LV_ALIGN_TOP_MID, 0, 140);
    lv_obj_t *keyboard = lv_keyboard_create(tile_editor);
    lv_obj_set_size(keyboard, 985, 350);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_keyboard_set_textarea(keyboard, tile_field);
    lv_obj_add_event_cb(keyboard, finish_tile_edit, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, finish_tile_edit, LV_EVENT_CANCEL, NULL);
}

static void switch_edit(lv_event_t *event)
{
    (void)event;
    if (deck.pending.kind != TD_NONE)
        return;
    td_usb_cancel();
    td_set_context(&deck, !deck.editing, td_usb_ready(), false);
    lv_async_call(render, NULL);
}

static void draw_bitmap(lv_event_t *event)
{
    const char *bits = lv_event_get_user_data(event);
    lv_obj_t *icon = lv_event_get_target(event);
    lv_area_t bounds;
    lv_obj_get_coords(icon, &bounds);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = color(0xa9d5ff);
    paint.bg_opa = LV_OPA_COVER;
    for (int i = 0; i < 144; ++i) {
        char ch = bits[i / 4];
        int nibble = ch <= '9' ? ch - '0' : ch - 'a' + 10;
        if (!(nibble & (8 >> (i % 4))))
            continue;
        int x = bounds.x1 + (i % 12) * 2;
        int y = bounds.y1 + (i / 12) * 2;
        lv_area_t pixel = {x,y,x+1,y+1};
        lv_draw_rect(lv_event_get_layer(event), &paint, &pixel);
    }
}

/* Icon fonts: Material Design Icons and Simple Icons, kept as TrueType in the "icons" flash partition
   (packed by pack_icons.py) and drawn at any size by TinyTTF. They are read straight from flash, so
   they take no PSRAM; flash is only written from this (LVGL) task, never while it draws. */
enum { ICON_MDI, ICON_BRANDS, ICON_SETS };
static const uint8_t *icon_ttf[ICON_SETS];
static size_t icon_ttf_size[ICON_SETS];

static void map_icon_fonts(void)
{
    static bool tried;
    if (tried)
        return;
    tried = true;
    const esp_partition_t *part = esp_partition_find_first(0x40, 0x02, "icons");
    const void *base;
    esp_partition_mmap_handle_t handle;
    if (!part || esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &base, &handle) != ESP_OK) {
        ESP_LOGE("touchdeck", "Icon fonts missing: reflash the firmware");
        return;
    }
    const uint8_t *data = base;
    uint32_t mdi, brands;
    memcpy(&mdi, data + 4, 4);
    memcpy(&brands, data + 8, 4);
    if (memcmp(data, "TDIF", 4) || 12 + (uint64_t)mdi + brands > part->size) {
        ESP_LOGE("touchdeck", "Icon fonts invalid: reflash the firmware");
        return;
    }
    icon_ttf[ICON_MDI] = data + 12;
    icon_ttf_size[ICON_MDI] = mdi;
    icon_ttf[ICON_BRANDS] = data + 12 + mdi;
    icon_ttf_size[ICON_BRANDS] = brands;
}

/* One TinyTTF font per icon set and size, created on first use and kept. */
static const lv_font_t *icon_font(int set, int size)
{
    static struct {int set, size; lv_font_t *font;} fonts[24];
    static size_t count;
    for (size_t i = 0; i < count; ++i)
        if (fonts[i].set == set && fonts[i].size == size)
            return fonts[i].font;
    map_icon_fonts();
    if (!icon_ttf[set] || count == sizeof(fonts)/sizeof(fonts[0]))
        return NULL;
    lv_font_t *font = lv_tiny_ttf_create_data_ex(icon_ttf[set], icon_ttf_size[set], size,
                                                 LV_FONT_KERNING_NONE, 48);
    if (font)
        fonts[count++] = (typeof(fonts[0])){set, size, font};
    return font;
}

/* Icon of a tile: "md:<hex>" (Material Design Icons), "si:<hex>" (Simple Icons brands) or one of the
   original built-in names. Writes the UTF-8 glyph into out and returns its set, or -1 for text icons. */
static int material_icon(const char *icon, char out[5])
{
    static const struct {const char *id; uint32_t code;} legacy[] = {
        {"folder", 0xf024b}, {"mic", 0xf036c}, {"windows", 0xf10ac}, {"search", 0xf0349},
        {"lock", 0xf033e}, {"copy", 0xf018f}, {"paste", 0xf0192}, {"code", 0xf0174},
        {"undo", 0xf054c}, {"audio", 0xf075a}
    };
    uint32_t code = 0;
    bool brand = !strncmp(icon, "si:", 3);
    if ((brand || !strncmp(icon, "md:", 3)) && strlen(icon) <= 9 && icon[3] &&
        strspn(icon + 3, "0123456789abcdef") == strlen(icon + 3))
        code = strtoul(icon + 3, NULL, 16);
    for (size_t i = 0; !code && i < sizeof(legacy)/sizeof(legacy[0]); ++i)
        if (!strcmp(icon, legacy[i].id))
            code = legacy[i].code;
    if (brand) {
        if (code < 0xe000 || code > 0xf8ff)
            return -1;
        out[0] = 0xe0 | code >> 12; out[1] = 0x80 | (code >> 6 & 0x3f); out[2] = 0x80 | (code & 0x3f); out[3] = 0;
        return ICON_BRANDS;
    }
    if (code < 0xf0000 || code > 0xfffff)
        return -1;
    out[0] = 0xf0 | code >> 18; out[1] = 0x80 | (code >> 12 & 0x3f);
    out[2] = 0x80 | (code >> 6 & 0x3f); out[3] = 0x80 | (code & 0x3f); out[4] = 0;
    return ICON_MDI;
}

/* Largest of a few fixed sizes that fits: few distinct sizes keep the glyph caches small. */
static int icon_size_for(int limit)
{
    static const int sizes[] = {112, 96, 80, 64, 56, 48, 40, 32, 28, 24};
    for (size_t i = 0; i < sizeof(sizes)/sizeof(sizes[0]); ++i)
        if (sizes[i] <= limit)
            return sizes[i];
    return 24;
}

/* 0 off, 1 running, 2 on but paused (USB not ready or layout editing). */
static int activity_state(void)
{
    return !activity_on ? 0 : td_usb_ready() && !deck.editing && !sleep_pause ? 1 : 2;
}

static void badge(lv_obj_t *object, const char *text, uint32_t bg, uint32_t fg)
{
    lv_obj_t *badge = lv_label_create(object);
    lv_label_set_text(badge, text);
    lv_obj_set_style_text_font(badge, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(badge, color(fg), 0);
    lv_obj_set_style_bg_color(badge, color(bg), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 8, 0);
    lv_obj_set_style_pad_hor(badge, 8, 0);
    lv_obj_set_style_pad_ver(badge, 2, 0);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, 0);
}

/* Toggle-style tile: a coloured outline and a state badge. */
static void style_toggle(lv_obj_t *object, const char *text, uint32_t tint, uint32_t fg, uint32_t fill)
{
    if (fill) {
        lv_obj_set_style_bg_color(object, color(fill), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(object, 0), color(0xf2f1e9), 0);
    }
    lv_obj_set_style_border_width(object, fill || tint == AMBER ? 3 : 0, 0);
    lv_obj_set_style_border_color(object, color(tint), 0);
    badge(object, text, tint, fg);
}

static void style_activity(lv_obj_t *object)
{
    switch (activity_state()) {
    case 1: style_toggle(object, "ON", ACCENT, 0x06231d, 0x1d5c50); break;
    case 2: style_toggle(object, "PAUSED", AMBER, 0x2b1d05, 0); break;
    default: style_toggle(object, "OFF", 0x3a4651, 0xc9d3dc, 0); break;
    }
}

static int speaker_state(void)
{
    return td_usb_ready() ? td_host_speaker_led() : -1;
}

static int mic_state(void)
{
    if (!td_usb_ready())
        return -1;
    return mic_trusted ? td_host_mic_led() : -1;
}

static void style_mic(lv_obj_t *object)
{
    int mute = mic_state();
    if (mute == 1)
        style_toggle(object, "MUTED", DANGER, 0x2b0a0a, 0x5a2328);
    else if (mute == 0)
        style_toggle(object, "LIVE", 0x3a4651, 0xc9d3dc, 0);
}

/* Speaker mute as reported by the host; tiles bound to the Mute media key show it. */
static void style_mute(lv_obj_t *object)
{
    int mute = speaker_state();
    if (mute == 1)
        style_toggle(object, "MUTED", DANGER, 0x2b0a0a, 0x5a2328);
    else if (mute == 0)
        style_toggle(object, "SOUND ON", 0x3a4651, 0xc9d3dc, 0);
}

static bool needs_usb(TdAction action)
{
    return action.kind == TD_KEYBOARD || action.kind == TD_MEDIA || action.kind == TD_MACRO ||
           action.kind == TD_SLEEP || action.kind == TD_POWER_OFF;
}

/* WCAG relative luminance of a 0xRRGGBB colour. */
static float luminance(uint32_t rgb)
{
    float total = 0;
    const float weights[] = {0.2126f, 0.7152f, 0.0722f};
    for (int i = 0; i < 3; ++i) {
        float c = ((rgb >> (16 - 8 * i)) & 0xff) / 255.0f;
        c = c <= 0.03928f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
        total += weights[i] * c;
    }
    return total;
}

/* Light or dark text, whichever has the higher contrast on the given background. */
static uint32_t readable_on(uint32_t background)
{
    const uint32_t light = 0xf7f7f2, dark = 0x14191c;
    float b = luminance(background);
    float with_light = (luminance(light) + 0.05f) / (b + 0.05f);
    float with_dark = (b + 0.05f) / (luminance(dark) + 0.05f);
    return with_light >= with_dark ? light : dark;
}

/* Label and icon of a tile. Tall tiles: icon centred with the label under it. One-row tiles: icon
   on the left, label beside it. "Icon only": a large centred icon. No icon: the label centred.
   Icons are sized to the tile. */
static void layout_tile(lv_obj_t *object, const TdTile *tile, int width_px, int height_px, uint32_t tint,
                        uint32_t text)
{
    lv_obj_t *caption = lv_obj_get_child(object, 0);
    const int inner_w = width_px - lv_obj_get_style_pad_left(object, 0) - lv_obj_get_style_pad_right(object, 0);
    const int inner_h = height_px - lv_obj_get_style_pad_top(object, 0) - lv_obj_get_style_pad_bottom(object, 0);
    const bool big_text = inner_w >= 280 && inner_h >= 150;
    const int line_h = big_text ? 30 : 24, gap = 6;
    const bool label_shown = tile->appearance != 2;
    lv_obj_set_style_text_color(caption, color(text), 0);
    lv_obj_set_style_text_font(caption, big_text ? &lv_font_montserrat_24 : &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
    lv_obj_set_width(caption, inner_w);
    lv_obj_set_height(caption, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(caption, line_h, 0);
    if (!label_shown)
        lv_obj_add_flag(caption, LV_OBJ_FLAG_HIDDEN);

    /* Build the icon, if any, and note its size. */
    lv_obj_t *icon = NULL;
    int icon_px = 0;
    const bool stacked = !label_shown || inner_h >= 2 * line_h + gap + 8;
    char glyph[5];
    int set = tile->appearance != 1 && tile->icon ? material_icon(tile->icon, glyph) : -1;
    if (tile->appearance != 1 && tile->icon && tile->icon[0] == '@' && strlen(tile->icon) == 37 &&
        strspn(tile->icon + 1, "0123456789abcdef") == 36) {
        icon = lv_obj_create(object);
        lv_obj_remove_style_all(icon);
        lv_obj_set_size(icon, 24, 24);
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(icon, draw_bitmap, LV_EVENT_DRAW_MAIN, (void *)(tile->icon + 1));
        icon_px = 24;
    } else if (set >= 0) {
        int limit = !label_shown ? (inner_w < inner_h ? inner_w : inner_h) * 3 / 4
                  : stacked ? (inner_w * 3 / 5 < inner_h - line_h - gap ? inner_w * 3 / 5 : inner_h - line_h - gap)
                  : (inner_h < 44 ? inner_h : 44);
        icon_px = icon_size_for(limit);
        const lv_font_t *font = icon_font(set, icon_px);
        if (font) {
            icon = lv_label_create(object);
            lv_obj_set_style_text_font(icon, font, 0);
            lv_label_set_text(icon, glyph);
        }
    } else if (tile->appearance != 1 && tile->icon && strncmp(tile->icon, "mi:", 3)) {
        icon = lv_label_create(object);   /* a short text used as the icon */
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_24, 0);
        lv_label_set_text(icon, tile->icon);
        icon_px = 28;
    }
    if (icon)
        lv_obj_set_style_text_color(icon, color(tint), 0);

    if (!icon) {
        /* Label only: centred, wrapping onto as many lines as fit. */
        int lines = inner_h / line_h;
        lv_obj_set_style_max_height(caption, (lines < 1 ? 1 : lines > 3 ? 3 : lines) * line_h, 0);
        lv_obj_center(caption);
    } else if (!label_shown) {
        lv_obj_center(icon);
    } else if (stacked) {
        int top = (inner_h - icon_px - gap - line_h) / 2;
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_align(caption, LV_ALIGN_TOP_MID, 0, top + icon_px + gap);
    } else {
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_set_width(caption, inner_w - icon_px - 10);
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(caption, LV_ALIGN_LEFT_MID, icon_px + 10, 0);
    }
}

static void render_tiles(const TdPage *page, int top, int row_height)
{
    for (size_t index = 0; index < page->tile_count; ++index) {
        const TdTile *tile = &page->tiles[index];
        lv_obj_t *object = button(tile->label, 16 + 100 * tile->x,
                                  top + row_height * tile->y,
                                  100 * tile->width - 8, row_height * tile->height - 8);
        const int width_px = 100 * tile->width - 8, height_px = row_height * tile->height - 8;
        const TdTheme *theme = td_config_theme();
        /* Confirmation and page buttons keep their tint only on the stock button colour. */
        bool stock = theme->button == 0x252d33;
        bool large = theme->highlight_large && tile->width >= 4 && tile->height >= 3 && !tile->background;
        uint32_t fill = large ? theme->large_button : tile->confirm && stock ? 0x392d2c :
                        tile->tap.kind == TD_PAGE && stock ? 0x273b39 : theme->button;
        if (tile->background)
            fill = strtoul(tile->background + 1, NULL, 16);
        /* On a custom button colour, label and default icon use whichever of light or dark text
           reads better on it; theme buttons use the theme's colours. */
        uint32_t text = tile->background ? readable_on(fill) : large ? theme->large_text : theme->text;
        uint32_t tint = tile->icon_color ? strtoul(tile->icon_color + 1, NULL, 16) :
                        tile->background || large ? text : tile->confirm ? 0xffaa8d : theme->icon;
        lv_obj_set_style_bg_color(object, color(fill), 0);
        lv_obj_set_style_bg_color(object, color(mix(fill, text, 50)), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(object, 0, 0);
        lv_obj_set_style_radius(object, 17, 0);
        lv_obj_set_style_pad_all(object, 8, 0);
        layout_tile(object, tile, width_px, height_px, tint, text);
        lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
        if (tile->tap.kind == TD_ACTIVITY || tile->hold.kind == TD_ACTIVITY)
            style_activity(object);
        else if (tile->tap.kind == TD_MEDIA && tile->tap.value == 0xe2)
            style_mute(object);
        else if (tile->tap.kind == TD_MEDIA && tile->tap.value == TD_MEDIA_MIC_MUTE)
            style_mic(object);
        else if (tile->tap.kind == TD_PAGE || tile->tap.kind == TD_PROFILE) {
            lv_obj_t *glyph = lv_label_create(object);
            lv_obj_set_style_text_color(glyph, color(tile->background || large ? text : theme->icon), 0);
            lv_label_set_text(glyph, tile->tap.kind == TD_PAGE ? LV_SYMBOL_RIGHT : LV_SYMBOL_LOOP);
            lv_obj_align(glyph, LV_ALIGN_TOP_RIGHT, 0, 2);
        }
        if (tile->hold.kind != TD_NONE) {
            /* Corner dot: this button also does something on a long press. */
            lv_obj_t *dot = lv_obj_create(object);
            lv_obj_remove_style_all(dot);
            lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(dot, 10, 10);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(dot, color(DIM), 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_align(dot, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        }
        if (!deck.editing && needs_usb(tile->tap) && !td_usb_ready())
            lv_obj_set_style_opa(object, LV_OPA_50, 0);
        add_gesture(object, tile);
    }
}

static void switch_usb(lv_event_t *event)
{
    (void)event;
    if (td_usb_active()) {
        if (settings_ready && nvs_set_u8(settings, "serial_next", 1) == ESP_OK)
            nvs_commit(settings);
        esp_restart();
    }
    if (td_usb_enable())
        lv_async_call(render, NULL);
    else
        toast("USB setup failed", true);
}


static char *export_layout(void)
{
    TdPage pages[TD_PROFILE_LIMIT][TD_PAGE_LIMIT];
    TdProfile profiles[TD_PROFILE_LIMIT];
    TouchDeck studio_deck = deck;
    for (size_t p = 0; p < deck.profile_count; ++p) {
        profiles[p] = deck.profiles[p];
        profiles[p].pages = pages[p];
        for (size_t page = 0; page < profiles[p].page_count; ++page) {
            pages[p][page] = deck.profiles[p].pages[page];
            if (page_names[p][page][0])
                pages[p][page].name = page_names[p][page];
        }
    }
    studio_deck.profiles = profiles;
    return td_config_export(&studio_deck);
}


static void wake_screen(lv_event_t *event)
{
    (void)event;
    if (usb_sleep)
        return;
    last_touch = lv_tick_get();
    no_host_dark = false;
    no_host_since = 0;
    sleep_pause = false;
    td_set_context(&deck, false, td_usb_ready(), false);
    waveshare_rgb_lcd_backlight_on();
    lv_obj_delete_async(wake_layer);
    wake_layer = NULL;
}

static void cover_screen(void)
{
    if (wake_layer)
        return;
    wake_layer = lv_obj_create(lv_layer_top());
    lv_obj_set_size(wake_layer, 1024, 600);
    lv_obj_clear_flag(wake_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(wake_layer, color(0x060b14), 0);
    clock_label = lv_label_create(wake_layer);
    lv_obj_set_style_text_font(clock_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(clock_label, color(0xc3d6eb), 0);
    lv_label_set_text(clock_label, "Tap to wake");
    lv_obj_center(clock_label);
    clock_read_at = lv_tick_get() - 30000;
    lv_obj_add_event_cb(wake_layer, wake_screen, LV_EVENT_CLICKED, NULL);
}

static void refresh_usb(lv_timer_t *timer)
{
    (void)timer;
    if (settings_open || rename_overlay || profile_picker || tile_editor)
        return;
    bool ready = td_usb_ready();
    int state = activity_state();
    if (state == 1 && lv_tick_elaps(activity_sent_at) >= td_config_activity_seconds() * 1000) {
        activity_sent_at = lv_tick_get();
        td_activity_report();
    }
    if (!ready) {
        mic_trusted = false;
        mic_differ_since = 0;
    } else if (!mic_trusted) {
        /* Trust the host's mic LED once it has differed from the speaker LED (or the speaker LED
           is absent) for 1.5 s; brief differences while the host updates both are ignored. */
        int mic = td_host_mic_led(), speaker = td_host_speaker_led();
        if (mic >= 0 && speaker != mic) {
            if (!mic_differ_since)
                mic_differ_since = lv_tick_get() | 1;
            else if (lv_tick_elaps(mic_differ_since) >= 1500)
                mic_trusted = true;
        } else {
            mic_differ_since = 0;
        }
    }
    int shown = state | ready << 2 | td_usb_active() << 3 | (speaker_state() + 1) << 4 |
                (mic_state() + 1) << 6 | mic_trusted << 8;
    if (shown != header_shown) {
        header_shown = shown;
        lv_async_call(render, NULL);
    }
    bool suspended = td_config_follow_usb() && td_usb_is_suspended();
    unsigned timeout = td_config_standby_seconds();
    if (!td_usb_active() || tud_mounted())
        no_host_since = 0;
    if (suspended && !usb_sleep) {
        usb_sleep = true;
        td_set_context(&deck, false, false, true);
        cover_screen();
        waveshare_rgb_lcd_backlight_off();
    } else if (!suspended && usb_sleep) {
        usb_sleep = false;
        sleep_pause = false;
        last_touch = lv_tick_get();
        td_set_context(&deck, deck.editing, ready, false);
        waveshare_rgb_lcd_backlight_on();
        if (wake_layer) {
            lv_obj_delete(wake_layer);
            wake_layer = NULL;
        }
    } else if (td_usb_active() && !tud_mounted()) {
        if (!no_host_since)
            no_host_since = lv_tick_get() | 1;
        else if (!no_host_dark && lv_tick_elaps(no_host_since) >= NO_HOST_MS &&
                 lv_tick_elaps(last_touch) >= NO_HOST_MS) {
            no_host_dark = true;
            td_set_context(&deck, false, false, true);
            cover_screen();
            waveshare_rgb_lcd_backlight_off();
        }
    } else if (no_host_dark) {
        /* A computer connected again: light up. */
        no_host_dark = false;
        no_host_since = 0;
        last_touch = lv_tick_get();
        td_set_context(&deck, false, ready, false);
        waveshare_rgb_lcd_backlight_on();
        if (wake_layer) {
            lv_obj_delete(wake_layer);
            wake_layer = NULL;
        }
    } else if (!deck.standby && timeout && lv_tick_elaps(last_touch) >= timeout * 1000) {
        td_set_context(&deck, false, ready, true);
        cover_screen();
    }
    if (wake_layer && !usb_sleep && lv_tick_elaps(clock_read_at) >= 15000) {
        clock_read_at = lv_tick_get();
        uint8_t reg = 4, time[3];
        if (i2c_master_write_read_device(0, 0x51, &reg, 1, time, sizeof(time),
                                         pdMS_TO_TICKS(80)) == ESP_OK && !(time[0] & 0x80)) {
            unsigned h = (time[2] >> 4) * 10 + (time[2] & 15);
            unsigned m = (time[1] >> 4) * 10 + (time[1] & 15);
            if (h < 24 && m < 60)
                lv_label_set_text_fmt(clock_label, "%02u:%02u", h, m);
        }
    }
    if (deck.usb_ready != ready && !deck.standby) {
        td_set_context(&deck, deck.editing, ready, false);
    }
}

static void toggle_settings(lv_event_t *event)
{
    (void)event;
    td_usb_cancel();
    td_cancel(&deck);
    last_touch = lv_tick_get();
    settings_open = !settings_open;
    lv_async_call(render, NULL);
}

static void layout_from_settings(lv_event_t *event)
{
    settings_open = false;
    switch_edit(event);
}

static void bar_setting(lv_event_t *event)
{
    bool visible = deck.profiles[deck.profile].bottom_bar != NULL;
    unsigned height = td_bar_height(deck.profile);
    unsigned request = (uintptr_t)lv_event_get_user_data(event);
    if (!td_bar_update(&deck, request ? visible : !visible, request ? request : height)) {
        toast("Could not save bottom bar settings", true);
        return;
    }
    lv_async_call(render, NULL);
}

static void section_title(const char *name, int x, int y)
{
    lv_obj_t *label = lv_label_create(screen);
    lv_label_set_text(label, name);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
    lv_obj_set_pos(label, x, y);
}

static void settings_button(const char *label, int x, int y, int width,
                            lv_event_cb_t callback, uintptr_t value)
{
    lv_obj_t *control = button(label, x, y, width, 56);
    lv_obj_add_event_cb(control, callback, LV_EVENT_CLICKED, (void *)value);
}

/* ---------- on-device settings ---------- */
enum { TAB_LAYOUT, TAB_DISPLAY, TAB_DEVICE, TAB_ABOUT, TAB_COUNT };
static unsigned settings_tab;
static uint32_t update_armed_at;

/* Same presets as Studio's Theme menu. */
static const struct { const char *name; TdTheme theme; } theme_presets[] = {
    {"Teal",     {0x121718, 0x252d33, 0xf2f1e9, 0x5fd4bd, 0xb3d7bd, 0x182d24, false}},
    {"Classic",  {0x121718, 0x252d33, 0xf2f1e9, 0xb8d5cb, 0xb3d7bd, 0x182d24, true}},
    {"Midnight", {0x0b0f1a, 0x1a2133, 0xe8ecf5, 0x8ab4ff, 0x8ab4ff, 0x0b1430, false}},
    {"Ember",    {0x15110e, 0x2a221c, 0xf5ece1, 0xf0b35a, 0xf0b35a, 0x2a1a05, false}},
    {"Graphite", {0x0e0e0f, 0x232325, 0xf2f2f2, 0xd6d6d6, 0xe6e6e6, 0x161616, false}},
};

static bool same_theme(const TdTheme *a, const TdTheme *b)
{
    return a->screen == b->screen && a->button == b->button && a->text == b->text && a->icon == b->icon &&
           a->large_button == b->large_button && a->large_text == b->large_text &&
           a->highlight_large == b->highlight_large;
}

static void small_label(const char *text, int x, int y, uint32_t rgb)
{
    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(label, color(rgb), 0);
    lv_label_set_text(label, text);
    lv_obj_set_pos(label, x, y);
}

/* A settings button that shows a tick and the theme accent when it is the current choice. */
static void choice_button(const char *name, bool chosen, int x, int y, int width,
                          lv_event_cb_t callback, uintptr_t value)
{
    char text[48];
    snprintf(text, sizeof(text), "%s%s", chosen ? LV_SYMBOL_OK "  " : "", name);
    lv_obj_t *control = button(text, x, y, width, 52);
    if (chosen) {
        lv_obj_set_style_bg_color(control, color(UI_CURRENT), 0);
        lv_obj_set_style_border_color(control, color(UI_ACCENT), 0);
        lv_obj_set_style_text_color(control, color(UI_ACCENT), 0);
    }
    lv_obj_add_event_cb(control, callback, LV_EVENT_CLICKED, (void *)value);
}

static void settings_saved(bool ok)
{
    if (!ok)
        toast("Could not save the setting", true);
    lv_async_call(render, NULL);
}

static void pick_settings_tab(lv_event_t *event)
{
    settings_tab = (uintptr_t)lv_event_get_user_data(event);
    update_armed_at = 0;
    lv_async_call(render, NULL);
}

static void pick_standby(lv_event_t *event)
{
    unsigned seconds = (uintptr_t)lv_event_get_user_data(event);
    settings_saved(td_config_set_device(&deck, "standbySeconds", cJSON_CreateNumber(seconds)));
}

static void pick_follow(lv_event_t *event)
{
    bool on = (uintptr_t)lv_event_get_user_data(event);
    settings_saved(td_config_set_device(&deck, "followUsb", cJSON_CreateBool(on)));
}

static void pick_theme(lv_event_t *event)
{
    const TdTheme *t = &theme_presets[(uintptr_t)lv_event_get_user_data(event)].theme;
    cJSON *theme = cJSON_CreateObject();
    const struct { const char *key; uint32_t value; } colours[] = {
        {"screen", t->screen}, {"button", t->button}, {"text", t->text}, {"icon", t->icon},
        {"largeButton", t->large_button}, {"largeText", t->large_text}};
    for (size_t i = 0; i < sizeof(colours) / sizeof(colours[0]); ++i) {
        char hex[8];
        snprintf(hex, sizeof(hex), "#%06lx", (unsigned long)colours[i].value);
        cJSON_AddStringToObject(theme, colours[i].key, hex);
    }
    cJSON_AddBoolToObject(theme, "highlightLarge", t->highlight_large);
    settings_saved(td_config_set_device(&deck, "theme", theme));
}

static void pick_activity(lv_event_t *event)
{
    unsigned seconds = (uintptr_t)lv_event_get_user_data(event);
    settings_saved(td_config_set_device(&deck, "activitySeconds", cJSON_CreateNumber(seconds)));
}

/* Startup: 0 = last used page, 1 = a fixed profile and page (kept in NVS, not in the layout). */
static void pick_startup(lv_event_t *event)
{
    bool fixed = (uintptr_t)lv_event_get_user_data(event);
    esp_err_t result = settings_ready ? nvs_set_u8(settings, "start", fixed) : ESP_FAIL;
    if (result == ESP_OK && fixed)
        result = nvs_set_u8(settings, "sprofile", deck.profile);
    if (result == ESP_OK && fixed)
        result = nvs_set_u8(settings, "spage", deck.page);
    if (result == ESP_OK)
        result = nvs_commit(settings);
    settings_saved(result == ESP_OK);
}

static void restart_now(lv_timer_t *timer)
{
    (void)timer;
    esp_restart();
}

static void restart_deck(lv_event_t *event)
{
    (void)event;
    toast("Restarting...", false);
    lv_timer_t *later = lv_timer_create(restart_now, 500, NULL);
    if (later)
        lv_timer_set_repeat_count(later, 1);
}

static void reboot_to_download(lv_timer_t *timer);

/* Needs two taps within 4 s: the deck stays in update mode until flashed or unplugged. */
static void enter_update_mode(lv_event_t *event)
{
    (void)event;
    if (!update_armed_at || lv_tick_elaps(update_armed_at) > 4000) {
        update_armed_at = lv_tick_get();
        lv_async_call(render, NULL);
        return;
    }
    lv_obj_clean(screen);
    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(label, "Firmware update mode\n\nRun the deploy script now.\nUnplug and replug the TouchDeck to cancel.");
    lv_obj_center(label);
    lv_timer_t *later = lv_timer_create(reboot_to_download, 600, NULL);
    if (later)
        lv_timer_set_repeat_count(later, 1);
}

static void render_settings_layout(void)
{
    const TdProfile *profile = &deck.profiles[deck.profile];
    char title[96];
    snprintf(title, sizeof(title), "%s  /  Bottom bar", profile->name);
    section_title(title, 24, 96);
    choice_button(profile->bottom_bar ? "Visible" : "Hidden", profile->bottom_bar != NULL, 24, 140, 200, bar_setting, 0);
    if (profile->bottom_bar) {
        const unsigned heights[] = {54, 72, 96};
        const char *names[] = {"Compact", "Standard", "Large"};
        for (int i = 0; i < 3; ++i)
            choice_button(names[i], td_bar_height(deck.profile) == heights[i], 244 + 176 * i, 140, 160,
                          bar_setting, heights[i]);
    }
    section_title("Customization", 24, 226);
    settings_button("Edit layout", 24, 270, 230, layout_from_settings, 0);
    settings_button("Rename page", 270, 270, 230, rename_page, 0);

    section_title("After a restart, show", 24, 362);
    uint8_t fixed = 0, start_profile = 0, start_page = 0;
    if (settings_ready) {
        nvs_get_u8(settings, "start", &fixed);
        nvs_get_u8(settings, "sprofile", &start_profile);
        nvs_get_u8(settings, "spage", &start_page);
    }
    choice_button("Last used page", !fixed, 24, 406, 260, pick_startup, 0);
    bool here = fixed && start_profile == deck.profile && start_page == deck.page;
    char name[96];
    snprintf(name, sizeof(name), "This page (%s / %s)", profile->name, page_name(deck.page));
    choice_button(name, here, 300, 406, 480, pick_startup, 1);
    if (fixed && !here && start_profile < deck.profile_count &&
        start_page < deck.profiles[start_profile].page_count) {
        char note[96];
        snprintf(note, sizeof(note), "Currently: %s / %s", deck.profiles[start_profile].name,
                 deck.profiles[start_profile].pages[start_page].name);
        small_label(note, 300, 466, UI_DIM);
    }
}

static void render_settings_display(void)
{
    section_title("Turn the screen off after", 24, 96);
    const unsigned standby[] = {0, 60, 300, 900, 1800, 3600};
    const char *names[] = {"Never", "1 min", "5 min", "15 min", "30 min", "1 hour"};
    for (int i = 0; i < 6; ++i)
        choice_button(names[i], td_config_standby_seconds() == standby[i], 24 + 164 * i, 140, 152,
                      pick_standby, standby[i]);
    section_title("When the computer sleeps", 24, 226);
    choice_button("Turn the screen off", td_config_follow_usb(), 24, 270, 300, pick_follow, 1);
    choice_button("Keep it on", !td_config_follow_usb(), 340, 270, 220, pick_follow, 0);
    section_title("Theme", 24, 362);
    for (size_t i = 0; i < sizeof(theme_presets) / sizeof(theme_presets[0]); ++i) {
        lv_obj_t *swatch = lv_obj_create(screen);
        lv_obj_remove_style_all(swatch);
        lv_obj_clear_flag(swatch, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(swatch, 24 + 196 * i, 470);
        lv_obj_set_size(swatch, 180, 10);
        lv_obj_set_style_radius(swatch, 5, 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(swatch, color(theme_presets[i].theme.icon), 0);
        choice_button(theme_presets[i].name, same_theme(T, &theme_presets[i].theme), 24 + 196 * i, 406, 180,
                      pick_theme, i);
    }
    small_label("Custom colours: Studio > Device settings > Theme", 24, 500, UI_DIM);
}

static void render_settings_device(void)
{
    section_title("Mouse activity: nudge every", 24, 96);
    const unsigned every[] = {15, 30, 60, 240};
    const char *names[] = {"15 s", "30 s", "1 min", "4 min"};
    for (int i = 0; i < 4; ++i)
        choice_button(names[i], td_config_activity_seconds() == every[i], 24 + 176 * i, 140, 160,
                      pick_activity, every[i]);
    section_title("USB", 24, 226);
    settings_button(td_usb_active() ? "USB recovery" : "Enable USB", 24, 270, 230, switch_usb, 0);
    section_title("Restart", 24, 362);
    settings_button(LV_SYMBOL_REFRESH "  Restart TouchDeck", 24, 406, 300, restart_deck, 0);
    bool armed = update_armed_at && lv_tick_elaps(update_armed_at) <= 4000;
    lv_obj_t *update = button(armed ? "Tap again to confirm" : LV_SYMBOL_DOWNLOAD "  Firmware update mode",
                              340, 406, 330, 52);
    if (armed)
        lv_obj_set_style_bg_color(update, color(0x5a2328), 0);
    lv_obj_add_event_cb(update, enter_update_mode, LV_EVENT_CLICKED, NULL);
    small_label("Only needed if the deploy script cannot reach the TouchDeck.", 340, 466, UI_DIM);
}

static void render_settings_about(void)
{
    const esp_app_desc_t *app = esp_app_get_description();
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    uint32_t up = lv_tick_get() / 1000;
    size_t used = td_config_size(&deck);
    const char *usb = !td_usb_active() ? "USB disabled" : td_usb_ready() ? "Connected to a computer" :
                      td_usb_is_suspended() ? "Computer asleep" : "No computer connected";
    char rows[7][96];
    snprintf(rows[0], sizeof(rows[0]), "Firmware built %s %s (ESP-IDF %s)", app->date, app->time, app->idf_ver);
    snprintf(rows[1], sizeof(rows[1]), "%s", usb);
    snprintf(rows[2], sizeof(rows[2]), "Layout uses %u.%u of %u.%u kB",
             (unsigned)(used / 1000), (unsigned)(used % 1000 / 100), TD_CONFIG_LIMIT / 1000, TD_CONFIG_LIMIT % 1000 / 100);
    snprintf(rows[3], sizeof(rows[3]), "Free memory: %u kB internal, %u kB PSRAM",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    snprintf(rows[4], sizeof(rows[4]), "Serial number %02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(rows[5], sizeof(rows[5]), "Running for %luh %02lum", (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60));
    const char *theme_name = "Custom";
    for (size_t i = 0; i < sizeof(theme_presets) / sizeof(theme_presets[0]); ++i)
        if (same_theme(T, &theme_presets[i].theme))
            theme_name = theme_presets[i].name;
    snprintf(rows[6], sizeof(rows[6]), "%u profile%s, %s theme", (unsigned)deck.profile_count,
             deck.profile_count == 1 ? "" : "s", theme_name);
    const char *heads[] = {"Firmware", "Computer", "Layout", "Memory", "Board", "Uptime", "Setup"};
    for (int i = 0; i < 7; ++i) {
        small_label(heads[i], 24, 104 + 58 * i, UI_DIM);
        lv_obj_t *value = lv_label_create(screen);
        lv_obj_set_style_text_font(value, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(value, color(UI_TEXT), 0);
        lv_label_set_text(value, rows[i]);
        lv_obj_set_pos(value, 180, 100 + 58 * i);
    }
}

static void render_settings(void)
{
    section_title("Settings", 24, 22);
    const char *tabs[TAB_COUNT] = {"Layout", "Display", "Device", "About"};
    for (unsigned i = 0; i < TAB_COUNT; ++i)
        choice_button(tabs[i], settings_tab == i, 180 + 156 * i, 12, 144, pick_settings_tab, i);
    settings_button(LV_SYMBOL_LEFT "  Back", 852, 12, 155, toggle_settings, 0);
    switch (settings_tab) {
    case TAB_DISPLAY: render_settings_display(); break;
    case TAB_DEVICE: render_settings_device(); break;
    case TAB_ABOUT: render_settings_about(); break;
    default: render_settings_layout(); break;
    }
}

static void mic_pill(lv_event_t *event)
{
    (void)event;
    pressed_obj = NULL;
    send_feedback(td_usb_send((TdAction){TD_MEDIA, TD_MEDIA_MIC_MUTE, 0}));
}

static void toggle_activity_pill(lv_event_t *event)
{
    (void)event;
    set_activity(false);
}

/* A status pill in the header, laid out right to left; returns the next free right edge. */
static int pill(int right, const char *text, uint32_t bg, uint32_t fg, lv_event_cb_t callback)
{
    lv_obj_t *object = lv_button_create(screen);
    lv_obj_set_height(object, HEADER_H);
    lv_obj_set_width(object, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(object, 16, 0);
    lv_obj_set_style_radius(object, HEADER_H / 2, 0);
    lv_obj_set_style_shadow_width(object, 0, 0);
    lv_obj_set_style_border_width(object, 0, 0);
    lv_obj_set_style_bg_color(object, color(bg), 0);
    lv_obj_t *label = lv_label_create(object);
    lv_obj_set_style_text_color(label, color(fg), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_update_layout(object);
    int width = lv_obj_get_width(object);
    lv_obj_set_pos(object, right - width, HEADER_Y);
    if (callback)
        lv_obj_add_event_cb(object, callback, LV_EVENT_CLICKED, NULL);
    else
        lv_obj_clear_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return right - width - 8;
}

static int header_pills(int right)
{
    if (!td_usb_active())
        right = pill(right, LV_SYMBOL_USB "  Enable USB", 0x4a3a18, AMBER, switch_usb);
    else if (!td_usb_ready())
        right = pill(right, LV_SYMBOL_USB "  Not connected", 0x4a3a18, AMBER, NULL);
    else {
        if (speaker_state() == 1)
            right = pill(right, LV_SYMBOL_MUTE "  Sound muted", 0x5a2328, 0xffc2c2, NULL);
        if (mic_state() == 1)
            right = pill(right, LV_SYMBOL_MUTE "  Mic muted", 0x5a2328, 0xffc2c2, mic_pill);
    }
    int state = activity_state();
    if (state)
        right = pill(right, state == 1 ? LV_SYMBOL_EYE_OPEN "  Awake" : LV_SYMBOL_EYE_OPEN "  Awake (paused)",
                     state == 1 ? 0x1d5c50 : 0x4a3a18, state == 1 ? 0xbff3e8 : AMBER, toggle_activity_pill);
    return right;
}

/* Page tabs scroll sideways when there are many; the current one is underlined. */
static void render_tabs(const TdProfile *profile, int left, int right)
{
    lv_obj_t *strip = lv_obj_create(screen);
    lv_obj_remove_style_all(strip);
    lv_obj_set_pos(strip, left, HEADER_Y);
    lv_obj_set_size(strip, right - left, HEADER_H);
    lv_obj_set_flex_flow(strip, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(strip, 6, 0);
    lv_obj_set_scroll_dir(strip, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(strip, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *active = NULL;
    for (size_t index = 0; index < profile->page_count; ++index) {
        bool current = index == deck.page;
        lv_obj_t *tab = lv_button_create(strip);
        lv_obj_set_height(tab, HEADER_H);
        lv_obj_set_width(tab, LV_SIZE_CONTENT);
        lv_obj_set_style_min_width(tab, 96, 0);
        lv_obj_set_style_pad_hor(tab, 18, 0);
        lv_obj_set_style_radius(tab, 12, 0);
        lv_obj_set_style_shadow_width(tab, 0, 0);
        lv_obj_set_style_bg_color(tab, color(current ? UI_CURRENT : UI_SURFACE), 0);
        lv_obj_set_style_bg_color(tab, color(UI_PRESSED), LV_STATE_PRESSED);
        lv_obj_set_style_border_side(tab, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(tab, current ? 3 : 0, 0);
        lv_obj_set_style_border_color(tab, color(UI_ACCENT), 0);
        lv_obj_t *label = lv_label_create(tab);
        lv_obj_set_style_text_color(label, color(current ? UI_ACCENT : UI_DIM), 0);
        lv_label_set_text(label, page_name(index));
        lv_obj_center(label);
        lv_obj_add_event_cb(tab, select_page, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
        if (current)
            active = tab;
    }
    if (active) {
        lv_obj_update_layout(strip);
        lv_obj_scroll_to_view(active, LV_ANIM_OFF);
    }
}

static void render_page_dots(const TdProfile *profile)
{
    if (profile->page_count < 2)
        return;
    int x = 512 - ((int)profile->page_count * 18 + 8) / 2;
    for (size_t index = 0; index < profile->page_count; ++index) {
        bool current = index == deck.page;
        lv_obj_t *dot = lv_obj_create(screen);
        lv_obj_remove_style_all(dot);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(dot, current ? 26 : 8, 8);
        lv_obj_set_pos(dot, x, 574);
        lv_obj_set_style_radius(dot, 4, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, color(current ? UI_ACCENT : UI_BORDER), 0);
        x += (current ? 26 : 8) + 10;
    }
}

static void render(void *unused)
{
    (void)unused;
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, color(td_config_theme()->screen), 0);
    lv_obj_set_style_text_color(screen, color(td_config_theme()->text), 0);
    pressed_obj = NULL;
    hold_bar = NULL;
    if (settings_open) { render_settings(); return; }
    const TdProfile *profile = &deck.profiles[deck.profile];

    /* Profile button: name plus a down arrow, so it reads as a menu. */
    lv_obj_t *profile_button = button("", 16, HEADER_Y, 180, HEADER_H);
    lv_obj_set_style_bg_color(profile_button, color(UI_CURRENT), 0);
    lv_obj_set_style_border_width(profile_button, 0, 0);
    lv_obj_t *profile_name = lv_obj_get_child(profile_button, 0);
    lv_obj_set_width(profile_name, 128);
    lv_obj_set_style_text_align(profile_name, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(profile_name, profile->name);
    lv_obj_align(profile_name, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *arrow = lv_label_create(profile_button);
    lv_obj_set_style_text_color(arrow, color(UI_ACCENT), 0);
    lv_label_set_text(arrow, LV_SYMBOL_DOWN);
    lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(profile_button, select_profile, LV_EVENT_CLICKED, NULL);

    lv_obj_t *settings = button(deck.editing ? LV_SYMBOL_OK "  Done editing" : LV_SYMBOL_SETTINGS "  Settings",
                                852, HEADER_Y, 155, HEADER_H);
    lv_obj_add_event_cb(settings, deck.editing ? switch_edit : toggle_settings, LV_EVENT_CLICKED, NULL);
    if (deck.editing) {
        lv_obj_set_style_bg_color(settings, color(mix(T->button, T->icon, 110)), 0);
        lv_obj_set_style_border_width(settings, 0, 0);
    }
    render_tabs(profile, 206, header_pills(844));

    const TdPage *page = &profile->pages[deck.page];
    if (page->tile_count == 0) {
        lv_obj_t *empty = lv_label_create(screen);
        lv_label_set_text(empty, "No shortcuts on this page");
        lv_obj_set_style_text_color(empty, color(0x9db0c9), 0);
        lv_obj_align(empty, LV_ALIGN_CENTER, 0, -16);
    }
    int bar_height = profile->bottom_bar ? (int)td_bar_height(deck.profile) : 0;
    int bar_top = 552 - bar_height;
    render_tiles(page, PAGE_TOP, (bar_top - PAGE_TOP - (bar_height ? 12 : 0)) / 6);
    if (profile->bottom_bar)
        render_tiles(profile->bottom_bar, bar_top, bar_height);   /* on the page background, no strip */
    render_page_dots(profile);
    if (deck.editing) {
        lv_obj_t *hint = lv_label_create(screen);
        lv_obj_set_style_text_color(hint, color(AMBER), 0);
        lv_label_set_text(hint, "Editing layout: drag to move or swap, tap to rename");
        lv_obj_set_pos(hint, 24, 566);
    }
}

static void update_confirmation(lv_timer_t *timer)
{
    (void)timer;
    static lv_obj_t *overlay;
    if (deck.pending.kind == TD_NONE || deck.standby) {
        if (overlay) {
            lv_obj_delete(overlay);
            overlay = NULL;
        }
        return;
    }
    if (overlay)
        return;
    overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
    lv_obj_t *dialog = lv_obj_create(overlay);
    lv_obj_set_size(dialog, 560, 250);
    lv_obj_center(dialog);
    lv_obj_set_style_bg_color(dialog, color(PANEL), 0);
    lv_obj_set_style_border_color(dialog, color(LINE), 0);
    lv_obj_set_style_radius(dialog, 20, 0);
    lv_obj_set_style_pad_all(dialog, 24, 0);
    lv_obj_clear_flag(dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *label = lv_label_create(dialog);
    lv_obj_set_width(label, 500);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
    if (confirm_label)
        lv_label_set_text_fmt(label, "Run \"%s\"?", confirm_label);
    else
        lv_label_set_text(label, "Run this action?");
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *hint = lv_label_create(dialog);
    lv_obj_set_style_text_color(hint, color(DIM), 0);
    lv_label_set_text(hint, "This button asks before it runs.");
    lv_obj_align(hint, LV_ALIGN_TOP_LEFT, 0, 44);
    lv_obj_t *cancel = button_in(dialog, "Cancel", 0, 0, 240, 72);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(cancel, 0), &lv_font_montserrat_20, 0);
    lv_obj_add_event_cb(cancel, confirm, LV_EVENT_CLICKED, NULL);
    lv_obj_t *accept = button_in(dialog, "Run", 0, 0, 240, 72);
    lv_obj_align(accept, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_set_style_bg_color(accept, color(0xb84a45), 0);
    lv_obj_set_style_bg_color(accept, color(0xd25a54), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(accept, 0, 0);
    lv_obj_set_style_text_color(accept, color(0xffffff), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(accept, 0), &lv_font_montserrat_20, 0);
    lv_obj_add_event_cb(accept, confirm, LV_EVENT_CLICKED, &deck);
}

static void report_preview_ready(lv_timer_t *timer)
{
    (void)timer;
    ESP_LOGI("touchdeck", "Preview ready at %ld x %ld, profile %s",
             (long)lv_display_get_horizontal_resolution(lv_display_get_default()),
             (long)lv_display_get_vertical_resolution(lv_display_get_default()),
             deck.profiles[deck.profile].name);
}

static void start_usb_after_boot(lv_timer_t *timer)
{
    (void)timer;
    td_usb_set_step_hook(macro_step);
    if (!td_usb_active() && td_usb_enable())
        lv_async_call(render, NULL);
}

/* Restart into the ROM's USB download mode, so firmware can be flashed without BOOT+RESET.
   The flag lives in the RTC domain, survives the restart, and is consumed by the ROM. */
static void reboot_to_download(lv_timer_t *timer)
{
    (void)timer;
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}

/* One newline-terminated request and response at a time over the Studio CDC interface. */
static char *studio_request(char *request)
{
    if (!strcmp(request, "BOOTLOADER")) {
        lv_timer_t *later = lv_timer_create(reboot_to_download, 400, NULL);
        if (!later)
            return strdup("ERR Out of memory");
        lv_timer_set_repeat_count(later, 1);
        return strdup("OK Restarting into firmware update mode");
    }
    if (tile_editor || rename_overlay || profile_picker || deck.pressed ||
        deck.editing || deck.pending.kind != TD_NONE)
        return strdup("ERR Close the on-device editor or dialog and try again.");
    if (!strcmp(request, "GET")) return export_layout();
    if (!strncmp(request, "CLOCK ", 6))
        return strdup(td_clock_set(request + 6) ? "OK Clock synchronized" : "ERR Invalid time");
    if (strncmp(request, "SAVE ", 5)) return strdup("ERR Unknown request");
    if (!td_config_save(request + 5)) return strdup("ERR Configuration rejected");
    td_usb_cancel();
    td_cancel(&deck);
    if (!td_config_load(&deck)) return strdup("ERR Saved but could not apply");
    if (deck.profile >= deck.profile_count) td_select_profile(&deck, 0);
    if (deck.page >= deck.profiles[deck.profile].page_count) td_select_page(&deck, 0);
    memset(page_names, 0, sizeof(page_names));
    render(NULL);
    return strdup("OK Saved and applied to TouchDeck");
}

static void service_studio_usb(lv_timer_t *timer)
{
    (void)timer;
    static char line[TD_CONFIG_LIMIT + 8];
    static size_t used, sent, length;
    static bool overflow;
    static char *reply;
    if (!td_usb_active() || !tud_cdc_connected()) {
        used = sent = length = 0;
        overflow = false;
        free(reply);
        reply = NULL;
        return;
    }
    if (!reply) {
        while (tud_cdc_available()) {
            int c = tud_cdc_read_char();
            if (c < 0) break;
            if (c == '\n') {
                line[used] = 0;
                reply = overflow ? strdup("ERR Request too large") : studio_request(line);
                used = sent = 0;
                overflow = false;
                if (!reply) reply = strdup("ERR Out of memory");
                length = reply ? strlen(reply) : 0;
                break;
            }
            if (used < sizeof(line)-1 && c != 0) line[used++] = c;
            else overflow = true;
        }
    }
    if (reply) {
        if (sent < length) sent += tud_cdc_write(reply+sent, length-sent);
        if (sent == length && tud_cdc_write_char('\n')) {
            free(reply);
            reply = NULL;
        }
        tud_cdc_write_flush();
    }
}

void touchdeck_bringup(void)
{
    deck = (TouchDeck){.profiles = td_defaults, .profile_count = td_default_count};
    td_select_profile(&deck, 0);
    restore_settings();
    td_set_context(&deck, false, false, false);
    lv_display_t *display = lv_display_get_default();
    lv_theme_t *theme = lv_theme_default_init(display, color(0x2a7f70), color(ACCENT), true, &lv_font_montserrat_16);
    if (theme)
        lv_display_set_theme(display, theme);
    screen = lv_screen_active();
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, color(0x121718), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xe5edf9), 0);
    add_gesture(screen, NULL);
    last_touch = lv_tick_get();
    render(NULL);
    uint8_t serial_next = 0;
    if (settings_ready)
        nvs_get_u8(settings, "serial_next", &serial_next);
    if (serial_next) {
        nvs_erase_key(settings, "serial_next");
        nvs_commit(settings);
    } else {
        lv_timer_t *start_usb = lv_timer_create(start_usb_after_boot, 9000, NULL);
        if (start_usb)
            lv_timer_set_repeat_count(start_usb, 1);
    }
    lv_timer_create(service_studio_usb, 10, NULL);
    lv_timer_create(update_confirmation, 25, NULL);
    lv_timer_create(refresh_usb, 50, NULL);
    lv_timer_t *ready = lv_timer_create(report_preview_ready, 2000, NULL);
    if (ready)
        lv_timer_set_repeat_count(ready, 1);
}
