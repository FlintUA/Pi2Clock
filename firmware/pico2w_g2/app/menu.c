#include "menu.h"
#include <string.h>

static const menu_item_info_t items[MI_COUNT] = {
    [MI_DISPLAY]    = {MK_SUB, 0, 0},
    [MI_LANGUAGE]   = {MK_CHOICE, 0, 2},     // ui_lang_t
    [MI_TIME]       = {MK_SUB, 0, 0},
    [MI_LEDS]       = {MK_SUB, 0, 0},
    [MI_QUIET]      = {MK_SUB, 0, 0},
    [MI_SIGNALS]    = {MK_SUB, 0, 0},
    [MI_VCMD]       = {MK_ACTION, 0, 0},     // voice commands: teach and try (0.15.0)
    [MI_QUIET_ON]   = {MK_CHOICE, 0, 1},
    [MI_QUIET_START] = {MK_RANGE, 0, 95},   // quarter hours of the day
    [MI_QUIET_END]  = {MK_RANGE, 0, 95},
    [MI_QUIET_OFF_START] = {MK_RANGE, 0, 95}, [MI_QUIET_OFF_END] = {MK_RANGE, 0, 95},   // days off (0.15.7)
    [MI_QUIET_DAYS] = {MK_SUB, 0, 0},
    [MI_QD_1] = {MK_CHOICE, 0, 1}, [MI_QD_2] = {MK_CHOICE, 0, 1}, [MI_QD_3] = {MK_CHOICE, 0, 1}, [MI_QD_4] = {MK_CHOICE, 0, 1},
    [MI_QD_5] = {MK_CHOICE, 0, 1}, [MI_QD_6] = {MK_CHOICE, 0, 1}, [MI_QD_7] = {MK_CHOICE, 0, 1},
    [MI_QA_ALARM]   = {MK_CHOICE, 0, 2},     // quiet_action_t: sound and light, light only, nothing
    [MI_QA_TIMER]   = {MK_CHOICE, 0, 2},
    [MI_QA_CHIME]   = {MK_CHOICE, 0, 2},
    [MI_QA_HALF]    = {MK_CHOICE, 0, 2},
    [MI_QA_BIRTHDAY] = {MK_CHOICE, 0, 2},
    [MI_CHIME]      = {MK_CHOICE, 0, 3},     // off, strikes, double beep, voice (0.14.0)
    [MI_CHIME_MELODY] = {MK_CHOICE, 0, 1},
    [MI_HALF]       = {MK_CHOICE, 0, 1},
    [MI_VOICE]      = {MK_CHOICE, 0, 2},     // spoken messages: off / important / all (0.13.8)
    [MI_CHIME_VOLUME] = {MK_RANGE, 0, 20},   // 0..100 % in steps of 5
    [MI_NETWORK]    = {MK_SUB, 0, 0},           // 0.10.0: was the state page itself
    [MI_NET_SELECT] = {MK_ACTION, 0, 0},
    [MI_NET_INFO]   = {MK_INFO, 0, 0},
    [MI_ABOUT]      = {MK_INFO, 0, 0},
    [MI_FACE]       = {MK_CHOICE, 0, 3},     // 0 classic, 1 seven-segment, 2 pixel, 3 smooth
    [MI_FONT]       = {MK_CHOICE, 0, 1},     // 0 pixel, 1 smooth
    [MI_BRIGHTNESS] = {MK_RANGE, 1, 16},
    [MI_BRIGHTNESS_NIGHT] = {MK_RANGE, 1, 16},   // 0.8.3
    [MI_FLIP]       = {MK_CHOICE, 0, 1},
    [MI_SHIFT]      = {MK_CHOICE, 0, 1},     // 0.8.4 burn-in protection
    [MI_TEST]       = {MK_SUB, 0, 0},
    [MI_BT]         = {MK_SUB, 0, 0},
    [MI_BT_SPEAKER] = {MK_ACTION, 0, 0},     // the speaker list (search)
    [MI_BT_CONNECT] = {MK_ACTION, 0, 0},     // connect / disconnect the chosen speaker
    [MI_BT_VOLUME]  = {MK_RANGE, 0, 30},
    [MI_BT_R_MUSIC] = {MK_CHOICE, 0, 1}, [MI_BT_R_CHIME] = {MK_CHOICE, 0, 1},   // 0 clock, 1 speaker
    [MI_BT_R_ALARM] = {MK_CHOICE, 0, 1}, [MI_BT_R_TIMER] = {MK_CHOICE, 0, 1},
    [MI_BT_FORGET]  = {MK_ACTION, 0, 0},
    [MI_VOLUME]     = {MK_RANGE, 0, 50},     // speech and music, 0..100 % in steps of 2 (the knob's step), 1.2.0
    [MI_ALARM_VOLUME] = {MK_RANGE, 0, 20},   // 0..100 % in steps of 5
    [MI_ALARM_RAMP] = {MK_CHOICE, 0, 1},     // the fade-in of the alarm
    [MI_T_DISPLAY]  = {MK_ACTION, 0, 0}, [MI_T_KEYS] = {MK_ACTION, 0, 0}, [MI_T_LEDS] = {MK_ACTION, 0, 0},
    [MI_T_SOUND]    = {MK_ACTION, 0, 0}, [MI_T_CARD] = {MK_ACTION, 0, 0}, [MI_T_SENSORS] = {MK_ACTION, 0, 0},
    [MI_T_VOICE]    = {MK_ACTION, 0, 0},     // voice and signals demo (0.14.8)
    [MI_T_MIC]      = {MK_ACTION, 0, 0},     // microphone level and speaker check (0.14.9)
    [MI_SYNC]       = {MK_ACTION, 0, 0},
    [MI_SET_TIME]   = {MK_DATETIME, 0, 0},
    [MI_LED_BRIGHTNESS] = {MK_RANGE, 0, 20},   // levels, app/led_level.h; 0 off (0.14.0, were 10..100 %)
    [MI_LED_NIGHT]  = {MK_RANGE, 0, 20},
    [MI_LED_NIGHT_FROM] = {MK_RANGE, 0, 95},   // quarter hours; the LEDs' own night (0.14.0)
    [MI_LED_NIGHT_TO] = {MK_RANGE, 0, 95},
    [MI_EXACT]      = {MK_CHOICE, 0, 1},     // the word "ровно" after a whole hour (0.14.7)
};

// 0.14.3 (user): the LEDs moved into SIGNALS, they are signals too.
static const menu_item_t root_rows[] = {MI_DISPLAY, MI_LANGUAGE, MI_TIME, MI_QUIET, MI_SIGNALS, MI_VCMD, MI_BT, MI_NETWORK, MI_ABOUT,
                                        MI_TEST};
// "Звук" (0.9.9, was "Bluetooth"; 1.2.0: all the volumes first, then where each sound goes, then the speaker).
// Twelve rows: the most a list may have (MENU_MAX_ROWS).
static const menu_item_t bt_rows[] = {MI_VOLUME, MI_CHIME_VOLUME, MI_ALARM_VOLUME, MI_ALARM_RAMP, MI_BT_VOLUME,
                                      MI_BT_R_MUSIC, MI_BT_R_CHIME, MI_BT_R_ALARM, MI_BT_R_TIMER,
                                      MI_BT_SPEAKER, MI_BT_CONNECT, MI_BT_FORGET};
static const menu_item_t net_rows[] = {MI_NET_SELECT, MI_NET_INFO};
static const menu_item_t test_rows[] = {MI_T_DISPLAY, MI_T_KEYS, MI_T_LEDS, MI_T_SOUND, MI_T_CARD, MI_T_SENSORS, MI_T_VOICE, MI_T_MIC};
static const menu_item_t quiet_rows[] = {MI_QUIET_ON, MI_QUIET_START, MI_QUIET_END, MI_QUIET_OFF_START, MI_QUIET_OFF_END,
                                         MI_QUIET_DAYS, MI_QA_ALARM, MI_QA_TIMER, MI_QA_CHIME, MI_QA_HALF, MI_QA_BIRTHDAY};
static const menu_item_t qday_rows[] = {MI_QD_1, MI_QD_2, MI_QD_3, MI_QD_4, MI_QD_5, MI_QD_6, MI_QD_7};
static const menu_item_t signal_rows[] = {MI_CHIME, MI_CHIME_MELODY, MI_HALF, MI_VOICE, MI_EXACT,
                                          MI_LED_BRIGHTNESS, MI_LED_NIGHT, MI_LED_NIGHT_FROM, MI_LED_NIGHT_TO};
static const menu_item_t led_rows[] = {MI_LED_BRIGHTNESS, MI_LED_NIGHT, MI_LED_NIGHT_FROM, MI_LED_NIGHT_TO};
static const menu_item_t display_rows[] = {MI_FACE, MI_FONT, MI_BRIGHTNESS, MI_BRIGHTNESS_NIGHT, MI_FLIP, MI_SHIFT};
static const menu_item_t time_rows[] = {MI_SYNC, MI_SET_TIME};

const menu_item_info_t *menu_info(menu_item_t item) { return item < MI_COUNT ? &items[item] : NULL; }

unsigned menu_children(menu_item_t parent, menu_item_t out[], unsigned max) {
    const menu_item_t *rows = root_rows;
    unsigned n = sizeof root_rows / sizeof root_rows[0];
    if (parent == MI_DISPLAY) { rows = display_rows; n = sizeof display_rows / sizeof display_rows[0]; }
    else if (parent == MI_TIME) { rows = time_rows; n = sizeof time_rows / sizeof time_rows[0]; }
    else if (parent == MI_LEDS) { rows = led_rows; n = sizeof led_rows / sizeof led_rows[0]; }
    else if (parent == MI_QUIET) { rows = quiet_rows; n = sizeof quiet_rows / sizeof quiet_rows[0]; }
    else if (parent == MI_QUIET_DAYS) { rows = qday_rows; n = sizeof qday_rows / sizeof qday_rows[0]; }
    else if (parent == MI_NETWORK) { rows = net_rows; n = sizeof net_rows / sizeof net_rows[0]; }
    else if (parent == MI_BT) { rows = bt_rows; n = sizeof bt_rows / sizeof bt_rows[0]; }
    else if (parent == MI_TEST) { rows = test_rows; n = sizeof test_rows / sizeof test_rows[0]; }
    else if (parent == MI_SIGNALS) { rows = signal_rows; n = sizeof signal_rows / sizeof signal_rows[0]; }
    else if (parent != MI_ROOT) n = 0;
    for (unsigned i = 0; i < n && i < max; ++i) out[i] = rows[i];
    return n;
}

menu_item_t menu_selected(const menu_t *m) {
    menu_item_t rows[MENU_MAX_ROWS];
    unsigned n = menu_children(m->parent, rows, MENU_MAX_ROWS);
    return m->cursor < n ? rows[m->cursor] : MI_ROOT;
}

void menu_open(menu_t *m) {
    memset(m, 0, sizeof *m);
    m->parent = MI_ROOT;
    m->mode = MENU_LIST;
}

static menu_result_t result(menu_result_kind_t k, menu_item_t item, int value) {
    menu_result_t r = {k, item, value};
    return r;
}
static menu_result_t none(void) { return result(MENU_R_NONE, MI_ROOT, 0); }

unsigned menu_days_in_month(unsigned year, unsigned month) {
    static const unsigned char d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 31;
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return d[month - 1] + (month == 2 && leap ? 1u : 0u);
}

static int wrap(int v, int lo, int hi) {
    int n = hi - lo + 1;
    return lo + (((v - lo) % n) + n) % n;
}

static void dt_change(menu_t *m, int steps) {
    static const int lo[DT_FIELDS] = {1, 1, 2024, 0, 0}, hi[DT_FIELDS] = {31, 12, 2099, 23, 59};
    int h = m->field == DT_DAY ? (int)menu_days_in_month(m->dt[DT_YEAR], m->dt[DT_MONTH]) : hi[m->field];
    if (m->field == DT_YEAR) {          // years do not wrap
        int y = (int)m->dt[DT_YEAR] + steps;
        m->dt[DT_YEAR] = (uint16_t)(y < lo[DT_YEAR] ? lo[DT_YEAR] : y > hi[DT_YEAR] ? hi[DT_YEAR] : y);
    } else m->dt[m->field] = (uint16_t)wrap((int)m->dt[m->field] + steps, lo[m->field], h);
    unsigned dim = menu_days_in_month(m->dt[DT_YEAR], m->dt[DT_MONTH]);   // 31.03 -> February: 28/29
    if (m->dt[DT_DAY] > dim) m->dt[DT_DAY] = (uint16_t)dim;
}

menu_result_t menu_rotate(menu_t *m, int steps, const menu_ctx_t *ctx) {
    if (!steps) return none();
    if (m->mode == MENU_LIST) {
        menu_item_t rows[MENU_MAX_ROWS];
        int n = (int)menu_children(m->parent, rows, MENU_MAX_ROWS);
        m->cursor = (unsigned)wrap((int)m->cursor + steps, 0, n - 1);
        return none();
    }
    if (m->mode == MENU_INFO) {
        int last = ctx && ctx->info_lines > 4 ? (int)ctx->info_lines - 4 : 0, s = (int)m->scroll + steps;
        m->scroll = (unsigned)(s < 0 ? 0 : s > last ? last : s);
        return none();
    }
    if (m->mode == MENU_DATETIME) { dt_change(m, steps); return none(); }
    const menu_item_info_t *in = &items[m->open];
    if (in->kind == MK_CHOICE) m->draft = wrap(m->draft + steps, in->min, in->max);
    else {
        int v = m->draft + steps;
        m->draft = v < in->min ? in->min : v > in->max ? in->max : v;
    }
    return result(MENU_R_PREVIEW, m->open, m->draft);
}

menu_result_t menu_press(menu_t *m, const menu_ctx_t *ctx) {
    if (m->mode == MENU_VALUE) {
        m->mode = MENU_LIST;
        return result(MENU_R_COMMIT, m->open, m->draft);
    }
    if (m->mode == MENU_INFO) { m->mode = MENU_LIST; return none(); }
    if (m->mode == MENU_DATETIME) {
        if (m->field + 1 < DT_FIELDS) { m->field = (menu_dt_field_t)(m->field + 1); return none(); }
        m->mode = MENU_LIST;
        return result(MENU_R_SET_TIME, MI_SET_TIME, 0);
    }
    menu_item_t it = menu_selected(m);
    if (it >= MI_COUNT) return none();
    switch (items[it].kind) {
    case MK_SUB:
        m->root_cursor = m->cursor; m->parent = it; m->cursor = 0;
        return none();
    case MK_CHOICE: case MK_RANGE: {
        int v = ctx ? ctx->value[it] : items[it].min;
        if (v < items[it].min) v = items[it].min;
        if (v > items[it].max) v = items[it].max;
        m->mode = MENU_VALUE; m->open = it; m->draft = m->original = v;
        return result(MENU_R_PREVIEW, it, v);
    }
    case MK_ACTION: return result(MENU_R_ACTION, it, 0);
    case MK_INFO: m->mode = MENU_INFO; m->open = it; m->scroll = 0; return none();
    case MK_DATETIME:
        m->mode = MENU_DATETIME; m->open = it; m->field = DT_DAY;
        if (ctx) {
            m->dt[DT_DAY] = ctx->day; m->dt[DT_MONTH] = ctx->month; m->dt[DT_YEAR] = ctx->year;
            m->dt[DT_HOUR] = ctx->hour; m->dt[DT_MINUTE] = ctx->minute;
        }
        if (m->dt[DT_YEAR] < 2024 || m->dt[DT_YEAR] > 2099) m->dt[DT_YEAR] = 2026;
        if (m->dt[DT_MONTH] < 1 || m->dt[DT_MONTH] > 12) m->dt[DT_MONTH] = 1;
        if (m->dt[DT_DAY] < 1) m->dt[DT_DAY] = 1;
        if (m->dt[DT_DAY] > menu_days_in_month(m->dt[DT_YEAR], m->dt[DT_MONTH]))
            m->dt[DT_DAY] = (uint16_t)menu_days_in_month(m->dt[DT_YEAR], m->dt[DT_MONTH]);
        if (m->dt[DT_HOUR] > 23) m->dt[DT_HOUR] = 0;
        if (m->dt[DT_MINUTE] > 59) m->dt[DT_MINUTE] = 0;
        return none();
    }
    return none();
}

menu_result_t menu_back(menu_t *m) {
    switch (m->mode) {
    case MENU_VALUE: m->mode = MENU_LIST; return result(MENU_R_REVERT, m->open, m->original);
    case MENU_INFO: m->mode = MENU_LIST; return none();
    case MENU_DATETIME:
        if (m->field > DT_DAY) m->field = (menu_dt_field_t)(m->field - 1);
        else m->mode = MENU_LIST;
        return none();
    case MENU_LIST: break;
    }
    if (m->parent == MI_ROOT) return result(MENU_R_EXIT, MI_ROOT, 0);
    m->parent = MI_ROOT; m->cursor = m->root_cursor;
    return none();
}

menu_result_t menu_leave(menu_t *m) {
    menu_result_t r = m->mode == MENU_VALUE ? result(MENU_R_REVERT, m->open, m->original) : result(MENU_R_EXIT, MI_ROOT, 0);
    menu_open(m);
    return r;
}
