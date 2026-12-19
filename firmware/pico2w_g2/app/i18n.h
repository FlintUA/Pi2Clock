#pragma once
#include <stdint.h>

// Capitalisation (user request 2026-11-30): a text that starts a line or stands alone (titles, states,
// field names, hints, notices) begins with a capital letter; only fragments inside a line (", нараст.")
// and the words after a colon in a key hint stay lower case. The host test checks it.
// Language of the OLED texts (G2 0.4, user request 2026-11-30: Russian and German; English stays
// for development and kits). The USB log stays English. Strings are UTF-8; every language must
// use the same printf conversions in the same order (host test g2_i18n checks it).
typedef enum { LANG_RU, LANG_DE, LANG_EN, LANG_COUNT } ui_lang_t;

#define UI_TEXTS(X) \
    X(T_VERSION,          "Version %s",                  "Версия %s",                     "Version %s") \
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
    X(T_ST_RUNNING,       "Running",                     "Идёт",                          "Läuft") \
    X(T_ST_PAUSED,        "Paused",                      "Пауза",                         "Pause") \
    X(T_ST_FINISHED,      "Finished",                    "Завершён",                      "Abgelaufen") \
    X(T_ST_STOPPED,       "Stopped",                     "Стоп",                          "Gestoppt") \
    X(T_OF,               "Of %s",                       "Из %s",                         "Von %s") \
    X(T_HOURS,            "Hours",                       "Часы",                          "Stunden") \
    X(T_MINUTES,          "Minutes",                     "Минуты",                        "Minuten") \
    X(T_SECONDS,          "Seconds",                     "Секунды",                       "Sekunden") \
    X(T_FINISHED_BIG,     "FINISHED",                    "ЗАВЕРШЁН",                      "ABGELAUFEN") \
    X(T_DURATION_TIMER,   "Timer of %s",                    "Таймер на %s",                  "Timer %s") \
    X(T_MORE,             "+%u more",                    "Ещё %u",                        "+%u weitere") \
    X(T_TOUCH_ANY,        "Touch any key",               "Коснитесь любой",               "Taste berühren") \
    X(T_HINT_SET,         "Set",                         "Установлено",                   "Eingestellt") \
    X(T_HINT_CANCELLED,   "Cancelled",                   "Отменено",                      "Abgebrochen") \
    X(T_HINT_RESET,       "Reset",                       "Сброшено",                      "Zurückgesetzt") \
    X(T_HINT_SAVED,       "Saved",                       "Сохранено",                     "Gespeichert") \
    X(T_HINT_STOP_FIRST,  "Stop the timer first",        "Сначала остановите",            "Erst Timer stoppen") \
    X(T_ALARMS,           "ALARMS",                      "БУДИЛЬНИКИ",                    "WECKER") \
    X(T_HINT_ONOFF,       "SETTINGS long: on/off",       "SETTINGS долго: вкл/выкл",      "SETTINGS lang: an/aus") \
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
    X(T_F_ONOFF,          "On / Off",                    "Вкл / Выкл",                    "An / Aus") \
    X(T_F_HOUR,           "Hour",                        "Час",                           "Stunde") \
    X(T_F_MINUTE,         "Minute",                      "Минута",                        "Minute") \
    X(T_F_DAYS,           "Days",                        "Дни",                           "Tage") \
    X(T_F_DAY_EACH,       "Single days",                 "По дням",                       "Einzelne Tage") \
    X(T_F_SOUND,          "Sound",                       "Звук",                          "Ton") \
    X(T_F_TRACK,          "Music track",                 "Трек",                          "Titel") \
    X(T_HINT_LISTEN,      "SETTINGS: listen",            "SETTINGS: слушать",             "SETTINGS: anhören") \
    X(T_HINT_STOP_LISTEN, "SETTINGS: stop listening",    "SETTINGS: стоп",                "SETTINGS: Stopp") \
    X(T_HINT_NEXT_BACK,   "Press: next  MINUS: back",    "Нажать: далее  MINUS: назад",   "Drücken: weiter  MINUS: zurück") \
    X(T_HINT_ONE_DAY,     "Choose at least one day",     "Выберите хотя бы один день",    "Mind. einen Tag wählen") \
    X(T_HINT_SWITCHED_ON, "Switched on",                 "Включён",                       "Aktiviert") \
    X(T_HINT_SWITCHED_OFF,"Switched off",                "Выключен",                      "Deaktiviert") \
    X(T_HINT_FADE_ON,     "Fade-in on",                  "Нарастание вкл",                "Einblenden an") \
    X(T_HINT_FADE_OFF,    "Fade-in off",                 "Нарастание выкл",               "Einblenden aus") \
    X(T_ALARM_VOLUME,     "ALARM VOLUME",                "ГРОМКОСТЬ БУДИЛЬНИКА",          "WECKERLAUTSTÄRKE") \
    X(T_FADE_LINE,        "%u %%   fade-in 10 s: %s",    "%u %%   нарастание 10 с: %s",   "%u %%   Einblenden 10 s: %s") \
    X(T_HINT_FADE_SAVE,   "SETTINGS: fade-in  press: save", "SETTINGS: нарастание  нажать: сохр.", "SETTINGS: Einbl.  Drücken: speich.") \
    X(T_HINT_RINGING,     "ALARM: stop   TIMER MODE: snooze", "ALARM: стоп   TIMER MODE: повтор", "ALARM: Stopp   TIMER MODE: später") \
    X(T_HAPPY_BIRTHDAY,   "HAPPY BIRTHDAY",              "С ДНЁМ РОЖДЕНИЯ",               "ALLES GUTE ZUM GEBURTSTAG") \
    X(T_BIRTHDAY_LINE,    "Birthday %u  %02u.%02u.",     "День рождения %u  %02u.%02u.",  "Geburtstag %u  %02u.%02u.") \
    X(T_TURNS,            "Turns %u",                    "Исполняется %u",                "Wird %u") \
    X(T_NEXT_ALARM,       "Next alarm",                  "Следующий будильник",           "Nächster Wecker") \
    X(T_SNOOZED_LINE,     "Snoozed %d: %02u:%02u",       "Отложен %d: %02u:%02u",         "Verschoben %d: %02u:%02u") \
    X(T_NEXT_LINE,        "%s %02u.%02u. %02u:%02u  (alarm %d)", "%s %02u.%02u. %02u:%02u  (буд. %d)", "%s %02u.%02u. %02u:%02u  (Nr. %d)") \
    X(T_NONE_ENABLED,     "None enabled",                "Все выключены",                 "Keiner aktiv") \
    X(T_SAY_TIME,         "Time",                        "Время",                         "Uhrzeit") \
    X(T_SAY_NO_VOICE,     "No voice on the card",        "Нет голоса на карте",           "Keine Stimme auf Karte") \
    X(T_SAY_NO_FILE,      "Voice file missing",          "Нет файла голоса",              "Sprachdatei fehlt") \
    X(T_SAY_BUSY,         "Sound busy",                  "Звук занят",                    "Ton belegt") \
    X(T_MISSED_LINE,      "Missed alarm %d %02u:%02u", "Пропущен будильник %d %02u:%02u", "Verpasst: Wecker %d %02u:%02u") \
    X(T_SNOOZE_CANCELLED, "Snooze cancelled",            "Повтор отменён",                "Schlummern beendet") \
    X(T_ALL_ALARMS,       "All alarms",                  "Все будильники",                "Alle Wecker") \
    X(T_LONG_PRESS,       "Long press",                  "Долгое касание",                "Lang") \
    X(T_SHORT_PRESS,      "Short press",                 "Короткое касание",              "Kurz") \
    X(T_EDITOR_IDLE,      "Not saved",                   "Не сохранено",                  "Nicht gespeichert") \
    X(T_MUSIC,            "MUSIC",                       "МУЗЫКА",                        "MUSIK") \
    X(T_MODE_SHUF,        "Shuffle",                     "Случайно",                      "Zufall") \
    X(T_MODE_REP1,        "Repeat one",                  "Повтор трека",                  "Titel wiederh.") \
    X(T_MODE_NORM,        "In order",                    "По порядку",                    "Der Reihe nach") \
    X(T_TRACK_OF,         "%u / %u",                     "%u из %u",                      "%u von %u") \
    X(T_SLEEP_MIN,        "Sleep %u min",                "Сон %u мин",                    "Schlaf %u min") \
    X(T_SLEEP_OFF,        "Sleep off",                   "Сон выкл",                      "Schlaf aus") \
    X(T_NO_MUSIC,         "No music on the card",        "Нет музыки на карте",           "Keine Musik auf der Karte") \
    X(T_CARD_ERROR,       "Card error",                  "Ошибка карты",                  "Kartenfehler") \
    X(T_HINT_PLAYER_KEYS, "MODE: clock  hold: stop",     "MODE: часы  долго: стоп",       "MODE: Uhr  lang: Stopp") \
    X(T_NO_NETWORK,       "No network",                  "Нет сети",                      "Kein Netzwerk") \
    X(T_TIME_UNCHECKED,   "Time not checked",            "Время не сверено",              "Zeit nicht abgeglichen") \
    X(T_LANGUAGE_NAME,    "English",                     "Русский",                       "Deutsch") \
    X(T_SETTINGS,         "SETTINGS",                    "НАСТРОЙКИ",                     "EINSTELLUNGEN") \
    X(T_M_DISPLAY,        "Display",                     "Экран",                         "Anzeige") \
    X(T_M_LANGUAGE,       "Language",                    "Язык",                          "Sprache") \
    X(T_M_TIME,           "Time and date",               "Время и дата",                  "Uhrzeit und Datum") \
    X(T_M_NETWORK,        "Network",                     "Сеть",                          "Netzwerk") \
    X(T_M_ABOUT,          "About",                       "О часах",                       "Über die Uhr") \
    X(T_M_FACE,           "Clock face",                  "Циферблат",                     "Zifferblatt") \
    X(T_M_FONT,           "Text font",                   "Шрифт текста",                  "Schrift") \
    X(T_M_BRIGHTNESS,     "Brightness by day",           "Яркость днём",                  "Helligkeit am Tag") \
    X(T_M_BRIGHTNESS_NIGHT, "Brightness at night",       "Яркость ночью",                 "Helligkeit nachts") \
    X(T_M_FLIP,           "Flip display",                "Перевернуть экран",             "Anzeige drehen") \
    X(T_M_SYNC,           "Check with Internet",         "Сверить по сети",               "Mit Internet abgleichen") \
    X(T_M_SET_TIME,       "Set manually",                "Установить вручную",            "Manuell stellen") \
    X(T_FACE_CLASSIC,     "Classic",                     "Классический",                  "Klassisch") \
    X(T_FACE_SEG,         "Seven-segment",               "Семисегментный",                "7-Segment") \
    X(T_FACE_PIXEL,       "Pixel",                       "Пиксельный",                    "Pixel") \
    X(T_FACE_SMOOTH,      "Smooth",                      "Сглаженный",                    "Geglättet") \
    X(T_HINT_BACK,        "MINUS: back",                 "MINUS: назад",                  "MINUS: zurück") \
    X(T_HINT_CANCEL,      "MINUS: cancel",               "MINUS: отмена",                 "MINUS: Abbruch") \
    X(T_HINT_MENU_HOLD,   "SETTINGS long: menu",         "SETTINGS долго: меню",          "SETTINGS lang: Menü") \
    X(T_HINT_SYNC_SENT,   "Request sent",                "Запрос отправлен",              "Anfrage gesendet") \
    X(T_HINT_TIME_SET,    "Time set",                    "Время установлено",             "Zeit gestellt") \
    X(T_HINT_BAD_TIME,    "No such time",                "Такого времени нет",            "Diese Zeit gibt es nicht") \
    X(T_HINT_RTC_FAIL,    "Clock not responding",        "Часы не отвечают",              "Uhr antwortet nicht") \
    X(T_F_DAY,            "Day",                         "День",                          "Tag") \
    X(T_F_MONTH,          "Month",                       "Месяц",                         "Monat") \
    X(T_F_YEAR,           "Year",                        "Год",                           "Jahr") \
    X(T_I_STATE,          "State",                       "Состояние",                     "Status") \
    X(T_I_CONNECTED,      "Connected",                   "Подключено",                    "Verbunden") \
    X(T_I_CONNECTING,     "Connecting...",               "Подключение...",                "Verbinde...") \
    X(T_I_NOT_SET_UP,     "Not set up",                  "Не настроена",                  "Nicht eingerichtet") \
    X(T_I_NAME,           "Network name",                "Имя сети",                      "Netzname") \
    X(T_I_IP,             "IP address",                  "IP-адрес",                      "IP-Adresse") \
    X(T_I_SIGNAL,         "Wi-Fi signal",                "Сигнал Wi-Fi",                  "WLAN-Signal") \
    X(T_I_DBM,            "%d dBm",                      "%d дБм",                        "%d dBm") \
    X(T_I_CHECKED,        "Time checked",                "Время сверено",                 "Zeit abgeglichen") \
    X(T_I_AGO_MIN,        "%lu min ago",                 "%lu мин назад",                 "Vor %lu min") \
    X(T_I_AGO_H,          "%lu h ago",                   "%lu ч назад",                   "Vor %lu h") \
    X(T_I_NEVER,          "Not yet",                     "Ещё нет",                       "Noch nicht") \
    X(T_I_MODEL,          "Model",                       "Модель",                        "Modell") \
    X(T_I_VERSION,        "Version",                     "Версия",                        "Version") \
    X(T_I_BUILD,          "Build",                       "Сборка",                        "Build") \
    X(T_I_CARD,           "SD card",                     "SD-карта",                      "SD-Karte") \
    X(T_I_CARD_OK,        "OK",                          "В порядке",                     "OK") \
    X(T_I_TRACKS,         "Music tracks",                "Музыкальных треков",            "Musiktitel") \
    X(T_I_SENSOR,         "Climate sensor",              "Датчик климата",                "Klimasensor") \
    X(T_I_AUTHOR,         "Author",                      "Автор",                         "Autor") \
    X(T_I_WEBSITE,        "Website",                     "Сайт",                          "Website") \
    X(T_I_YES,            "Yes",                         "Есть",                          "Ja") \
    X(T_I_NO,             "No",                          "Нет",                           "Nein") \
    X(T_M_LEDS,           "LEDs",                        "Светодиоды",                    "LEDs") \
    X(T_M_LED_BRIGHTNESS, "LEDs by day",                 "Светодиоды днём",               "LEDs am Tag") \
    X(T_M_LED_NIGHT,      "LEDs at night",               "Светодиоды ночью",              "LEDs nachts") \
    X(T_HINT_SYNCING,     "Checking...",                 "Сверка...",                     "Abgleich...") \
    X(T_HINT_SYNC_OK,     "Time checked",                "Время сверено",                 "Zeit abgeglichen") \
    X(T_M_QUIET,          "Quiet mode",                  "Тихий режим",                   "Ruhemodus") \
    X(T_M_QUIET_SCHEDULE, "By schedule",                 "По расписанию",                 "Nach Zeitplan") \
    X(T_QE_ALARM,         "Alarm",                       "Будильник",                     "Wecker") \
    X(T_QE_TIMER,         "Timer",                       "Таймер",                        "Timer") \
    X(T_QE_BIRTHDAY,      "Birthday",                    "День рождения",                 "Geburtstag") \
    X(T_QA_SOUND,         "Sound and light",             "Звук и свет",                   "Ton und Licht") \
    X(T_QA_LIGHT,         "Light only",                  "Только свет",                   "Nur Licht") \
    X(T_QA_NOTHING,       "Nothing",                     "Ничего",                        "Nichts") \
    X(T_M_QUIET_FROM,     "Workdays from",               "Будни: с",                      "Werktags ab") \
    X(T_M_QUIET_TO,       "Workdays until",              "Будни: до",                     "Werktags bis") \
    X(T_M_QUIET_OFF_FROM, "Days off from",               "Выходные: с",                   "Freie Tage ab") \
    X(T_M_QUIET_OFF_TO,   "Days off until",              "Выходные: до",                  "Freie Tage bis") \
    X(T_M_QUIET_DAYS,     "Days off",                    "Выходные дни",                  "Freie Tage") \
    X(T_M_SIGNALS,        "Signals",                     "Сигналы",                       "Signale") \
    X(T_M_CHIME,          "Hourly chime",                "Бой каждый час",                "Stundenschlag") \
    X(T_CHIME_STRIKES,    "Strikes",                     "Бой",                           "Glockenschlag") \
    X(T_CHIME_BEEP,       "Double beep",                 "Двойной сигнал",                "Doppelpiep") \
    X(T_CHIME_VOICE,      "Voice",                       "Голос",                         "Stimme") \
    X(T_M_EXACT,          "Word \"exactly\"",            "Слово \"ровно\"",               "Wort \"genau\"") \
    X(T_M_LED_NIGHT_FROM, "LED night from",              "Ночь светодиодов с",            "LED-Nacht ab") \
    X(T_M_LED_NIGHT_TO,   "LED night until",             "Ночь светодиодов до",           "LED-Nacht bis") \
    X(T_M_MELODY,         "Melody before chime",         "Мелодия перед боем",            "Melodie vor dem Schlag") \
    X(T_M_HALF,           "Half-hour signal",            "Сигнал в полчаса",              "Halbstundensignal") \
    X(T_M_VOICE,          "Voice messages",              "Голос. сообщения",              "Sprachmeldungen") \
    X(T_VOICE_IMPORTANT,  "Important",                   "Важные",                        "Wichtige") \
    X(T_VOICE_ALL,        "All",                         "Все",                           "Alle") \
    X(T_M_CHIME_VOLUME,   "Signal volume",               "Громкость сигналов",            "Signallautstärke") \
    X(T_M_ALARM_VOLUME,   "Alarm volume",                "Громкость будильника",          "Wecker-Lautstärke") \
    X(T_M_ALARM_RAMP,     "Alarm fade-in",               "Нарастание будильника",         "Wecker einblenden") \
    X(T_M_BT,             "Sound",                       "Звук",                          "Ton") \
    X(T_BT_SPEAKER,       "Speaker",                     "Колонка",                       "Lautsprecher") \
    X(T_BT_CONNECTION,    "Connection",                  "Подключение",                   "Verbindung") \
    X(T_BT_CONNECTED,     "Connected",                   "Подключена",                    "Verbunden") \
    X(T_BT_DISCONNECTED,  "Not connected",               "Не подключена",                 "Getrennt") \
    X(T_BT_VOLUME,        "Speaker volume",              "Громкость колонки",             "Lautsprecher-Lautstärke") \
    X(T_BT_R_MUSIC,       "Music",                       "Музыка",                        "Musik") \
    X(T_BT_OUT_CLOCK,     "Clock",                       "Часы",                          "Uhr") \
    X(T_BT_FORGET,        "Forget speaker",              "Забыть колонку",                "Lautsprecher vergessen") \
    X(T_BT_LIST,          "SPEAKERS",                    "КОЛОНКИ",                       "LAUTSPRECHER") \
    X(T_NET_SELECT,       "Connection",                  "Подключение",                   "Verbindung") \
    X(T_NET_INFO,         "State",                       "Состояние",                     "Status") \
    X(T_NET_LIST,         "NETWORKS",                    "СЕТИ",                          "NETZE") \
    X(T_NET_DIRECT,       "Direct (clock network)",      "Директ (сеть часов)",           "Direkt (Uhr-Netz)") \
    X(T_NET_OFF,          "Wi-Fi off",                   "Wi-Fi выключен",                "WLAN aus") \
    X(T_NET_NONE,         "No home networks yet",        "Домашних сетей нет",            "Keine Heimnetze") \
    X(T_NET_MODE,         "Mode",                        "Режим",                         "Modus") \
    X(T_NET_HOME,         "Home network",                "Домашняя сеть",                 "Heimnetz") \
    X(T_NET_DIRECT_SHORT, "Direct",                      "Директ",                        "Direkt") \
    X(T_NET_AP,           "Clock network",               "Сеть часов",                    "Uhr-Netz") \
    X(T_NET_PASSWORD,     "Password",                    "Пароль",                        "Passwort") \
    X(T_NET_ADDRESS,      "Page",                        "Страница",                      "Seite") \
    X(T_NET_PHONES,       "Phones",                      "Телефонов",                     "Telefone") \
    X(T_NET_SAVED_OK,     "Connected",                   "Подключено",                    "Verbunden") \
    X(T_NET_FAILED,       "Not connected",               "Не подключилось",               "Nicht verbunden") \
    X(T_BT_FIND_NEW,      "Find new...",                 "Найти новые...",                "Neue suchen...") \
    X(T_BT_SEARCHING,     "Searching...",                "Поиск...",                      "Suche...") \
    X(T_BT_R_CHIME,       "Chime",                       "Бой часов",                     "Stundenschlag") \
    X(T_BT_NONE,          "Not chosen",                  "Не выбрана",                    "Keiner") \
    X(T_BT_NOT_FOUND,     "Nothing found",               "Ничего не найдено",             "Nichts gefunden") \
    X(T_BT_CHOOSE_FIRST,  "Choose a speaker",            "Сначала выберите колонку",      "Zuerst wählen") \
    X(T_BT_FORGOTTEN,     "Speaker forgotten",           "Колонка забыта",                "Vergessen") \
    X(T_M_TEST,           "Check",                       "Проверка",                      "Prüfung") \
    X(T_M_SHIFT,          "Pixel shift",                 "Сдвиг изображения",             "Bildverschiebung") \
    X(T_T_KEYS,           "Keys",                        "Клавиши",                       "Tasten") \
    X(T_T_SOUND,          "Sound",                       "Звук",                          "Ton") \
    X(T_T_SENSORS,        "Clock and sensors",           "Часы и датчики",                "Uhr und Sensoren") \
    X(T_T_MIC,           "Microphone", "Микрофон", "Mikrofon") \
    X(T_MIC_LEVEL_FMT,   "Level %.0f dB, peak %.0f dB", "Уровень %.0f дБ, пик %.0f дБ", "Pegel %.0f dB, Spitze %.0f dB") \
    X(T_MIC_PRESS_CHECK, "Press: check the speaker", "Нажать: проверка динамика", "Drücken: Lautsprecher prüfen") \
    X(T_MIC_RIGHT,       "Data in the right slot: L/R to GND?", "Данные в правом канале: L/R на GND?", "Daten im rechten Kanal: L/R an GND?") \
    X(T_MIC_LOST_FMT,    "Blocks lost: %lu", "Потеряно блоков: %lu", "Verlorene Blöcke: %lu") \
    X(T_MIC_NOISE,       "Measuring the room's noise...", "Измеряю шум комнаты...", "Messe das Raumrauschen...") \
    X(T_MIC_CHECK_FMT,   "Speaker check, volume %u %%", "Проверка динамика, громк. %u %%", "Lautsprechertest, Lautst. %u %%") \
    X(T_MIC_RESULT,      "Above noise, dB; press: level", "Над шумом, дБ; нажать: уровень", "Über Rauschen, dB; drücken: Pegel") \
    X(T_VC_TITLE,        "Voice commands", "Голосовые команды", "Sprachbefehle") \
    X(T_VC_TEACH,        "Voice commands: teach", "Голос. команды: обучение", "Sprachbefehle: Lernen") \
    X(T_VC_ALREADY,      "Taught already; 2 forgets it", "Уже обучена; 2 стирает", "Schon gelernt; 2 löscht") \
    X(T_VC_PROBE,        "Voice commands: try", "Голос. команды: проба", "Sprachbefehle: Probe") \
    X(T_VC_HINT_TEACH,   "Hold the volume knob and say it", "Держите ручку громкости и скажите", "Lautstärkeknopf halten und sagen") \
    X(T_VC_HINT_PROBE,   "Try: hold the knob and speak", "Проба: держите ручку и скажите", "Probe: Knopf halten und sprechen") \
    X(T_VC_SPEAK,        "Speak now...", "Говорите...", "Jetzt sprechen...") \
    X(T_VC_TAKE_FMT,     "Take %u of %u", "Записано %u из %u", "Aufnahme %u von %u") \
    X(T_VC_SAVED,        "Saved", "Сохранено", "Gespeichert") \
    X(T_VC_SAVE_FAILED,  "Not saved", "Не сохранилось", "Nicht gespeichert") \
    X(T_VC_INTRA_FMT,    "Spread %.1f", "Разброс %.1f", "Streuung %.1f") \
    X(T_VC_DETAIL_FMT,   "D %.1f of %.1f, next %.1f", "Расст. %.1f из %.1f, 2-я %.1f", "Abst. %.1f von %.1f, 2. %.1f") \
    X(T_VC_UNKNOWN,      "Not understood", "Не понял", "Nicht verstanden") \
    X(T_VC_NOTHING,      "Nothing heard", "Ничего не слышно", "Nichts gehört") \
    X(T_VC_FORGOTTEN,    "Command forgotten", "Команда удалена", "Befehl gelöscht") \
    X(T_VC_PLAY,         "Play music", "Включи плеер", "Musik an") \
    X(T_VC_STOP,         "Stop", "Стоп", "Stopp") \
    X(T_VC_NEXT,         "Next track", "Следующий трек", "Nächster Titel") \
    X(T_VC_TIME,         "What time is it", "Который час", "Wie spät ist es") \
    X(T_VC_DATE,         "What's the date", "Какое число", "Welches Datum") \
    X(T_VC_TIMER,        "Start the timer", "Запусти таймер", "Timer starten") \
    X(T_VC_QUIET,        "Quiet mode", "Тихий режим", "Ruhemodus") \
    X(T_VC_ALARM,        "Next alarm", "Следующий будильник", "Nächster Wecker") \
    X(T_T_VOICE,         "Voice and signals", "Голос и сигналы", "Stimme und Signale") \
    X(T_D_HINT,          "Turn: choose, press: play", "Крутить: выбор, нажать: играть", "Drehen: wählen, drücken: spielen") \
    X(T_D_TIME,          "Time now", "Время сейчас", "Uhrzeit jetzt") \
    X(T_D_HOUR_EXACT,    "Hour with \"exactly\"", "Час с \"ровно\"", "Stunde mit \"genau\"") \
    X(T_D_HOUR_PLAIN,    "Hour without \"exactly\"", "Час без \"ровно\"", "Stunde ohne \"genau\"") \
    X(T_D_MIDNIGHT,      "Midnight", "Полночь", "Mitternacht") \
    X(T_D_DATE,          "Today's date", "Дата сегодня", "Datum heute") \
    X(T_D_NEXT_ALARM,    "Next alarm", "Следующий будильник", "Nächster Wecker") \
    X(T_D_STRIKES,       "Chime: 5 strikes", "Бой: 5 ударов", "Schlag: 5 Schläge") \
    X(T_D_T_START,       "Timer started", "Таймер запущен", "Timer gestartet") \
    X(T_D_T_PAUSE,       "Timer paused", "Таймер на паузе", "Timer angehalten") \
    X(T_D_T_RESUME,      "Timer resumed", "Таймер продолжен", "Timer fortgesetzt") \
    X(T_D_T_CANCEL,      "Timer cancelled", "Таймер отменён", "Timer abgebrochen") \
    X(T_D_T_FINISH,      "Timer finished", "Таймер завершён", "Timer abgelaufen") \
    X(T_D_T_SIGNAL,      "Timer signal", "Сигнал таймера", "Timersignal") \
    X(T_D_ALARM,         "Alarm ringing", "Звонок будильника", "Wecker klingelt") \
    X(T_D_SNOOZE,        "Alarm snoozed", "Будильник отложен", "Wecker verschoben") \
    X(T_D_BIRTHDAY,      "Birthday", "День рождения", "Geburtstag") \
    X(T_D_QUIET_ON,      "Quiet mode on", "Тихий режим вкл.", "Ruhemodus an") \
    X(T_D_QUIET_OFF,     "Quiet mode off", "Тихий режим выкл.", "Ruhemodus aus") \
    X(T_D_BT_ON,         "Speaker connected", "Колонка подключена", "Lautsprecher verbunden") \
    X(T_D_BT_OFF,        "Speaker disconnected", "Колонка отключена", "Lautsprecher getrennt") \
    X(T_D_WIFI,          "Wi-Fi connected", "Wi-Fi подключён", "WLAN verbunden") \
    X(T_D_AP,            "Access point on", "Точка доступа вкл.", "Zugangspunkt an") \
    X(T_D_WIFI_LOST,     "Wi-Fi unavailable", "Wi-Fi недоступен", "WLAN nicht da") \
    X(T_HINT_TEST_EXIT,   "4 long: exit",                "4 долго: выход",                "4 lang: Ende") \
    X(T_K_KEY,            "Key",                         "Клавиша",                       "Taste") \
    X(T_K_PRESSED,        "%s: pressed",                 "%s: нажата",                    "%s: gedrückt") \
    X(T_K_RELEASED,       "%s: %lu ms",                  "%s: %lu мс",                    "%s: %lu ms") \
    X(T_K_TIMER_ENC,      "Timer encoder",               "Энкодер таймеров",              "Timer-Drehknopf") \
    X(T_K_VOLUME_ENC,     "Volume encoder",              "Энкодер громкости",             "Lautstärke-Drehknopf") \
    X(T_K_TURN_PRESS,     "%+d, pressed %u",             "%+d, нажат %u",                 "%+d, gedrückt %u") \
    X(T_L_NOW,            "Now",                         "Сейчас",                        "Jetzt") \
    X(T_L_RED,            "Red",                         "Красный",                       "Rot") \
    X(T_L_GREEN,          "Green",                       "Зелёный",                       "Grün") \
    X(T_L_BLUE,           "Blue",                        "Синий",                         "Blau") \
    X(T_L_WHITE,          "White",                       "Белый",                         "Weiß") \
    X(T_L_LED_N,          "LED %u",                      "Светодиод %u",                  "LED %u") \
    X(T_S_TONE,           "Tone %u Hz",                  "Тон %u Гц",                     "Ton %u Hz") \
    X(T_S_SWEEP,          "Frequency sweep",             "Перебор частот",                "Frequenzlauf") \
    X(T_S_BELL,           "Bell",                        "Колокол",                       "Glocke") \
    X(T_S_VOLUME,         "Volume",                      "Громкость",                     "Lautstärke") \
    X(T_HINT_TEST_NEXT,   "Press: next",                 "Нажать: далее",                 "Drücken: weiter") \
    X(T_C_FS,             "File system",                 "Файловая система",              "Dateisystem") \
    X(T_C_SIZE,           "Size",                        "Объём",                         "Größe") \
    X(T_C_MB,             "%lu MB",                      "%lu МБ",                        "%lu MB") \
    X(T_C_SPEED,          "Read speed",                  "Чтение",                        "Lesen") \
    X(T_C_KBS,            "%lu KB/s",                    "%lu КБ/с",                      "%lu KB/s") \
    X(T_C_CRC,            "CRC errors",                  "Ошибки CRC",                    "CRC-Fehler") \
    X(T_C_FOLDER,         "Folder PI2CLOCK",             "Папка PI2CLOCK",                "Ordner PI2CLOCK") \
    X(T_C_CHIMES,         "Chime sounds",                "Звуки боя",                     "Schlagklänge") \
    X(T_C_COLLS,          "Collections",                 "Коллекций",                     "Sammlungen") \
    X(T_SN_TIME,          "RTC time",                    "Время RTC",                     "RTC-Zeit") \
    X(T_SN_RTC,           "RTC battery",                 "Батарея RTC",                   "RTC-Batterie") \
    X(T_SN_OK,            "OK",                          "В порядке",                     "In Ordnung") \
    X(T_SN_LOST,          "Time was lost",               "Время сбивалось",               "Zeit verloren") \
    X(T_SN_TEMP,          "Temperature",                 "Температура",                   "Temperatur") \
    X(T_SN_HUM,           "Humidity",                    "Влажность",                     "Luftfeuchte") \
    X(T_SN_PRESS,         "Pressure",                    "Давление",                      "Luftdruck") \
    X(T_SN_UPTIME,        "Uptime",                      "Работает",                      "Laufzeit") \
    X(T_SN_UPTIME_FMT,    "%lu h %lu min",               "%lu ч %lu мин",                 "%lu h %lu min") \
    X(T_COLLECTIONS,      "COLLECTIONS",                 "КОЛЛЕКЦИИ",                     "SAMMLUNGEN") \
    X(T_ALL_MUSIC,        "All music",                   "Вся музыка",                    "Alle Musik") \
    X(T_HINT_SYNC_FAIL,   "Check failed",                "Сверить не удалось",            "Fehlgeschlagen")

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
const char *i18n_weekday_full(uint8_t weekday); // "Понедельник" / "Montag" / "Monday"
