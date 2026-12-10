#ifndef CORE_DEV_RTC_H
#define CORE_DEV_RTC_H

#include <stdint.h>

typedef struct {
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint16_t year;
    uint16_t century;
} rtc_time_t;

typedef rtc_time_t rtc_datetime;

void     rtc_gettime(rtc_time_t *dt);
void     rtc_settime(const rtc_time_t *dt);
uint8_t  rtc_bin2bcd(uint8_t binary);
int      rtc_bcd2bin(uint8_t bcd);
uint64_t rtc_get_unixtime(void);
void     rtc_set_unixtime(uint64_t unix_time);

void rtc_init(void);

#endif
