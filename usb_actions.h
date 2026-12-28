#ifndef TOUCHDECK_USB_ACTIONS_H
#define TOUCHDECK_USB_ACTIONS_H

#include "touchdeck.h"

bool td_usb_active(void);
bool td_usb_ready(void);
bool td_usb_is_suspended(void);
bool td_usb_enable(void);
bool td_usb_send(TdAction action);
void td_usb_cancel(void);
/* Called for each macro step: page, profile and mouse-activity steps are done only by the hook;
   for the others it runs after the report was sent (for example to pause after Sleep). */
void td_usb_set_step_hook(void (*hook)(TdAction action));
void td_activity_report(void);
int td_host_mic_led(void);
int td_host_speaker_led(void);

#endif
