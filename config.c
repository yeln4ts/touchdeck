#include "config.h"

#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "nvs.h"

enum { TILE_LIMIT = 24, TEXT_LIMIT = 48 };
typedef struct {
    TdProfile profiles[TD_PROFILE_LIMIT];
    TdPage pages[TD_PROFILE_LIMIT][TD_PAGE_LIMIT + 1];
    TdTile tiles[TD_PROFILE_LIMIT][TD_PAGE_LIMIT + 1][TILE_LIMIT];
    cJSON *document;
    TdMacro macros[TD_MACRO_LIMIT];
    size_t macro_count;
    unsigned standby_seconds;
    bool follow_usb;
    unsigned activity_seconds;
    TdTheme theme;
} Configuration;

static Configuration *active;

/* The look before themes existed is "Teal": accent icons, no highlighted large buttons. */
static const TdTheme default_theme = {
    .screen = 0x121718, .button = 0x252d33, .text = 0xf2f1e9, .icon = 0x5fd4bd,
    .large_button = 0xb3d7bd, .large_text = 0x182d24, .highlight_large = false,
};

/* Optional "#rrggbb" member; false if present but malformed. */
static bool colour(cJSON *object, const char *key, uint32_t *out)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!item)
        return true;
    const char *text = cJSON_GetStringValue(item);
    if (!text || strlen(text) != 7 || text[0] != '#' || strspn(text + 1, "0123456789abcdefABCDEF") != 6)
        return false;
    *out = strtoul(text + 1, NULL, 16);
    return true;
}

static bool number(cJSON *object, const char *key, unsigned max, unsigned *out)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(value) || value->valuedouble < 0 ||
        value->valuedouble > max || value->valuedouble != value->valueint)
        return false;
    *out = value->valueint;
    return true;
}

static const char *label(cJSON *object, const char *key)
{
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, key));
    return value && value[0] && strlen(value) < TEXT_LIMIT ? value : NULL;
}

static bool action(cJSON *item, TdAction *out, unsigned pages, unsigned profiles, unsigned macros)
{
    if (!item || cJSON_IsNull(item))
        return true;
    unsigned kind, value, modifiers = 0;
    if (!number(item, "kind", TD_POWER_OFF, &kind) ||
        !number(item, "value", UINT16_MAX, &value))
        return false;
    if (cJSON_GetObjectItemCaseSensitive(item, "modifiers") &&
        !number(item, "modifiers", UINT8_MAX, &modifiers))
        return false;
    if ((kind == TD_PAGE && value >= pages) ||
        (kind == TD_PROFILE && value >= profiles) ||
        (kind == TD_MACRO && value >= macros) ||
        (kind == TD_KEYBOARD && (value < 4 || value > 0xa4)) ||
        (kind == TD_MEDIA && value == 0))
        return false;
    *out = (TdAction){kind, value, modifiers};
    return true;
}

static bool page_load(cJSON *item, TdPage *page, TdTile *tiles, bool bar,
                      unsigned pages, unsigned profiles, unsigned macros, cJSON *library)
{
    const char *name = label(item, "name");
    cJSON *entries = cJSON_GetObjectItemCaseSensitive(item, "tiles");
    int count = cJSON_GetArraySize(entries);
    if (!name || !cJSON_IsArray(entries) || count > TILE_LIMIT)
        return false;
    bool occupied[6][10] = {0};
    size_t index = 0;
    cJSON *entry;
    cJSON_ArrayForEach(entry, entries) {
        TdTile *tile = &tiles[index++];
        tile->label = label(entry, "label");
        tile->icon = label(entry, "icon");
        if (cJSON_GetObjectItemCaseSensitive(entry, "appearance") &&
            !number(entry, "appearance", 2, &tile->appearance))
            return false;
        if (tile->appearance == 2 && !tile->icon)
            return false;
        tile->background = label(entry, "background");
        if (tile->background && (strlen(tile->background) != 7 || tile->background[0] != '#' ||
            strspn(tile->background+1, "0123456789abcdefABCDEF") != 6))
            return false;
        tile->icon_color = label(entry, "iconColor");
        if (tile->icon_color && (strlen(tile->icon_color) != 7 || tile->icon_color[0] != '#' ||
            strspn(tile->icon_color+1, "0123456789abcdefABCDEF") != 6))
            return false;
        cJSON *tap = cJSON_GetObjectItemCaseSensitive(entry, "tap");
        cJSON *hold = cJSON_GetObjectItemCaseSensitive(entry, "hold");
        if (cJSON_IsString(tap)) {
            tap = cJSON_GetObjectItemCaseSensitive(library, tap->valuestring);
            if (!tap) return false;
        }
        if (cJSON_IsString(hold)) {
            hold = cJSON_GetObjectItemCaseSensitive(library, hold->valuestring);
            if (!hold) return false;
        }
        unsigned rows = bar ? 1 : 6;
        if (!tile->label ||
            !number(entry, "x", 9, &tile->x) || !number(entry, "y", rows - 1, &tile->y) ||
            !number(entry, "width", 10, &tile->width) ||
            !number(entry, "height", rows, &tile->height) ||
            !tile->width || !tile->height ||
            tile->x + tile->width > 10 || tile->y + tile->height > rows ||
            !action(tap, &tile->tap, pages, profiles, macros) ||
            !action(hold, &tile->hold, pages, profiles, macros))
            return false;
        tile->confirm = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(entry, "confirm"));
        for (unsigned y = tile->y; y < tile->y + tile->height; ++y) {
            for (unsigned x = tile->x; x < tile->x + tile->width; ++x) {
                if (occupied[y][x])
                    return false;
                occupied[y][x] = true;
            }
        }
    }
    *page = (TdPage){name, tiles, count};
    return true;
}

static void dispose(Configuration *configuration)
{
    if (configuration) {
        cJSON_Delete(configuration->document);
        free(configuration);
    }
}

static Configuration *parse(const char *json, size_t *profile_count)
{
    Configuration *config = calloc(1, sizeof(*config));
    if (!config)
        return NULL;
    config->document = cJSON_ParseWithOpts(json, NULL, true);
    unsigned version;
    cJSON *profiles = cJSON_GetObjectItemCaseSensitive(config->document, "profiles");
    int count = cJSON_GetArraySize(profiles);
    if (!number(config->document, "version", 1, &version) || version != 1 ||
        !cJSON_IsArray(profiles) || count < 1 || count > TD_PROFILE_LIMIT)
        goto invalid;
    cJSON *macros = cJSON_GetObjectItemCaseSensitive(config->document, "macros");
    if (macros && (!cJSON_IsArray(macros) || cJSON_GetArraySize(macros) > TD_MACRO_LIMIT))
        goto invalid;
    cJSON *sequence;
    cJSON_ArrayForEach(sequence, macros) {
        TdMacro *macro = &config->macros[config->macro_count++];
        int steps = cJSON_GetArraySize(sequence);
        if (!cJSON_IsArray(sequence) || steps < 1 || steps > 12)
            goto invalid;
        cJSON *entry;
        cJSON_ArrayForEach(entry, sequence) {
            TdMacroStep *step = &macro->steps[macro->count++];
            /* Any action but another macro. Page numbers are checked when the step runs, since a
               macro can be used from any profile. Mouse activity: 0 toggle, 1 on, 2 off. */
            if (!action(entry, &step->action, TD_PAGE_LIMIT, count, 0) ||
                step->action.kind == TD_NONE || step->action.kind == TD_MACRO ||
                (step->action.kind == TD_ACTIVITY && step->action.value > 2) ||
                !number(entry, "delay", 5000, &step->delay_ms))
                goto invalid;
        }
    }
    config->standby_seconds = 300;
    config->follow_usb = true;
    cJSON *device = cJSON_GetObjectItemCaseSensitive(config->document, "device");
    if (device) {
        if (!cJSON_IsObject(device))
            goto invalid;
        if (cJSON_GetObjectItemCaseSensitive(device, "standbySeconds") &&
            !number(device, "standbySeconds", 3600, &config->standby_seconds))
            goto invalid;
        cJSON *follow = cJSON_GetObjectItemCaseSensitive(device, "followUsb");
        if (follow) {
            if (!cJSON_IsBool(follow))
                goto invalid;
            config->follow_usb = cJSON_IsTrue(follow);
        }
    }
    config->activity_seconds = 15;
    if (device && cJSON_GetObjectItemCaseSensitive(device, "activitySeconds") &&
        (!number(device, "activitySeconds", 600, &config->activity_seconds) || config->activity_seconds < 5))
        goto invalid;
    config->theme = default_theme;
    cJSON *theme = device ? cJSON_GetObjectItemCaseSensitive(device, "theme") : NULL;
    if (theme) {
        TdTheme *t = &config->theme;
        cJSON *highlight = cJSON_GetObjectItemCaseSensitive(theme, "highlightLarge");
        if (!cJSON_IsObject(theme) || (highlight && !cJSON_IsBool(highlight)) ||
            !colour(theme, "screen", &t->screen) || !colour(theme, "button", &t->button) ||
            !colour(theme, "text", &t->text) || !colour(theme, "icon", &t->icon) ||
            !colour(theme, "largeButton", &t->large_button) || !colour(theme, "largeText", &t->large_text))
            goto invalid;
        if (highlight)
            t->highlight_large = cJSON_IsTrue(highlight);
    }
    size_t index = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, profiles) {
        TdProfile *profile = &config->profiles[index];
        const char *name = label(item, "name");
        cJSON *pages = cJSON_GetObjectItemCaseSensitive(item, "pages");
        int page_count = cJSON_GetArraySize(pages);
        unsigned default_page;
        if (!name || !cJSON_IsArray(pages) || page_count < 1 || page_count > TD_PAGE_LIMIT ||
            !number(item, "defaultPage", page_count - 1, &default_page))
            goto invalid;
        cJSON *library = cJSON_GetObjectItemCaseSensitive(item, "actions");
        if (library && !cJSON_IsObject(library))
            goto invalid;
        cJSON *definition;
        cJSON_ArrayForEach(definition, library) {
            TdAction parsed;
            if (!definition->string || !definition->string[0] || strlen(definition->string) >= TEXT_LIMIT ||
                !cJSON_IsObject(definition) ||
                !action(definition, &parsed, page_count, count, config->macro_count))
                goto invalid;
        }
        *profile = (TdProfile){name, config->pages[index], page_count, default_page, NULL};
        for (int page = 0; page < page_count; ++page) {
            if (!page_load(cJSON_GetArrayItem(pages, page), &config->pages[index][page],
                           config->tiles[index][page], false, page_count, count, config->macro_count, library))
                goto invalid;
        }
        cJSON *bar = cJSON_GetObjectItemCaseSensitive(item, "bottomBar");
        if (bar && !cJSON_IsNull(bar)) {
            if (!page_load(bar, &config->pages[index][TD_PAGE_LIMIT],
                           config->tiles[index][TD_PAGE_LIMIT], true, page_count, count, config->macro_count, library))
                goto invalid;
            profile->bottom_bar = &config->pages[index][TD_PAGE_LIMIT];
        }
        ++index;
    }
    *profile_count = count;
    return config;
invalid:
    dispose(config);
    return NULL;
}

bool td_config_load(TouchDeck *deck)
{
    nvs_handle_t handle;
    if (nvs_open("tdconfig", NVS_READONLY, &handle) != ESP_OK)
        return false;
    size_t capacity = 0;
    char *json = NULL;
    if (nvs_get_blob(handle, "document", NULL, &capacity) == ESP_OK &&
        capacity > 0 && capacity <= TD_CONFIG_LIMIT + 1) {
        json = malloc(capacity);
        if (json && nvs_get_blob(handle, "document", json, &capacity) != ESP_OK) {
            free(json);
            json = NULL;
        }
    }
    nvs_close(handle);
    if (!json)
        return false;
    json[capacity - 1] = '\0';
    size_t count;
    Configuration *candidate = parse(json, &count);
    free(json);
    if (!candidate)
        return false;
    dispose(active);
    active = candidate;
    deck->profiles = active->profiles;
    deck->profile_count = count;
    return true;
}

bool td_config_save(const char *json)
{
    size_t length = strlen(json);
    if (length > TD_CONFIG_LIMIT)
        return false;
    size_t count;
    Configuration *candidate = parse(json, &count);
    if (!candidate)
        return false;
    dispose(candidate);
    nvs_handle_t handle;
    if (nvs_open("tdconfig", NVS_READWRITE, &handle) != ESP_OK)
        return false;
    esp_err_t result = nvs_set_blob(handle, "document", json, length + 1);
    if (result == ESP_OK)
        result = nvs_commit(handle);
    nvs_close(handle);
    return result == ESP_OK;
}

static cJSON *action_json(TdAction action_value)
{
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "kind", action_value.kind);
    cJSON_AddNumberToObject(item, "value", action_value.value);
    cJSON_AddNumberToObject(item, "modifiers", action_value.modifiers);
    return item;
}

static cJSON *page_json(const TdPage *page)
{
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "name", page->name);
    cJSON *tiles = cJSON_AddArrayToObject(item, "tiles");
    for (size_t i = 0; i < page->tile_count; ++i) {
        const TdTile *tile = &page->tiles[i];
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddStringToObject(entry, "label", tile->label);
        if (tile->icon)
            cJSON_AddStringToObject(entry, "icon", tile->icon);
        cJSON_AddNumberToObject(entry, "x", tile->x);
        cJSON_AddNumberToObject(entry, "y", tile->y);
        cJSON_AddNumberToObject(entry, "width", tile->width);
        cJSON_AddNumberToObject(entry, "height", tile->height);
        cJSON_AddBoolToObject(entry, "confirm", tile->confirm);
        cJSON_AddItemToObject(entry, "tap", action_json(tile->tap));
        cJSON_AddItemToObject(entry, "hold", action_json(tile->hold));
        cJSON_AddItemToArray(tiles, entry);
    }
    return item;
}

const TdMacro *td_config_macro(unsigned index)
{
    return active && index < active->macro_count ? &active->macros[index] : NULL;
}

unsigned td_config_standby_seconds(void)
{
    return active ? active->standby_seconds : 300;
}

bool td_config_follow_usb(void)
{
    return !active || active->follow_usb;
}

const TdTheme *td_config_theme(void)
{
    return active ? &active->theme : &default_theme;
}

unsigned td_config_activity_seconds(void)
{
    return active ? active->activity_seconds : 15;
}

bool td_config_set_device(TouchDeck *deck, const char *key, cJSON *value)
{
    char *json = td_config_export(deck);
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    free(json);
    if (!root) { cJSON_Delete(value); return false; }
    cJSON *device = cJSON_GetObjectItemCaseSensitive(root, "device");
    if (!cJSON_IsObject(device)) {
        cJSON_DeleteItemFromObjectCaseSensitive(root, "device");
        device = cJSON_AddObjectToObject(root, "device");
    }
    cJSON_DeleteItemFromObjectCaseSensitive(device, key);
    cJSON_AddItemToObject(device, key, value);
    json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    bool ok = json && td_config_save(json) && td_config_load(deck);
    free(json);
    return ok;
}

size_t td_config_size(const TouchDeck *deck)
{
    char *json = td_config_export(deck);
    size_t size = json ? strlen(json) : 0;
    free(json);
    return size;
}

char *td_config_export(const TouchDeck *deck)
{
    if (active) {
        cJSON *copy = cJSON_Duplicate(active->document, true);
        if (!copy) return NULL;
        cJSON *profiles = cJSON_GetObjectItemCaseSensitive(copy, "profiles");
        for (size_t p = 0; p < deck->profile_count; ++p) {
            cJSON *pages = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(profiles, p), "pages");
            for (size_t i = 0; i < deck->profiles[p].page_count; ++i)
                cJSON_SetValuestring(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(pages,i),"name"),
                                     deck->profiles[p].pages[i].name);
        }
        char *result = cJSON_PrintUnformatted(copy);
        cJSON_Delete(copy);
        return result;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON *device = cJSON_AddObjectToObject(root, "device");
    cJSON_AddNumberToObject(device, "standbySeconds", td_config_standby_seconds());
    cJSON_AddBoolToObject(device, "followUsb", td_config_follow_usb());
    if (active) {
        const cJSON *macros = cJSON_GetObjectItemCaseSensitive(active->document, "macros");
        if (macros)
            cJSON_AddItemToObject(root, "macros", cJSON_Duplicate(macros, true));
    }
    cJSON *profiles = cJSON_AddArrayToObject(root, "profiles");
    for (size_t p = 0; p < deck->profile_count; ++p) {
        const TdProfile *profile = &deck->profiles[p];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", profile->name);
        cJSON_AddNumberToObject(item, "defaultPage", profile->default_page);
        cJSON *pages = cJSON_AddArrayToObject(item, "pages");
        for (size_t i = 0; i < profile->page_count; ++i)
            cJSON_AddItemToArray(pages, page_json(&profile->pages[i]));
        if (profile->bottom_bar)
            cJSON_AddItemToObject(item, "bottomBar", page_json(profile->bottom_bar));
        cJSON_AddItemToArray(profiles, item);
    }
    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return json;
}

bool td_config_update_tile(const TouchDeck *deck, bool bottom_bar, size_t tile_index,
                           const char *title, bool confirm)
{
    if (!title[0] || strlen(title) >= TEXT_LIMIT)
        return false;
    char *exported = td_config_export(deck);
    if (!exported)
        return false;
    cJSON *root = cJSON_Parse(exported);
    free(exported);
    cJSON *profiles = cJSON_GetObjectItemCaseSensitive(root, "profiles");
    cJSON *profile = cJSON_GetArrayItem(profiles, deck->profile);
    cJSON *page = bottom_bar ? cJSON_GetObjectItemCaseSensitive(profile, "bottomBar") :
        cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(profile, "pages"), deck->page);
    cJSON *tile = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(page, "tiles"), tile_index);
    cJSON *name = cJSON_GetObjectItemCaseSensitive(tile, "label");
    cJSON *confirmation = cJSON_GetObjectItemCaseSensitive(tile, "confirm");
    bool updated = cJSON_SetValuestring(name, title) &&
        (confirmation ? cJSON_SetBoolValue(confirmation, confirm) != cJSON_Invalid :
         cJSON_AddBoolToObject(tile, "confirm", confirm) != NULL);
    char *result = updated ? cJSON_PrintUnformatted(root) : NULL;
    bool saved = result && td_config_save(result);
    free(result);
    cJSON_Delete(root);
    return saved;
}

unsigned td_bar_height(size_t profile)
{
    unsigned height;
    cJSON *profiles = active ? cJSON_GetObjectItemCaseSensitive(active->document, "profiles") : NULL;
    return number(cJSON_GetArrayItem(profiles, profile), "barHeight", 96, &height) && height >= 54
        ? height : 72;
}

bool td_bar_update(TouchDeck *deck, bool enabled, unsigned height)
{
    if (height < 54 || height > 96) return false;
    char *json = td_config_export(deck);
    if (!json) return false;
    cJSON *root = cJSON_Parse(json);
    free(json);
    cJSON *profile = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "profiles"), deck->profile);
    if (!profile) { cJSON_Delete(root); return false; }
    cJSON *bar = cJSON_GetObjectItemCaseSensitive(profile, "bottomBar");
    if (enabled && !cJSON_IsObject(bar)) {
        cJSON_DeleteItemFromObjectCaseSensitive(profile, "bottomBar");
        bar = cJSON_DetachItemFromObjectCaseSensitive(profile, "savedBar");
        if (!bar) bar = page_json(td_defaults[1].bottom_bar);
        cJSON_AddItemToObject(profile, "bottomBar", bar);
    } else if (!enabled && cJSON_IsObject(bar)) {
        bar = cJSON_DetachItemFromObjectCaseSensitive(profile, "bottomBar");
        cJSON_DeleteItemFromObjectCaseSensitive(profile, "savedBar");
        cJSON_AddItemToObject(profile, "savedBar", bar);
    }
    cJSON_DeleteItemFromObjectCaseSensitive(profile, "barHeight");
    cJSON_AddNumberToObject(profile, "barHeight", height);
    json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    bool ok = json && td_config_save(json) && td_config_load(deck);
    free(json);
    return ok;
}

static void set_rectangle(cJSON *tile, int x, int y, unsigned width, unsigned height)
{
    cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(tile,"x"), x);
    cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(tile,"y"), y);
    cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(tile,"width"), width);
    cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(tile,"height"), height);
}

bool td_config_move_tile(TouchDeck *deck, bool bar, size_t index, int x, int y, int drop_x, int drop_y)
{
    const TdProfile *profile = &deck->profiles[deck->profile];
    const TdPage *page = bar ? profile->bottom_bar : &profile->pages[deck->page];
    int rows = bar ? 1 : 6;
    if (!page || index >= page->tile_count || drop_x < 0 || drop_x >= 10 || drop_y < 0 || drop_y >= rows)
        return false;
    const TdTile *source = &page->tiles[index];
    size_t target = page->tile_count;
    for (size_t i = 0; i < page->tile_count; ++i) {
        const TdTile *t = &page->tiles[i];
        if (i != index && (unsigned)drop_x >= t->x && (unsigned)drop_x < t->x+t->width &&
            (unsigned)drop_y >= t->y && (unsigned)drop_y < t->y+t->height) {
            target = i;
            break;
        }
    }
    if (target == page->tile_count && (x < 0 || y < 0 ||
        x+(int)source->width > 10 || y+(int)source->height > rows))
        return false;
    char *document = td_config_export(deck);
    if (!document) return false;
    cJSON *root = cJSON_Parse(document);
    free(document);
    cJSON *p = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root,"profiles"),deck->profile);
    cJSON *container = bar ? cJSON_GetObjectItemCaseSensitive(p,"bottomBar") :
        cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(p,"pages"),deck->page);
    cJSON *tiles = cJSON_GetObjectItemCaseSensitive(container,"tiles");
    cJSON *moving = cJSON_GetArrayItem(tiles,index);
    if (!moving) { cJSON_Delete(root); return false; }
    if (target < page->tile_count) {
        const TdTile *other = &page->tiles[target];
        set_rectangle(moving,other->x,other->y,other->width,other->height);
        set_rectangle(cJSON_GetArrayItem(tiles,target),source->x,source->y,source->width,source->height);
    } else {
        set_rectangle(moving,x,y,source->width,source->height);
    }
    document = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    bool ok = document && td_config_save(document);
    free(document);
    return ok && td_config_load(deck);
}
