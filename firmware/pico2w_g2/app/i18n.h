#pragma once
#include <stdint.h>

// Language of the OLED texts (G2 0.4, user request 2026-11-30: Russian and German; English stays
// for development and kits). The USB log stays English. Strings are UTF-8; every language must
// use the same printf conversions in the same order (host test g2_i18n checks it).
typedef enum { LANG_RU, LANG_DE, LANG_EN, LANG_COUNT } ui_lang_t;

#define UI_TEXTS(X) \
    X(T_VERSION,          "version %s",                  "версия %s",                     "Version %s") \
    X(T_RTC_FAIL,         "RTC not responding",          "Часы RTC не отвечают",          "RTC antwortet nicht") \
    X(T_TIME_NOT_SET,     "Time not set",                "Время не установлено",          "Uhrzeit nicht gestellt") \
    X(T_HPA,              "%.0f hPa",                    "%.0f гПа",                      "%.0f hPa") \
    X(T_RADIO_OFF,        "Radio off",                   "Радио выкл.",                   "Funk aus") \
    X(T_WIFI_NONE,        "No Wi-Fi set",                "Wi-Fi не задан",                "Kein WLAN") \
    X(T_WIFI_JOINING,     "Wi-Fi...",                    "Wi-Fi...",                      "WLAN...") \
    X(T_WIFI_OK,          "Wi-Fi",                       "Wi-Fi",                         "WLAN") \
    X(T_WIFI_OFFLINE,     "Wi-Fi offline",               "Wi-Fi нет связи",               "WLAN offline") \
    X(T_NTP_AGO,          "%s  NTP %lu min ago",         "%s  NTP %lu мин назад",         "%s  NTP vor %lu min") \
    X(T_NTP_WAIT,         "%s  NTP waiting",             "%s  ждём NTP",                  "%s  NTP wartet") \
    X(T_VOLUME,           "Volume",                      "Громкость",                     "Lautstärke") \
    X(T_MUTED,            "Muted",                       "Звук выключен",                 "Stumm") \
    X(T_TIMER_N,          "TIMER %u",                    "ТАЙМЕР %u",                     "TIMER %u") \
    X(T_TIMER_SET_N,      "TIMER %u  SET",               "ТАЙМЕР %u  УСТАНОВКА",          "TIMER %u  EINSTELLEN") \
    X(T_ST_RUNNING,       "running",                     "идёт",                          "läuft") \
    X(T_ST_PAUSED,        "paused",                      "пауза",                         "Pause") \
    X(T_ST_FINISHED,      "finished",                    "завершён",                      "abgelaufen") \
    X(T_ST_STOPPED,       "stopped",                     "стоп",                          "gestoppt") \
    X(T_OF,               "of %s",                       "из %s",                         "von %s") \
    X(T_HOURS,            "hours",                       "часы",                          "Stunden") \
    X(T_MINUTES,          "minutes",                     "минуты",                        "Minuten") \
    X(T_SECONDS,          "seconds",                     "секунды",                       "Sekunden") \
    X(T_FINISHED_BIG,     "FINISHED",                    "ЗАВЕРШЁН",                      "ABGELAUFEN") \
    X(T_DURATION_TIMER,   "%s timer",                    "таймер на %s",                  "Timer %s") \
    X(T_MORE,             "+%u more",                    "ещё %u",                        "+%u weitere") \
    X(T_TOUCH_ANY,        "touch any key",               "коснитесь любой",               "Taste berühren") \
    X(T_HINT_SET,         "set",                         "установлено",                   "eingestellt") \
    X(T_HINT_CANCELLED,   "cancelled",                   "отменено",                      "abgebrochen") \
    X(T_HINT_RESET,       "reset",                       "сброшено",                      "zurückgesetzt") \
    X(T_HINT_SAVED,       "saved",                       "сохранено",                     "gespeichert") \
    X(T_HINT_STOP_FIRST,  "stop the timer first",        "сначала остановите",            "erst Timer stoppen") \
    X(T_ALARMS,           "ALARMS",                      "БУДИЛЬНИКИ",                    "WECKER") \
    X(T_HINT_ONOFF,       "SETTINGS: on/off",            "SETTINGS: вкл/выкл",            "SETTINGS: an/aus") \
    X(T_ON,               "On",                          "Вкл",                           "An") \
    X(T_OFF,              "Off",                         "Выкл",                          "Aus") \
    X(T_DAILY,            "Daily",                       "Ежедн.",                        "Täglich") \
    X(T_WEEKDAYS,         "Mon-Fri",                     "Пн-Пт",                         "Mo-Fr") \
    X(T_WEEKEND,          "Sat-Sun",                     "Сб-Вс",                         "Sa-So") \
    X(T_DAY_LETTERS,      "MTWTFSS",                     "ПВСЧПСВ",                       "MDMDFSS") \
    X(T_CUSTOM,           "Custom...",                   "Свои дни...",                   "Eigene...") \
    X(T_SIGNAL,           "Signal",                      "Сигнал",                        "Signal") \
    X(T_MUSIC_N,          "Music %u",                    "Музыка %u",                     "Musik %u") \
    X(T_RANDOM,           "Random",                      "Случайно",                      "Zufall") \
    X(T_ALARM_VOLUME_ROW, "Alarm volume %u %%",          "Громкость будильника %u %%",    "Weckerlautst. %u %%") \
    X(T_FADE_SUFFIX,      ", fade-in",                   ", нараст.",                     ", einbl.") \
    X(T_ALARM_N,          "ALARM %u",                    "БУДИЛЬНИК %u",                  "WECKER %u") \
    X(T_F_ONOFF,          "on / off",                    "вкл / выкл",                    "an / aus") \
    X(T_F_HOUR,           "hour",                        "час",                           "Stunde") \
    X(T_F_MINUTE,         "minute",                      "минута",                        "Minute") \
    X(T_F_DAYS,           "days",                        "дни",                           "Tage") \
    X(T_F_DAY_EACH,       "single days",                 "по дням",                       "einzelne Tage") \
    X(T_F_SOUND,          "sound",                       "звук",                          "Ton") \
    X(T_F_TRACK,          "music track",                 "трек",                          "Titel") \
    X(T_HINT_LISTEN,      "SETTINGS: listen",            "SETTINGS: слушать",             "SETTINGS: anhören") \
    X(T_HINT_STOP_LISTEN, "SETTINGS: stop listening",    "SETTINGS: стоп",                "SETTINGS: Stopp") \
    X(T_HINT_NEXT_BACK,   "press: next  MINUS: back",    "нажать: далее  MINUS: назад",   "Drücken: weiter  MINUS: zurück") \
    X(T_HINT_ONE_DAY,     "choose at least one day",     "выберите хотя бы один день",    "mind. einen Tag wählen") \
    X(T_HINT_SWITCHED_ON, "switched on",                 "включён",                       "aktiviert") \
    X(T_HINT_SWITCHED_OFF,"switched off",                "выключен",                      "deaktiviert") \
    X(T_HINT_FADE_ON,     "fade-in on",                  "нарастание вкл",                "Einblenden an") \
    X(T_HINT_FADE_OFF,    "fade-in off",                 "нарастание выкл",               "Einblenden aus") \
    X(T_ALARM_VOLUME,     "ALARM VOLUME",                "ГРОМКОСТЬ БУДИЛЬНИКА",          "WECKERLAUTSTÄRKE") \
    X(T_FADE_LINE,        "%u %%   fade-in 10 s: %s",    "%u %%   нарастание 10 с: %s",   "%u %%   Einblenden 10 s: %s") \
    X(T_HINT_FADE_SAVE,   "SETTINGS: fade-in  press: save", "SETTINGS: нарастание  нажать: сохр.", "SETTINGS: Einbl.  Drücken: speich.") \
    X(T_HINT_RINGING,     "ALARM: stop   TIMER MODE: snooze", "ALARM: стоп   TIMER MODE: повтор", "ALARM: Stopp   TIMER MODE: später") \
    X(T_HAPPY_BIRTHDAY,   "HAPPY BIRTHDAY",              "С ДНЁМ РОЖДЕНИЯ",               "ALLES GUTE ZUM GEBURTSTAG") \
    X(T_BIRTHDAY_LINE,    "Birthday %u  %02u.%02u.",     "День рождения %u  %02u.%02u.",  "Geburtstag %u  %02u.%02u.") \
    X(T_TURNS,            "turns %u",                    "исполняется %u",                "wird %u") \
    X(T_NEXT_ALARM,       "Next alarm",                  "Следующий будильник",           "Nächster Wecker") \
    X(T_SNOOZED_LINE,     "Snoozed %d: %02u:%02u",       "Отложен %d: %02u:%02u",         "Verschoben %d: %02u:%02u") \
    X(T_NEXT_LINE,        "%s %02u.%02u. %02u:%02u  (alarm %d)", "%s %02u.%02u. %02u:%02u  (буд. %d)", "%s %02u.%02u. %02u:%02u  (Nr. %d)") \
    X(T_NONE_ENABLED,     "None enabled",                "Все выключены",                 "Keiner aktiv") \
    X(T_MISSED_LINE,      "Missed alarm %d %02u:%02u", "Пропущен будильник %d %02u:%02u", "Verpasst: Wecker %d %02u:%02u") \
    X(T_SNOOZE_CANCELLED, "Snooze cancelled",            "Повтор отменён",                "Schlummern beendet") \
    X(T_ALL_ALARMS,       "all alarms",                  "все будильники",                "alle Wecker") \
    X(T_LONG_PRESS,       "long press",                  "долгое касание",                "lang") \
    X(T_SHORT_PRESS,      "short press",                 "короткое касание",              "kurz") \
    X(T_EDITOR_IDLE,      "not saved",                   "не сохранено",                  "nicht gespeichert") \
    X(T_MUSIC,            "MUSIC",                       "МУЗЫКА",                        "MUSIK") \
    X(T_MODE_SHUF,        "Shuffle",                     "Случайно",                      "Zufall") \
    X(T_MODE_REP1,        "Repeat one",                  "Повтор трека",                  "Titel wiederh.") \
    X(T_MODE_NORM,        "In order",                    "По порядку",                    "Der Reihe nach") \
    X(T_TRACK_OF,         "%u / %u",                     "%u из %u",                      "%u von %u") \
    X(T_SLEEP_MIN,        "sleep %u min",                "сон %u мин",                    "Schlaf %u min") \
    X(T_SLEEP_OFF,        "sleep off",                   "сон выкл",                      "Schlaf aus") \
    X(T_NO_MUSIC,         "No music on the card",        "Нет музыки на карте",           "Keine Musik auf der Karte") \
    X(T_CARD_ERROR,       "Card error",                  "Ошибка карты",                  "Kartenfehler") \
    X(T_HINT_PLAYER_KEYS, "MODE: clock  hold: stop",     "MODE: часы  долго: стоп",       "MODE: Uhr  lang: Stopp") \
    X(T_LANGUAGE_NAME,    "English",                     "Русский",                       "Deutsch")

typedef enum {
#define UI_TEXT_ID(id, en, ru, de) id,
    UI_TEXTS(UI_TEXT_ID)
#undef UI_TEXT_ID
    T_COUNT
} ui_text_t;

void i18n_set(ui_lang_t lang);
ui_lang_t i18n_get(void);
const char *T(ui_text_t id);
const char *i18n_text(ui_lang_t lang, ui_text_t id);
const char *i18n_weekday(uint8_t weekday);     // 1 = Monday; "Пн" / "Mo" / "Mon"
const char *i18n_code(ui_lang_t lang);         // "ru", "de", "en"
