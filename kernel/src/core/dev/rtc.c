/* RTC Driver
 *   (RTC port realignment)
 *
 * CMOS/RTC (146818-compatible) driver.
 *
 * Threading:
 * All functions are assumed to be called from the single kernel thread that owns the CMOS index port
 * (port 0x70 is a shared latch). If a second caller ever appears, wrap the read/write helpers in a lock.
 */

/* codebase: 0.3.0 */

#include <stdbool.h>
#include <stdint.h>
#include <core/arch/cpu.h>
#include <core/dev/rtc.h>
#include <core/kprintf.h>
#include <core/klog.h>

/* CMOS I/O ports */
#define RTC_CMOS_ADDRESS  0x70
#define RTC_CMOS_DATA     0x71

/* CMOS register indices */
#define RTC_SECONDS       0x00
#define RTC_MINUTES       0x02
#define RTC_HOURS         0x04
#define RTC_DAY_OF_MONTH  0x07
#define RTC_MONTH         0x08
#define RTC_YEAR          0x09
#define RTC_CENTURY       0x32

#define RTC_STATUS_A      0x0A
#define RTC_STATUS_B      0x0B
#define RTC_STATUS_C      0x0C

/* Status A bits */
#define RTC_UIP           0x80   /* Update In Progress (Status A only) */

/* Status B bits */
#define RTC_SET           0x80   /* Freeze updates for set (Status B only) */
#define RTC_BINARY_MODE   0x04
#define RTC_24H_MODE      0x02

/* Hours register, 12-hour mode */
#define RTC_PM_BIT        0x80

/* bounded retry: enough for a slow tick to complete a full update
 * 2 Hz UIP, ~2 ms window; at a few hundred ns per spin this ishundreds of microseconds,
 * comfortably longer than one tick).
 */
#define RTC_SPIN_LIMIT    100000u

/* sanity bounds for rtc_gettime() output. */
#define RTC_MIN_YEAR      1970u
#define RTC_MAX_YEAR      2100u

static const uint8_t days_in_month[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

/* low-level */

static inline uint8_t rtc_readreg(uint8_t reg) {
    outb(RTC_CMOS_ADDRESS, reg);
    return inb(RTC_CMOS_DATA);
}

static inline void rtc_writereg(uint8_t reg, uint8_t value) {
    outb(RTC_CMOS_ADDRESS, reg);
    outb(RTC_CMOS_DATA, value);
}

/* Read Status A. Do NOT set bit 7 (NMI-disable) on port 0x70 here:
 * on real hardware that bit is a sticky latch and stays set for the
 * rest of the kernel's life unless explicitly cleared, silently
 * masking NMIs (watchdogs, memory-error reporting). The origin
 * kernel this file was ported from wanted that; we do not. */
static inline bool rtc_is_updating(void) {
    outb(RTC_CMOS_ADDRESS, RTC_STATUS_A);
    return (inb(RTC_CMOS_DATA) & RTC_UIP) != 0;
}

/* BCD helpers (public) */

uint8_t rtc_bin2bcd(uint8_t binary) {
    /* Caller contract: binary <= 99. Values above 99 produce
     * well-defined but meaningless output. */
    return (uint8_t)(((binary / 10u) << 4) | (binary % 10u));
}

int rtc_bcd2bin(uint8_t bcd) {
    /* Nibbles above 9 are not valid BCD. The origin kernel trusted
     * the RTC; we still return a value, but mask so a broken byte
     * cannot produce an out-of-range integer. */
    uint8_t lo = (uint8_t)(bcd & 0x0Fu);
    uint8_t hi = (uint8_t)((bcd >> 4) & 0x0Fu);
    if (lo > 9u) lo = 0u;
    if (hi > 9u) hi = 0u;
    return (int)lo + (int)hi * 10;
}

/* calendar helpers */

static inline bool is_leap_year(uint16_t year) {
    return ((year % 4u) == 0u && (year % 100u) != 0u) || ((year % 400u) == 0u);
}

static uint8_t month_days(uint16_t year, uint8_t month) {
    uint8_t d = days_in_month[month - 1u];
    if (month == 2u && is_leap_year(year)) d++;
    return d;
}

/* raw snapshot */

static void read_raw(uint8_t *s, uint8_t *m, uint8_t *h,
                     uint8_t *d, uint8_t *mo, uint8_t *y, uint8_t *c) {
    /* Bounded wait for a non-UIP window. If UIP never clears (wedged
     * or frozen RTC), proceed anyway and let the double-read in
     * rtc_gettime() decide whether the snapshot is consistent. */
    for (uint32_t spin = 0; spin < RTC_SPIN_LIMIT; spin++) {
        if (!rtc_is_updating()) break;
    }
    *s  = rtc_readreg(RTC_SECONDS);
    *m  = rtc_readreg(RTC_MINUTES);
    *h  = rtc_readreg(RTC_HOURS);
    *d  = rtc_readreg(RTC_DAY_OF_MONTH);
    *mo = rtc_readreg(RTC_MONTH);
    *y  = rtc_readreg(RTC_YEAR);
    *c  = rtc_readreg(RTC_CENTURY);
}

/* get */

void rtc_gettime(rtc_time_t *dt) {
    if (!dt) return;

    uint8_t s1, m1, h1, d1, mo1, y1, c1;
    uint8_t s2, m2, h2, d2, mo2, y2, c2;

    read_raw(&s1, &m1, &h1, &d1, &mo1, &y1, &c1);

    /* Read until two consecutive snapshots agree (whole-struct
     * convergence). Bounded: a wedged RTC that never stabilises
     * must not hang the kernel. */
    for (uint32_t tries = 0; tries < RTC_SPIN_LIMIT; tries++) {
        s2 = s1; m2 = m1; h2 = h1; d2 = d1; mo2 = mo1; y2 = y1; c2 = c1;
        read_raw(&s1, &m1, &h1, &d1, &mo1, &y1, &c1);
        if (s1 == s2 && m1 == m2 && h1 == h2 && d1 == d2 &&
            mo1 == mo2 && y1 == y2 && c1 == c2) {
            break;
        }
    }

    uint8_t sb = rtc_readreg(RTC_STATUS_B);
    bool bin = (sb & RTC_BINARY_MODE) != 0;
    bool h24 = (sb & RTC_24H_MODE) != 0;
    bool pm  = !h24 && ((h1 & RTC_PM_BIT) != 0);

    if (!h24) h1 &= (uint8_t)~RTC_PM_BIT;

    if (!bin) {
        s1  = (uint8_t)rtc_bcd2bin(s1);
        m1  = (uint8_t)rtc_bcd2bin(m1);
        h1  = (uint8_t)rtc_bcd2bin(h1);
        d1  = (uint8_t)rtc_bcd2bin(d1);
        mo1 = (uint8_t)rtc_bcd2bin(mo1);
        y1  = (uint8_t)rtc_bcd2bin(y1);
        c1  = (uint8_t)rtc_bcd2bin(c1);
    }

    if (!h24) {
        if (h1 == 12u) h1 = pm ? 12u : 0u;
        else if (pm)   h1 = (uint8_t)(h1 + 12u);
    }

    /* Century: honour the register if present, otherwise apply the
     * POSIX-era rule (year < 70 -> 20xx, else 19xx). The origin
     * kernel hardcoded 20 and would mis-decode 1999 as 2099. */
    uint16_t cent;
    if (c1 != 0u) cent = (uint16_t)c1;
    else          cent = (y1 < 70u) ? 20u : 19u;

    uint16_t full_year = (uint16_t)(cent * 100u + y1);

    /* Clamp to something rtc_get_unixtime() can iterate over without
     * doing thousands of leap-year checks on a garbage read. */
    if (full_year < RTC_MIN_YEAR) full_year = RTC_MIN_YEAR;
    if (full_year > RTC_MAX_YEAR) full_year = RTC_MAX_YEAR;

    /* Clamp fields to calendar-valid ranges so get_unixtime() is safe. */
    if (mo1 < 1u || mo1 > 12u) mo1 = 1u;
    uint8_t dim = month_days(full_year, mo1);
    if (d1 < 1u || d1 > dim) d1 = 1u;
    if (h1 > 23u) h1 = 0u;
    if (m1 > 59u) m1 = 0u;
    if (s1 > 59u) s1 = 0u;

    dt->second  = s1;
    dt->minute  = m1;
    dt->hour    = h1;
    dt->day     = d1;
    dt->month   = mo1;
    dt->century = cent;
    dt->year    = full_year;
}

/* set */

void rtc_settime(const rtc_time_t *dt) {
    if (!dt) return;

    /* Validate before touching the RTC. The origin kernel trusted
     * its caller (a validated syscall); we are called from kernel
     * code and must not write nonsense into CMOS. */
    uint16_t year = dt->year;
    if (year < RTC_MIN_YEAR || year > RTC_MAX_YEAR) return;
    if (dt->month < 1u || dt->month > 12u) return;
    if (dt->day < 1u || dt->day > month_days(year, dt->month)) return;
    if (dt->hour > 23u || dt->minute > 59u || dt->second > 59u) return;

    for (uint32_t spin = 0; spin < RTC_SPIN_LIMIT; spin++) {
        if (!rtc_is_updating()) break;
    }

    uint8_t sb_orig = rtc_readreg(RTC_STATUS_B);
    bool bin = (sb_orig & RTC_BINARY_MODE) != 0;

    /* Freeze updates (SET=1) and force 24h mode; preserve every
     * other Status B bit (DM, 12/24, SQWE, UI/periodic/alarm IE). */
    uint8_t sb_set = (uint8_t)((sb_orig | RTC_SET | RTC_24H_MODE) & ~0x40u);
    rtc_writereg(RTC_STATUS_B, sb_set);

    uint8_t s  = dt->second;
    uint8_t m  = dt->minute;
    uint8_t h  = dt->hour;
    uint8_t d  = dt->day;
    uint8_t mo = dt->month;
    uint8_t y  = (uint8_t)(year % 100u);
    uint8_t c  = (uint8_t)((year / 100u) % 100u);

    if (!bin) {
        s  = rtc_bin2bcd(s);
        m  = rtc_bin2bcd(m);
        h  = rtc_bin2bcd(h);
        d  = rtc_bin2bcd(d);
        mo = rtc_bin2bcd(mo);
        y  = rtc_bin2bcd(y);
        c  = rtc_bin2bcd(c);
    }

    rtc_writereg(RTC_SECONDS,      s);
    rtc_writereg(RTC_MINUTES,      m);
    rtc_writereg(RTC_HOURS,        h);
    rtc_writereg(RTC_DAY_OF_MONTH, d);
    rtc_writereg(RTC_MONTH,        mo);
    rtc_writereg(RTC_YEAR,         y);
    rtc_writereg(RTC_CENTURY,      c);

    /* Restore the ORIGINAL Status B, not a snapshot derived from a
     * pre-write read. */
    rtc_writereg(RTC_STATUS_B, sb_orig);

    /* Reading Status C clears any pending update/alarm/periodic IRQ
     * flags that the SET freeze may have latched. Required. */
    (void)rtc_readreg(RTC_STATUS_C);
}

/* unix time */

uint64_t rtc_get_unixtime(void) {
    rtc_time_t dt;
    rtc_gettime(&dt);

    /* rtc_gettime clamps year/month/day, so these loops are bounded
     * (max ~130 year iterations, 12 month iterations) even on a
     * broken RTC. */
    uint64_t days = 0;
    for (uint16_t y = RTC_MIN_YEAR; y < dt.year; y++) {
        days += is_leap_year(y) ? 366ULL : 365ULL;
    }
    for (uint8_t mo = 1u; mo < dt.month; mo++) {
        days += month_days(dt.year, mo);
    }
    if (dt.day > 0u) days += (uint64_t)(dt.day - 1u);

    return days * 86400ULL +
           (uint64_t)dt.hour * 3600ULL +
           (uint64_t)dt.minute * 60ULL +
           (uint64_t)dt.second;
}

void rtc_set_unixtime(uint64_t unix_time) {
    rtc_time_t dt = {0};

    dt.second = (uint8_t)(unix_time % 60ULL);
    unix_time /= 60ULL;
    dt.minute = (uint8_t)(unix_time % 60ULL);
    unix_time /= 60ULL;
    dt.hour = (uint8_t)(unix_time % 24ULL);
    unix_time /= 24ULL;                     /* now: days since epoch */

    uint64_t days = unix_time;

    uint16_t year = 1970u;
    while (days >= (is_leap_year(year) ? 366ULL : 365ULL)) {
        days -= is_leap_year(year) ? 366ULL : 365ULL;
        year++;
        if (year > RTC_MAX_YEAR) return;    /* refuse out-of-range */
    }

    uint8_t month = 1u;
    while (month < 12u) {
        uint8_t md = month_days(year, month);
        if (days < md) break;
        days -= md;
        month++;
    }

    dt.year    = year;
    dt.month   = month;
    dt.day     = (uint8_t)(days + 1ULL);
    dt.century = (uint16_t)(year / 100u);

    rtc_settime(&dt);
}

void rtc_init(void) {
    rtc_time_t dt;
    rtc_gettime(&dt);
    uint64_t dt_unix = rtc_get_unixtime();
    if (dt_unix > 0) {
        klog("• RTC      [OK] time=%u:%u:%u, date=%u.%u.%u, unix=%llu\n",
            (unsigned)dt.hour, (unsigned)dt.minute, (unsigned)dt.second,
            (unsigned)dt.day, (unsigned)dt.month, (unsigned)dt.year,
            (unsigned long long)dt_unix);
        return;
    }
    klog("• RTC      [FAILED] unixtime = 0\n");
}
