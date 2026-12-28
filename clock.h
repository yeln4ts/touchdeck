#ifndef TOUCHDECK_CLOCK_H
#define TOUCHDECK_CLOCK_H
#include <stdbool.h>
/* Set the board's real-time clock from "HH:MM:SS" (sent by Studio). */
bool td_clock_set(const char *text);
#endif
