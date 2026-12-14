#ifndef CORE_DEV_RTC_H
#define CORE_DEV_RTC_H

#include <stdint.h>

/* codebase: 0.3.0 */

/* The RTC is assumed to hold UTC. Machines shared with an OS that keeps
 * local time in CMOS (Windows dual-boot) will read as offset. */

typedef struct {
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t month;
    uint16_t year;      /* full year, 1970..2100 */
    uint16_t century;   /* derived: year / 100. Output only; rtc_settime() ignores it. */
} rtc_time_t;

typedef rtc_time_t rtc_datetime;

/* 0 on success. -1 if the CMOS does not hold a plausible time (floating bus,
 * invalid BCD, clock still changing, field out of range); *dt is zeroed then. */
int      rtc_gettime(rtc_time_t *dt);

/* 0 on success, -1 if dt is out of range (nothing is written). Leaves the RTC in 24h mode. */
int      rtc_settime(const rtc_time_t *dt);

uint8_t  rtc_bin2bcd(uint8_t binary);
int      rtc_bcd2bin(uint8_t bcd);

/* Pure conversion of a valid dt (as rtc_gettime returns it). No hardware access. */
uint64_t rtc_to_unix(const rtc_time_t *dt);

/* Reads the clock. Returns 0 if the RTC could not be read. */
uint64_t rtc_get_unixtime(void);

/* 0 on success, -1 if out of the 1970..2100 range. */
int      rtc_set_unixtime(uint64_t unix_time);

void rtc_init(void);

/* bus back-end */

struct port_clock {
    const char *name;
    int      (*gettime)(rtc_time_t *dt);
    int      (*settime)(const rtc_time_t *dt);
    uint64_t (*get_unixtime)(void);
    int      (*set_unixtime)(uint64_t unix_time);
};

#endif
