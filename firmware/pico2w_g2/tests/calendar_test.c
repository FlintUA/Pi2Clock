#include <assert.h>
#include "calendar.h"

int main(void) {
    assert(calendar_iso_week(2026, 11, 30) == 49);   // Monday
    assert(calendar_iso_week(2026, 1, 1) == 1);      // Thursday
    assert(calendar_iso_week(2027, 1, 1) == 53);     // Friday: still week 53 of 2026
    assert(calendar_iso_week(2026, 12, 31) == 53);
    assert(calendar_iso_week(2024, 12, 30) == 1);    // Monday of week 1 of 2025
    assert(calendar_iso_week(2021, 1, 3) == 53);     // Sunday, week 53 of 2020
    assert(calendar_iso_week(2023, 1, 1) == 52);     // Sunday, week 52 of 2022
    assert(calendar_iso_week(2028, 12, 31) == 52);
    return 0;
}
