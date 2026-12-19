#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MENU_MAX_ROWS 12u             // rows of one list (0.8.4: the top level has nine)

// SETTINGS menu (G2 0.5, structure approved by the user 2026-11-30). Pure navigation logic, host-tested
// (tests/menu_test.c); main.c applies the results and ui.c draws the screens.
//
// Keys (as the alarm list): TIMER encoder turn moves or changes the value, TIMER encoder press or
// SETTINGS short press enters / confirms, MINUS goes back (cancels a value being changed). A value is
// applied live while it is changed (clock face preview, font, brightness, flip, language) and saved only
// on confirmation; MINUS or leaving the menu restores the old value.
typedef enum {
    // top level, in this order
    MI_DISPLAY, MI_LANGUAGE, MI_TIME, MI_QUIET, MI_SIGNALS, MI_VCMD, MI_LEDS, MI_BT, MI_NETWORK, MI_ABOUT, MI_TEST,
    // "Display"
    MI_FACE, MI_FONT, MI_BRIGHTNESS, MI_BRIGHTNESS_NIGHT, MI_FLIP, MI_SHIFT,
    // "Time and date"
    MI_SYNC, MI_SET_TIME,
    // "LEDs" (0.5.1)
    MI_LED_BRIGHTNESS, MI_LED_NIGHT, MI_LED_NIGHT_FROM, MI_LED_NIGHT_TO, MI_EXACT,
    // "Quiet hours" and "Signals" (0.6.0)
    MI_QUIET_ON, MI_QUIET_START, MI_QUIET_END, MI_QUIET_OFF_START, MI_QUIET_OFF_END, MI_QUIET_DAYS,
    MI_QD_1, MI_QD_2, MI_QD_3, MI_QD_4, MI_QD_5, MI_QD_6, MI_QD_7,   // the days off, Monday..Sunday (0.15.7)
    MI_QA_ALARM, MI_QA_TIMER, MI_QA_CHIME, MI_QA_HALF, MI_QA_BIRTHDAY,   // quiet mode per event (0.8.0)
    MI_CHIME, MI_CHIME_MELODY, MI_HALF, MI_CHIME_VOLUME, MI_VOICE,
    // "Check" (0.8.4): hardware tests for assembly and service
    MI_T_DISPLAY, MI_T_KEYS, MI_T_LEDS, MI_T_SOUND, MI_T_CARD, MI_T_SENSORS, MI_T_VOICE, MI_T_MIC,
    // "Bluetooth" (0.9.1)
    MI_BT_SPEAKER, MI_BT_CONNECT, MI_BT_VOLUME, MI_BT_R_MUSIC, MI_BT_R_CHIME, MI_BT_R_ALARM, MI_BT_R_TIMER, MI_BT_FORGET,
    // "Сеть" (0.10.0): the network list (home networks or the clock's own) and the state page
    MI_NET_SELECT, MI_NET_INFO,
    // "Звук" (1.2.0): all volumes in one section
    MI_VOLUME, MI_ALARM_VOLUME, MI_ALARM_RAMP,
    MI_COUNT,
    MI_ROOT = MI_COUNT
} menu_item_t;

typedef enum { MK_SUB, MK_CHOICE, MK_RANGE, MK_ACTION, MK_INFO, MK_DATETIME } menu_kind_t;
typedef enum { MENU_LIST, MENU_VALUE, MENU_INFO, MENU_DATETIME } menu_mode_t;
typedef enum { DT_DAY, DT_MONTH, DT_YEAR, DT_HOUR, DT_MINUTE, DT_FIELDS } menu_dt_field_t;

typedef struct {
    menu_kind_t kind;
    int min, max;                 // CHOICE: 0..n-1 (wraps), RANGE: limits (no wrap)
} menu_item_info_t;

// What main.c must do after an event.
typedef enum {
    MENU_R_NONE,
    MENU_R_PREVIEW,     // apply `value` to `item` live (not saved)
    MENU_R_COMMIT,      // keep `value` for `item` and save the settings
    MENU_R_REVERT,      // restore `value` (the value before editing) for `item`
    MENU_R_ACTION,      // run the action `item` (MI_SYNC)
    MENU_R_SET_TIME,    // write the date and time in menu_t.dt to the clock
    MENU_R_EXIT,        // back to the clock
} menu_result_kind_t;
typedef struct { menu_result_kind_t kind; menu_item_t item; int value; } menu_result_t;

// Values main.c provides when an item is opened.
typedef struct {
    int value[MI_COUNT];          // current value of each CHOICE / RANGE item
    uint16_t year; uint8_t month, day, hour, minute;   // local time, for the date and time editor
    unsigned info_lines;          // number of lines of the open information page
} menu_ctx_t;

typedef struct {
    menu_mode_t mode;
    menu_item_t parent;           // MI_ROOT or a MK_SUB item
    unsigned cursor;              // row in the parent's list
    unsigned root_cursor;         // row of the open submenu in the top level
    menu_item_t open;             // item being changed / shown (MENU_VALUE, MENU_INFO, MENU_DATETIME)
    int draft, original;
    unsigned scroll;              // first line of an information page
    menu_dt_field_t field;        // date and time editor
    uint16_t dt[DT_FIELDS];       // day, month, year, hour, minute
} menu_t;

const menu_item_info_t *menu_info(menu_item_t item);
unsigned menu_children(menu_item_t parent, menu_item_t out[], unsigned max);   // rows of a list
menu_item_t menu_selected(const menu_t *m);   // item under the cursor
void menu_open(menu_t *m);
menu_result_t menu_rotate(menu_t *m, int steps, const menu_ctx_t *ctx);
menu_result_t menu_press(menu_t *m, const menu_ctx_t *ctx);
menu_result_t menu_back(menu_t *m);
menu_result_t menu_leave(menu_t *m);          // ALARM / MODE / idle: revert an open value, exit
unsigned menu_days_in_month(unsigned year, unsigned month);
