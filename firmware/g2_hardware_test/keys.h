#pragma once
#include <stdbool.h>

// G2 inputs: two encoders (TIMER CLK GP13 DT GP12 SW GP19, VOLUME CLK GP15 DT GP14 SW GP20;
// pull-ups, switches active low) and five TTP223 touch keys (GP21 ALARM, GP22 MODE, GP26 MINUS,
// GP27 SETTINGS/PLUS, GP28 TIMER_MODE; outputs active high, pull-downs so an unplugged key reads 0).
void keys_init(void);
void keys_start(unsigned seconds);   // print events and show a live screen
void keys_stop(void);
bool keys_active(void);
void keys_service(void);             // call every main-loop pass
void keys_draw(void);                // live OLED screen
void keys_invert(bool on);           // touch keys report LOW as touched (TTP223 active-low mode)
