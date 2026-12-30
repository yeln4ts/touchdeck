#include "clock.h"

#include <stdio.h>
#include <string.h>
#include "driver/i2c.h"
#include "freertos/FreeRTOS.h"

static uint8_t packed_bcd(unsigned value)
{
    return (value / 10) * 16 + value % 10;
}

bool td_clock_set(const char *text)
{
    unsigned h, m, s;
    if (strlen(text) != 8 || sscanf(text, "%2u:%2u:%2u", &h, &m, &s) != 3 ||
        h > 23 || m > 59 || s > 59)
        return false;
    const uint8_t write[] = {0x04, packed_bcd(s), packed_bcd(m), packed_bcd(h)};
    return i2c_master_write_to_device(0, 0x51, write, sizeof(write), pdMS_TO_TICKS(80)) == ESP_OK;
}
