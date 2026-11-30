#include "calendar.h"

static int leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int weekday(int y, int m, int d) {          // 1 = Monday .. 7 = Sunday (Sakamoto)
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;   // 0 = Sunday
    return w == 0 ? 7 : w;
}
static int day_of_year(int y, int m, int d) {
    static const int before[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    return before[m - 1] + d + (m > 2 && leap(y));
}
static int weeks_in(int y) {                        // 53 if Jan 1 is Thursday, or Wednesday in a leap year
    int w = weekday(y, 1, 1);
    return w == 4 || (w == 3 && leap(y)) ? 53 : 52;
}

uint8_t calendar_iso_week(uint16_t year, uint8_t month, uint8_t day) {
    int week = (day_of_year(year, month, day) - weekday(year, month, day) + 10) / 7;
    if (week < 1) return (uint8_t)weeks_in(year - 1);
    if (week > weeks_in(year)) return 1;
    return (uint8_t)week;
}
