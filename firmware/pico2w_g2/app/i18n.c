#include "i18n.h"

static const char *const texts[LANG_COUNT][T_COUNT] = {
#define UI_TEXT_RU(id, en, ru, de) ru,
#define UI_TEXT_DE(id, en, ru, de) de,
#define UI_TEXT_EN(id, en, ru, de) en,
    {UI_TEXTS(UI_TEXT_RU)},
    {UI_TEXTS(UI_TEXT_DE)},
    {UI_TEXTS(UI_TEXT_EN)},
#undef UI_TEXT_RU
#undef UI_TEXT_DE
#undef UI_TEXT_EN
};

static ui_lang_t current = LANG_RU;

void i18n_set(ui_lang_t lang) { current = lang < LANG_COUNT ? lang : LANG_RU; }
ui_lang_t i18n_get(void) { return current; }
const char *i18n_text(ui_lang_t lang, ui_text_t id) {
    return lang < LANG_COUNT && id < T_COUNT ? texts[lang][id] : "";
}
const char *T(ui_text_t id) { return i18n_text(current, id); }

const char *i18n_weekday(uint8_t d) {
    static const char *const names[LANG_COUNT][8] = {
        {"", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"},
        {"", "Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"},
        {"", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},
    };
    return d >= 1 && d <= 7 ? names[current][d] : "";
}

const char *i18n_weekday_full(uint8_t d) {
    static const char *const names[LANG_COUNT][8] = {
        {"", "Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота", "Воскресенье"},
        {"", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"},
        {"", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"},
    };
    return d >= 1 && d <= 7 ? names[current][d] : "";
}

const char *i18n_code(ui_lang_t lang) {
    return lang == LANG_DE ? "de" : lang == LANG_EN ? "en" : "ru";
}
