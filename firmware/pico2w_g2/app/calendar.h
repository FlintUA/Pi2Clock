#pragma once
#include <stdint.h>
// ISO 8601 week number (1..53) of a Gregorian date: weeks start on Monday, week 1 contains the
// first Thursday of the year. Shown next to the year on the large clock layout (G2 0.4.5).
uint8_t calendar_iso_week(uint16_t year, uint8_t month, uint8_t day);
