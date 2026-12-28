#include "usb_actions.h"
#include <stdatomic.h>
#include "config.h"
#include <stdio.h>
#include "esp_mac.h"

#include "class/hid/hid_device.h"
#include "esp_log.h"
#include "lvgl.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"

enum { KEYBOARD_REPORT = 1, MEDIA_REPORT, POINTER_REPORT, TELEPHONY_REPORT, SPEAKER_REPORT, SYSTEM_REPORT };
/* Mute LEDs written by the host, -1 until it does: the headset (telephony) Mute LED is the mic
   indicator and the consumer-control one the speaker indicator. Some hosts drive both from the
   same state, so the UI only trusts the mic LED once the two have disagreed. */
static atomic_int host_mic = -1, host_speaker = -1;
static const uint8_t reports[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(KEYBOARD_REPORT)),
    TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(MEDIA_REPORT)),
    TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(POINTER_REPORT)),
    /* Standard System Control: the keyboard "Sleep" key every OS understands. */
    TUD_HID_REPORT_DESC_SYSTEM_CONTROL(HID_REPORT_ID(SYSTEM_REPORT)),
    /* Telephony headset collection: the mic-mute button and the headset Mute LED. */
    0x05,0x0b, 0x09,0x05, 0xa1,0x01, 0x85,TELEPHONY_REPORT,
    /* Phone Mute button: the standard USB mic-mute control (a laptop's mic-mute key). */
    0x09,0x2f, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x01, 0x81,0x02,
    0x75,0x07, 0x95,0x01, 0x81,0x03,
    0x05,0x08, 0x09,0x09, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x01,
    0x91,0x02, 0x75,0x07, 0x95,0x01, 0x91,0x03, 0xc0,
    /* Consumer-control collection holding only a Mute LED: the speaker mute indicator. */
    0x05,0x0c, 0x09,0x01, 0xa1,0x01, 0x85,SPEAKER_REPORT,
    0x05,0x08, 0x09,0x09, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x01,
    0x91,0x02, 0x75,0x07, 0x95,0x01, 0x91,0x03, 0xc0,
};
enum { CONFIG_LENGTH = TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN + TUD_CDC_DESC_LEN };
static const tusb_desc_device_t device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200, .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = 2,
    .bDeviceProtocol = 1, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x303a, .idProduct = 0x4005, .bcdDevice = 0x0101,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1,
};
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 3, 0, CONFIG_LENGTH, 0, 100),
    TUD_CDC_DESCRIPTOR(0, 5, 0x81, 8, 0x02, 0x82, 64),
    TUD_HID_DESCRIPTOR(2, 4, false, sizeof(reports), 0x83, 16, 10),
};
static const char language[] = {0x09, 0x04};
static char serial_number[13];
static const char *strings[] = {
    language, "TouchDeck", "TouchDeck USB Controls", serial_number, "Keyboard and media", "TouchDeck Studio",
};

static bool enabled;
/* A zero-motion report is discarded by Linux and others, so activity moves one pixel and straight back. */
static bool nudge_back;
static unsigned held_report;
static const TdMacro *sequence;
static size_t step_index;
static uint32_t step_start;
static unsigned step_delay;
static bool send_report(TdAction action);
static void (*step_hook)(TdAction action);

void td_usb_set_step_hook(void (*hook)(TdAction action))
{
    step_hook = hook;
}

void td_usb_cancel(void)
{
    sequence = NULL;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return reports;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                              uint8_t *buffer, uint16_t size)
{
    (void)instance; (void)id; (void)type; (void)buffer; (void)size;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                           uint8_t const *buffer, uint16_t size)
{
    (void)instance;
    if (type != HID_REPORT_TYPE_OUTPUT || size != 1)
        return;
    if (id == TELEPHONY_REPORT)
        atomic_store(&host_mic, buffer[0] & 1);
    else if (id == SPEAKER_REPORT)
        atomic_store(&host_speaker, buffer[0] & 1);
}

static void tick_usb(lv_timer_t *timer)
{
    (void)timer;
    if (!td_usb_ready()) {
        td_usb_cancel();
        nudge_back = false;
        atomic_store(&host_mic, -1);
        atomic_store(&host_speaker, -1);
    }
    if (nudge_back && !held_report) {
        if (tud_hid_ready() && tud_hid_mouse_report(POINTER_REPORT, 0, -1, 0, 0, 0))
            nudge_back = false;
        return;
    }
    if (!held_report) {
        if (sequence && lv_tick_elaps(step_start) >= step_delay) {
            const TdMacroStep *step = &sequence->steps[step_index];
            TdActionKind kind = step->action.kind;
            bool local = kind == TD_PAGE || kind == TD_PROFILE || kind == TD_ACTIVITY;
            if (local || send_report(step->action)) {
                const TdMacro *running = sequence;
                if (step_hook)
                    step_hook(step->action);
                if (sequence != running)
                    return;
                step_delay = step->delay_ms;
                step_start = lv_tick_get();
                if (++step_index == sequence->count)
                    td_usb_cancel();
            }
        }
        return;
    }
    if (!tud_mounted()) {
        held_report = 0;
        return;
    }
    if (tud_suspended() || !tud_hid_ready())
        return;
    const uint8_t media_release[2] = {0};
    bool sent = held_report == KEYBOARD_REPORT
        ? tud_hid_keyboard_report(KEYBOARD_REPORT, 0, NULL)
        : held_report == TELEPHONY_REPORT || held_report == SYSTEM_REPORT
        ? tud_hid_report(held_report, media_release, 1)
        : tud_hid_report(MEDIA_REPORT, media_release, sizeof(media_release));
    if (sent)
        held_report = 0;
}

bool td_usb_active(void)
{
    return enabled;
}

bool td_usb_ready(void)
{
    return enabled && tud_mounted() && !tud_suspended();
}

bool td_usb_is_suspended(void)
{
    return enabled && tud_mounted() && tud_suspended();
}

bool td_usb_enable(void)
{
    if (enabled)
        return true;
    lv_timer_t *timer = lv_timer_create(tick_usb, 35, NULL);
    if (!timer)
        return false;
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_BASE) != ESP_OK) {
        lv_timer_delete(timer);
        return false;
    }
    snprintf(serial_number, sizeof(serial_number), "%02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    static tinyusb_config_t config;
    config = (tinyusb_config_t)TINYUSB_DEFAULT_CONFIG();
    config.descriptor.device = &device_descriptor;
    config.descriptor.full_speed_config = configuration;
    config.descriptor.string = strings;
    config.descriptor.string_count = sizeof(strings) / sizeof(strings[0]);
    esp_err_t result = tinyusb_driver_install(&config);
    if (result != ESP_OK) {
        lv_timer_delete(timer);
        ESP_LOGE("touchdeck", "USB setup failed: %s", esp_err_to_name(result));
        return false;
    }
    enabled = true;
    return true;
}

static bool send_report(TdAction action)
{
    if (!td_usb_ready() || held_report || !tud_hid_ready())
        return false;
    if (action.kind == TD_KEYBOARD && action.value <= UINT8_MAX &&
        action.modifiers <= UINT8_MAX) {
        const uint8_t keys[6] = {action.value};
        if (!tud_hid_keyboard_report(KEYBOARD_REPORT, action.modifiers, keys))
            return false;
        held_report = KEYBOARD_REPORT;
    } else if (action.kind == TD_SLEEP || action.kind == TD_POWER_OFF) {
        /* System Control array: 1 System Power Down, 2 System Sleep. */
        const uint8_t usage = action.kind == TD_SLEEP ? 2 : 1;
        if (!tud_hid_report(SYSTEM_REPORT, &usage, 1))
            return false;
        held_report = SYSTEM_REPORT;
    } else if (action.kind == TD_MEDIA && action.value == TD_MEDIA_MIC_MUTE) {
        const uint8_t pressed = 1;
        if (!tud_hid_report(TELEPHONY_REPORT, &pressed, 1))
            return false;
        held_report = TELEPHONY_REPORT;
    } else if (action.kind == TD_MEDIA && action.value <= UINT16_MAX) {
        const uint8_t usage[] = {action.value & 0xff, action.value >> 8};
        if (!tud_hid_report(MEDIA_REPORT, usage, sizeof(usage)))
            return false;
        held_report = MEDIA_REPORT;
    } else {
        return false;
    }
    return true;
}

bool td_usb_send(TdAction action)
{
    if (!td_usb_ready() || sequence || held_report)
        return false;
    if (action.kind != TD_MACRO)
        return send_report(action);
    sequence = td_config_macro(action.value);
    step_index = 0;
    step_delay = 0;
    step_start = lv_tick_get();
    return sequence != NULL;
}

int td_host_mic_led(void)
{
    return atomic_load(&host_mic);
}

int td_host_speaker_led(void)
{
    return atomic_load(&host_speaker);
}

void td_activity_report(void)
{
    if (td_usb_ready() && !held_report && !sequence && !nudge_back && tud_hid_ready() &&
        tud_hid_mouse_report(POINTER_REPORT, 0, 1, 0, 0, 0))
        nudge_back = true;
}
