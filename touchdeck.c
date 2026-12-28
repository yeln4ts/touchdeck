#include "touchdeck.h"

enum { TAP_SLOP = 24, SWIPE_DISTANCE = 72, HOLD_MS = 550 };

void td_cancel(TouchDeck *deck)
{
    deck->pressed = false;
    deck->pressed_tile = NULL;
    deck->pending = (TdAction){0};
    deck->output = (TdAction){0};
    deck->edit_tile = NULL;
}

bool td_select_page(TouchDeck *deck, size_t page)
{
    if (deck->profile >= deck->profile_count ||
        page >= deck->profiles[deck->profile].page_count)
        return false;
    td_cancel(deck);
    deck->page = page;
    return true;
}

bool td_select_profile(TouchDeck *deck, size_t profile)
{
    if (profile >= deck->profile_count)
        return false;
    const TdProfile *target = &deck->profiles[profile];
    if (target->default_page >= target->page_count)
        return false;
    deck->profile = profile;
    return td_select_page(deck, target->default_page);
}

void td_set_context(TouchDeck *deck, bool editing, bool usb_ready, bool standby)
{
    if (deck->editing != editing || deck->usb_ready != usb_ready ||
        deck->standby != standby)
        td_cancel(deck);
    deck->editing = editing;
    deck->usb_ready = usb_ready;
    deck->standby = standby;
}

void td_press(TouchDeck *deck, const TdTile *tile, int x, int y, uint32_t now)
{
    if (deck->pressed || deck->pending.kind != TD_NONE)
        return;
    deck->pressed = true;
    deck->dragged = false;
    deck->pressed_tile = tile;
    deck->start_x = x;
    deck->start_y = y;
    deck->start_ms = now;
}

static int64_t magnitude(int64_t delta)
{
    return delta < 0 ? -delta : delta;
}

void td_move(TouchDeck *deck, int x, int y)
{
    if (deck->pressed &&
        (magnitude((int64_t)x - deck->start_x) >= TAP_SLOP ||
         magnitude((int64_t)y - deck->start_y) >= TAP_SLOP))
        deck->dragged = true;
}

static TdResult dispatch(TouchDeck *deck, TdAction action, bool confirm)
{
    if (action.kind == TD_NONE || deck->editing || deck->standby)
        return TD_IGNORED;
    /* Without USB, skip the confirmation and let the caller report why nothing was sent. */
    if ((action.kind == TD_KEYBOARD || action.kind == TD_MEDIA || action.kind == TD_MACRO ||
         action.kind == TD_SLEEP || action.kind == TD_POWER_OFF) && !deck->usb_ready) {
        deck->output = action;
        return TD_SEND;
    }
    if (confirm) {
        deck->pending = action;
        return TD_CONFIRM;
    }
    switch (action.kind) {
    case TD_PROFILE:
        return td_select_profile(deck, action.value) ? TD_CHANGED : TD_IGNORED;
    case TD_PAGE:
        return td_select_page(deck, action.value) ? TD_CHANGED : TD_IGNORED;
    case TD_KEYBOARD:
    case TD_MEDIA:
    case TD_MACRO:
    case TD_ACTIVITY:
    case TD_SLEEP:
    case TD_POWER_OFF:
        deck->output = action;
        return TD_SEND;
    default:
        return TD_IGNORED;
    }
}

TdResult td_release(TouchDeck *deck, int x, int y, uint32_t now)
{
    if (!deck->pressed)
        return TD_IGNORED;
    td_move(deck, x, y);
    const TdTile *tile = deck->pressed_tile;
    td_cancel(deck);
    if (deck->standby) {
        deck->standby = false;
        return TD_CHANGED;
    }
    if (deck->dragged) {
        int64_t dx = (int64_t)x - deck->start_x;
        int64_t dy = (int64_t)y - deck->start_y;
        if (deck->editing || magnitude(dx) < SWIPE_DISTANCE ||
            magnitude(dx) <= magnitude(dy))
            return TD_IGNORED;
        if (dx < 0)
            return td_select_page(deck, deck->page + 1) ? TD_CHANGED : TD_IGNORED;
        if (deck->page > 0 && td_select_page(deck, deck->page - 1))
            return TD_CHANGED;
        return TD_IGNORED;
    }
    if (!tile)
        return TD_IGNORED;
    if (deck->editing) {
        deck->edit_tile = tile;
        return TD_EDIT;
    }
    TdAction action = now - deck->start_ms >= HOLD_MS ? tile->hold : tile->tap;
    return dispatch(deck, action, tile->confirm);
}

TdResult td_confirm(TouchDeck *deck, bool accepted)
{
    TdAction action = deck->pending;
    td_cancel(deck);
    return accepted ? dispatch(deck, action, false) : TD_IGNORED;
}
