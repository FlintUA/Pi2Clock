#pragma once
#include <stdbool.h>
#include <stdint.h>

// Spoken information (0.13.0, "Сказать" as in G1): the current time, the date, the next alarm and the
// time left on the timers, assembled from the tokens of a Russian voice pack
// (doc/generations/g2/recording/ru-RU.csv; paths relative to the pack folder, for example
// "tokens/num/014.wav"). Pure logic for the host tests; main.c checks the files and plays them as one
// gapless chain. First step: the Russian rule set is built in; templates from the pack come later
// (VOICE.md, "Language packs").
#define SPEECH_MAX_PARTS 24
#define SPEECH_PART_LEN 48              // longest path in ru-RU.csv: 41 (0.13.11; was 32, cut 26 of them)

typedef struct {
    unsigned n;
    char part[SPEECH_MAX_PARTS][SPEECH_PART_LEN];
} speech_plan_t;

typedef enum { SPEECH_TIMER_IDLE, SPEECH_TIMER_RUNNING, SPEECH_TIMER_PAUSED } speech_timer_state_t;
// When the next alarm rings, seen from today.
typedef enum { SPEECH_DAY_TODAY, SPEECH_DAY_TOMORROW, SPEECH_DAY_WEEKDAY } speech_day_t;

void speech_clear(speech_plan_t *p);
// The language of the voice pack in use (1.1.0): Russian (default) or German. Messages follow its grammar;
// the paths are those of doc/generations/g2/recording/<lang>.csv.
typedef enum { SPEECH_LANG_RU, SPEECH_LANG_DE } speech_lang_t;
void speech_set_lang(speech_lang_t l);
speech_lang_t speech_lang(void);
// Called before a message is put together, so the language of the pack on the card decides (main.c: the
// pack search, cached for a minute).
void speech_set_sync(void (*sync)(void));
// Russian plural category: 1 (один час, одна минута), 2 (два часа), 5 (пять часов).
unsigned speech_ru_form(unsigned n);

// "Четырнадцать часов двадцать пять минут." / "Семь часов ровно." / "Полночь."
void speech_time(speech_plan_t *p, unsigned hour, unsigned minute);
// "Суббота, пятое декабря две тысячи двадцать шестого года." weekday 1 = Monday ... 7 = Sunday.
void speech_date(speech_plan_t *p, unsigned weekday, unsigned day, unsigned month, unsigned year);
// "Следующий будильник завтра в семь часов тридцать минут." / "Все будильники выключены."
// weekday (1..7) is used for SPEECH_DAY_WEEKDAY only.
void speech_next_alarm(speech_plan_t *p, bool any, speech_day_t when, unsigned weekday, unsigned hour, unsigned minute);
// "Первый таймер, осталось четырнадцать минут пять секунд." (paused: "Первый таймер приостановлен,
// осталось ..."; idle: "Первый таймер не запущен."). index 0 or 1. Appends to the plan.
void speech_timer(speech_plan_t *p, unsigned index, speech_timer_state_t state, uint32_t left_s);

// Timer events (0.13.8, user: every action is spoken; the finish before the signal).
typedef enum { SPEECH_EVENT_STARTED, SPEECH_EVENT_PAUSED, SPEECH_EVENT_RESUMED, SPEECH_EVENT_CANCELLED,
               SPEECH_EVENT_FINISHED } speech_timer_event_t;
// duration_s: the duration set at the start (STARTED, FINISHED); appends to the plan.
// left_s: what is left (RESUMED says it: "… продолжен, осталось пять минут").
void speech_timer_event(speech_plan_t *p, unsigned index, speech_timer_event_t event, uint32_t duration_s,
                        uint32_t left_s);
// Whole recordings when the pack has them (0.13.10): has(path) answers for a path in the pack; NULL: pieces only.
void speech_set_has(bool (*has)(const char *path));
// The word "ровно" after a whole hour (0.14.7; on by default, as before).
void speech_set_exact(bool say);

// One recorded file by its path in the pack, e.g. "phrases/sound.silent_mode_on.wav" (0.13.9).
void speech_add(speech_plan_t *p, const char *path);
// "С днём рождения! Исполняется сорок два года." - the age only when known (1..130) (0.13.9).
void speech_birthday(speech_plan_t *p, unsigned age);
