#include "touchdeck.h"

/* Key values are USB HID usages. Modifier bits follow the boot keyboard report. */
static const TdTile work_apps[] = {
    {"File Explorer", "folder", 0, 0, 4, 4, {TD_KEYBOARD, 0x08, 0x08}, {0}, false, 0, NULL},
    {"Meetings", "mic", 4, 0, 3, 3, {TD_PAGE, 1, 0}, {0}, false, 0, NULL},
    {"Task view", "windows", 7, 0, 3, 3, {TD_KEYBOARD, 0x2b, 0x08}, {0}, false, 0, NULL},
    {"Pinned app 1", "1", 0, 4, 4, 2, {TD_KEYBOARD, 0x1e, 0x08}, {0}, false, 0, NULL},
    {"Search", "search", 4, 3, 3, 3, {TD_KEYBOARD, 0x16, 0x08}, {0}, false, 0, NULL},
    {"Lock PC", "lock", 7, 3, 3, 3, {TD_KEYBOARD, 0x0f, 0x08}, {0}, true, 0, NULL},
};
static const TdTile meetings[] = {
    {"Camera", "Cam", 4, 0, 3, 2, {TD_KEYBOARD, 0x12, 0x03}, {0}, false, 0, NULL},
    {"Raise hand", NULL, 7, 0, 3, 2, {TD_KEYBOARD, 0x0e, 0x03}, {0}, false, 0, NULL},
    {"Share", NULL, 0, 2, 3, 2, {TD_KEYBOARD, 0x08, 0x03}, {0}, false, 0, NULL},
    {"Toggle mic", "Mic", 0, 0, 4, 2, {TD_KEYBOARD, 0x0e, 0x0c}, {0}, false, 0, NULL},
};
static const TdTile security[] = {
    {"Task Manager", NULL, 0, 0, 3, 2, {TD_KEYBOARD, 0x29, 0x03}, {0}, false, 0, NULL},
    {"Lock PC", NULL, 3, 0, 3, 2, {TD_KEYBOARD, 0x0f, 0x08}, {0}, true, 0, NULL},
};
static const TdTile development[] = {
    {"Find", NULL, 0, 0, 3, 2, {TD_KEYBOARD, 0x09, 0x01}, {0}, false, 0, NULL},
    {"Save", NULL, 3, 0, 3, 2, {TD_KEYBOARD, 0x16, 0x01}, {0}, false, 0, NULL},
    {"Mouse activity", NULL, 6, 0, 3, 2, {TD_ACTIVITY, 0, 0}, {0}, false, 0, NULL},
};
static const TdTile windows[] = {
    {"Lock PC", "Lock", 0, 0, 3, 2, {TD_KEYBOARD, 0x0f, 0x08}, {0}, true, 0, NULL},
};
static const TdTile home_apps[] = {
    {"Copy", "copy", 0, 0, 4, 4, {TD_KEYBOARD, 0x06, 0x01}, {TD_KEYBOARD, 0x19, 0x01}, false, 0, NULL},
    {"Paste", "paste", 4, 0, 3, 3, {TD_KEYBOARD, 0x19, 0x01}, {0}, false, 0, NULL},
    {"Development", "code", 7, 0, 3, 3, {TD_PAGE, 1, 0}, {0}, false, 0, NULL},
    {"Undo", "undo", 0, 4, 4, 2, {TD_KEYBOARD, 0x1d, 0x01}, {0}, false, 0, NULL},
    {"Find", "search", 4, 3, 3, 3, {TD_KEYBOARD, 0x09, 0x01}, {0}, false, 0, NULL},
    {"Multimedia", "audio", 7, 3, 3, 3, {TD_PAGE, 2, 0}, {0}, false, 0, NULL},
};
static const TdTile audio[] = {
    {"Volume down", NULL, 0, 0, 2, 1, {TD_MEDIA, 0xea, 0}, {0}, false, 0, NULL},
    {"Volume up", NULL, 2, 0, 2, 1, {TD_MEDIA, 0xe9, 0}, {0}, false, 0, NULL},
};
#define PAGE(name, tiles) {name, tiles, sizeof(tiles) / sizeof((tiles)[0])}

static const TdPage work_pages[] = {
    PAGE("Applications", work_apps),
    PAGE("Meetings", meetings),
    PAGE("Windows", windows),
    PAGE("Security tools", security),
};
static const TdPage home_pages[] = {
    PAGE("Applications", home_apps),
    PAGE("Development", development),
    PAGE("Multimedia", audio),
};
static const TdTile meeting_controls[] = {
    {"Microphone", NULL, 0, 0, 3, 1, {TD_KEYBOARD, 0x0e, 0x0c}, {0}, false, 0, NULL},
    {"Camera", NULL, 3, 0, 3, 1, {TD_KEYBOARD, 0x12, 0x03}, {0}, false, 0, NULL},
    {"Volume down", NULL, 6, 0, 2, 1, {TD_MEDIA, 0xea, 0}, {0}, false, 0, NULL},
    {"Volume up", NULL, 8, 0, 2, 1, {TD_MEDIA, 0xe9, 0}, {0}, false, 0, NULL},
};
static const TdTile playback_controls[] = {
    {"Play / pause", NULL, 0, 0, 3, 1, {TD_MEDIA, 0xcd, 0}, {0}, false, 0, NULL},
    {"Next track", NULL, 3, 0, 3, 1, {TD_MEDIA, 0xb5, 0}, {0}, false, 0, NULL},
    {"Volume down", NULL, 6, 0, 2, 1, {TD_MEDIA, 0xea, 0}, {0}, false, 0, NULL},
    {"Volume up", NULL, 8, 0, 2, 1, {TD_MEDIA, 0xe9, 0}, {0}, false, 0, NULL},
};
static const TdPage work_bar = PAGE("Meetings and audio", meeting_controls);
static const TdPage home_bar = PAGE("Playback", playback_controls);
const TdProfile td_defaults[] = {
    {"Work", work_pages, sizeof(work_pages) / sizeof(work_pages[0]), 0, &work_bar},
    {"Home", home_pages, sizeof(home_pages) / sizeof(home_pages[0]), 0, &home_bar},
};
const size_t td_default_count = sizeof(td_defaults) / sizeof(td_defaults[0]);
