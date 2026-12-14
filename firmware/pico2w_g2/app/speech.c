#include "speech.h"

#include <stdio.h>
#include <string.h>

void speech_clear(speech_plan_t *p) { p->n = 0; }

// Whole recordings when the pack has them (0.13.10): asked file by file, so a voice can be recorded bit by
// bit. Without an answer (host tests, or no callback) the pieces are used, as before.
static bool (*has_file)(const char *path);
void speech_set_has(bool (*has)(const char *path)) { has_file = has; }
static bool has(const char *path) { return has_file && has_file(path); }
void speech_add(speech_plan_t *p, const char *path);

// The language of the pack in use (1.1.0): its grammar decides how a message is put together.
static speech_lang_t lang = SPEECH_LANG_RU;
void speech_set_lang(speech_lang_t l) { lang = l; }
static void (*lang_sync)(void);
void speech_set_sync(void (*sync)(void)) { lang_sync = sync; }
static void sync(void) { if (lang_sync) lang_sync(); }
speech_lang_t speech_lang(void) { return lang; }
#define DE (lang == SPEECH_LANG_DE)
static void de_time(speech_plan_t *p, unsigned hour, unsigned minute, bool exactly);
static void de_date(speech_plan_t *p, unsigned weekday, unsigned day, unsigned month, unsigned year);
static void de_next_alarm(speech_plan_t *p, bool any, speech_day_t when, unsigned weekday, unsigned hour, unsigned minute);
static void de_timer(speech_plan_t *p, unsigned index, speech_timer_state_t state, uint32_t left_s);
static void de_timer_event(speech_plan_t *p, unsigned index, speech_timer_event_t event, uint32_t duration_s, uint32_t left_s);
static void de_birthday(speech_plan_t *p, unsigned age);

static void add(speech_plan_t *p, const char *fmt, unsigned v) {
    if (p->n >= SPEECH_MAX_PARTS) return;
    snprintf(p->part[p->n++], SPEECH_PART_LEN, fmt, v);
}

unsigned speech_ru_form(unsigned n) {
    unsigned t = n % 100u, u = n % 10u;
    if (t >= 11u && t <= 14u) return 5;
    if (u == 1u) return 1;
    if (u >= 2u && u <= 4u) return 2;
    return 5;
}

static void left_duration(speech_plan_t *p, uint32_t left_s);
// Masculine cardinal 0..999 (час, год): the pack has 0..60 as whole words, then tens, hundreds.
static void num_m(speech_plan_t *p, unsigned n) {
    if (n >= 100u && n < 1000u) {
        add(p, "tokens/num/%03u.wav", n - n % 100u);
        if (n % 100u) num_m(p, n % 100u);
        return;
    }
    if (n <= 60u || n % 10u == 0) { add(p, "tokens/num/%03u.wav", n); return; }
    add(p, "tokens/num/%03u.wav", n - n % 10u);
    add(p, "tokens/num/%03u.wav", n % 10u);
}

// Feminine nominative 0..59 (минута, секунда): одна, две, двадцать одна, ...
static void num_f(speech_plan_t *p, unsigned n) {
    unsigned u = n % 10u;
    if ((u == 1u || u == 2u) && n % 100u != 11u && n % 100u != 12u) add(p, "tokens/num_f/%03u.wav", n);
    else num_m(p, n);
}

static void unit(speech_plan_t *p, const char *name, unsigned n) {
    char f[SPEECH_PART_LEN];
    snprintf(f, sizeof f, "tokens/units/%s_%%u.wav", name);
    add(p, f, speech_ru_form(n));
}

// "семь часов", "двадцать две минуты", "тридцать секунд": one recording (tokens/hours|minutes|seconds/NN)
// when the pack has it, else number and word (0.13.10).
static void count_unit(speech_plan_t *p, const char *dir, const char *name, unsigned n, bool feminine) {
    char path[SPEECH_PART_LEN];
    snprintf(path, sizeof path, "tokens/%s/%02u.wav", dir, n);
    bool recorded = n < 60u && (n > 0 || !strcmp(dir, "hours"));   // pairs: hours 0-23, minutes and seconds 1-59
    if (recorded && has(path)) { speech_add(p, path); return; }
    if (feminine) num_f(p, n); else num_m(p, n);
    unit(p, name, n);
}
#define HOURS(p, n)   count_unit(p, "hours", "hour", n, false)
#define MINUTES(p, n) count_unit(p, "minutes", "minute", n, true)
#define SECONDS(p, n) count_unit(p, "seconds", "second", n, true)

// Clock time without the final midnight phrase (inside other messages).
static bool exact = true;
void speech_set_exact(bool say) { exact = say; }
static void clock_time(speech_plan_t *p, unsigned hour, unsigned minute) {
    HOURS(p, hour);
    if (!minute) { if (exact) add(p, "tokens/words/exactly.wav", 0); return; }
    MINUTES(p, minute);
}

void speech_time(speech_plan_t *p, unsigned hour, unsigned minute) {
    sync();
    if (DE && (hour || minute)) { de_time(p, hour, minute, true); return; }   // 0:00: "Mitternacht."
    if (!hour && !minute) { add(p, "phrases/clock.midnight.wav", 0); return; }
    clock_time(p, hour, minute);
}

// Genitive ordinal of the year 2000..2099: "двухтысячного", "две тысячи двадцать шестого".
static void year_g(speech_plan_t *p, unsigned year) {
    if (year < 2000u || year > 2099u) year = 2000u + year % 100u;
    unsigned y = year - 2000u;
    if (!y) { add(p, "tokens/words/year_2000.wav", 0); return; }
    add(p, "tokens/words/two_thousand.wav", 0);
    if (y <= 20u || y % 10u == 0) { add(p, "tokens/ord_g/%03u.wav", y); return; }
    add(p, "tokens/num/%03u.wav", y - y % 10u);
    add(p, "tokens/ord_g/%03u.wav", y % 10u);
}

void speech_date(speech_plan_t *p, unsigned weekday, unsigned day, unsigned month, unsigned year) {
    sync();
    if (DE) { de_date(p, weekday, day, month, year); return; }
    if (weekday >= 1u && weekday <= 7u) add(p, "tokens/weekday/%u.wav", weekday);
    if (day >= 1u && day <= 31u) add(p, "tokens/ord_n/%03u.wav", day);
    if (month >= 1u && month <= 12u) add(p, "tokens/month_g/%02u.wav", month);
    year_g(p, year);
    add(p, "tokens/units/year_2.wav", 0);           // "года"
}

void speech_next_alarm(speech_plan_t *p, bool any, speech_day_t when, unsigned weekday, unsigned hour, unsigned minute) {
    sync();
    if (DE) { de_next_alarm(p, any, when, weekday, hour, minute); return; }
    if (!any) { add(p, "phrases/alarm.none.wav", 0); return; }
    add(p, "tokens/words/next_alarm.wav", 0);
    if (when == SPEECH_DAY_TODAY) add(p, "tokens/words/today_at.wav", 0);
    else if (when == SPEECH_DAY_TOMORROW) add(p, "tokens/words/tomorrow_at.wav", 0);
    else add(p, "tokens/words/on_weekday_%u.wav", weekday >= 1u && weekday <= 7u ? weekday : 1u);
    clock_time(p, hour, minute);                    // "в ноль часов ровно", no "Полночь." mid-sentence
}

void speech_timer(speech_plan_t *p, unsigned index, speech_timer_state_t state, uint32_t left_s) {
    sync();
    if (DE) { de_timer(p, index, state, left_s); return; }
    add(p, "tokens/words/timer_%u.wav", index + 1u);
    if (state == SPEECH_TIMER_IDLE) { add(p, "tokens/words/not_running.wav", 0); return; }
    if (state == SPEECH_TIMER_PAUSED) add(p, "tokens/words/paused_m.wav", 0);
    left_duration(p, left_s);
}

// "осталось пять минут тридцать секунд" / "остался один час" / "осталась одна минута".
static void left_duration(speech_plan_t *p, uint32_t left_s) {
    unsigned h = (unsigned)(left_s / 3600u), m = (unsigned)(left_s / 60u % 60u), s = (unsigned)(left_s % 60u);
    // "остался один час", "осталась одна минута", "осталось пять минут": the first number decides.
    bool masc = h > 0;
    unsigned first = h ? h : m ? m : s;
    add(p, speech_ru_form(first) != 1 ? "tokens/words/left_n.wav" : masc ? "tokens/words/left_m.wav" : "tokens/words/left_f.wav", 0);
    if (h) HOURS(p, h);
    if (m) MINUTES(p, m);
    if (s) SECONDS(p, s);
    else if (!h && !m) { add(p, "tokens/num/000.wav", 0); unit(p, "second", 0); }
}

// "на пять минут", "на одну минуту двадцать одну секунду", "на один час": hours as in the nominative,
// minutes and seconds in the accusative (одну, двадцать одну ... минуту, секунду) (0.13.8).
static void count_acc_f(speech_plan_t *p, unsigned n, const char *name) {
    if (n % 10u == 1u && n % 100u != 11u) add(p, "tokens/num_f_acc/%03u.wav", n);
    else num_f(p, n);
    if (speech_ru_form(n) != 1) { unit(p, name, n); return; }
    if (p->n < SPEECH_MAX_PARTS) snprintf(p->part[p->n++], SPEECH_PART_LEN, "tokens/units/%s_1_acc.wav", name);
}
static void duration_acc(speech_plan_t *p, uint32_t seconds) {
    unsigned h = (unsigned)(seconds / 3600u), m = (unsigned)(seconds / 60u % 60u), s = (unsigned)(seconds % 60u);
    if (h) { num_m(p, h); unit(p, "hour", h); }
    if (m) count_acc_f(p, m, "minute");
    if (s || (!h && !m)) count_acc_f(p, s, "second");
}

// "пять минут", "один час тридцать секунд": the duration in the nominative, as pairs where recorded.
static void duration_nom(speech_plan_t *p, uint32_t seconds) {
    unsigned h = (unsigned)(seconds / 3600u), m = (unsigned)(seconds / 60u % 60u), s = (unsigned)(seconds % 60u);
    if (h) HOURS(p, h);
    if (m) MINUTES(p, m);
    if (s || (!h && !m)) SECONDS(p, s);
}

// Whole phrases "Первый таймер запущен." etc. (0.13.10) when the pack has them; otherwise the pieces of
// 0.13.8. Started: + the duration; resumed: + what is left.
void speech_timer_event(speech_plan_t *p, unsigned index, speech_timer_event_t event, uint32_t duration_s,
                        uint32_t left_s) {
    sync();
    if (DE) { de_timer_event(p, index, event, duration_s, left_s); return; }
    static const char *const name[] = {"started", "paused", "resumed", "cancelled", "finished"};
    char whole[SPEECH_PART_LEN];
    snprintf(whole, sizeof whole, "phrases/timer.%u.%s.wav", index + 1u, name[event]);
    if (has(whole)) {
        speech_add(p, whole);
        if (event == SPEECH_EVENT_STARTED) duration_nom(p, duration_s);
        if (event == SPEECH_EVENT_RESUMED) left_duration(p, left_s);
        return;
    }
    switch (event) {
    case SPEECH_EVENT_STARTED:                      // "Первый таймер на пять минут"
        add(p, "tokens/words/timer_%u_on.wav", index + 1u);
        duration_acc(p, duration_s);
        break;
    case SPEECH_EVENT_FINISHED:                     // "Первый таймер на пять минут завершён"
        add(p, "tokens/words/timer_%u_on.wav", index + 1u);
        duration_acc(p, duration_s);
        add(p, "tokens/words/finished.wav", 0);
        break;
    case SPEECH_EVENT_PAUSED:   add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/paused_m.wav", 0); break;
    case SPEECH_EVENT_RESUMED:                      // "Первый таймер продолжен, осталось пять минут"
        add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/resumed_m.wav", 0);
        left_duration(p, left_s);
        break;
    case SPEECH_EVENT_CANCELLED: add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/cancelled_m.wav", 0); break;
    }
}

void speech_add(speech_plan_t *p, const char *path) {
    if (p->n < SPEECH_MAX_PARTS) snprintf(p->part[p->n++], SPEECH_PART_LEN, "%s", path);
}

void speech_birthday(speech_plan_t *p, unsigned age) {
    sync();
    if (DE) { de_birthday(p, age); return; }
    add(p, "phrases/birthday.today.wav", 0);         // "С днём рождения!"
    if (!age || age > 130u) return;
    add(p, "tokens/words/turns.wav", 0);              // "Исполняется"
    num_m(p, age);
    unit(p, "year", age);                             // год / года / лет
}

// ---- German (de-DE, 1.1.0) ---------------------------------------------------------------------------
// doc/generations/g2/recording/de-DE.csv. Numbers 0..99 are whole words in German ("vierundzwanzig").
// "Vierzehn Uhr fünfundzwanzig."; "Montag, der erste Dezember zweitausendsechsundzwanzig.";
// "Nächster Wecker morgen um sieben Uhr dreißig."; "Timer eins, noch fünf Minuten dreißig Sekunden.";
// "Timer eins auf fünf Minuten gestellt." The recordings made later (whole timer sentences, "sieben Uhr",
// "fünf Minuten", "genau") are taken when the pack has them, the pieces otherwise.

// Cardinal 0..999 as it stands alone or before a plural ("eins", "zwei Uhr fünf", "vierzig Jahre").
static void de_num(speech_plan_t *p, unsigned n) {
    if (n >= 100u && n < 1000u) {
        add(p, "tokens/num/%03u.wav", n - n % 100u);          // "hundert", "zweihundert"
        if (n % 100u) de_num(p, n % 100u);
        return;
    }
    add(p, "tokens/num/%03u.wav", n % 100u);
}

// "eine Minute", "zwei Minuten": one recording (tokens/<dir>/NN) when the pack has it, else number and word.
static void de_count(speech_plan_t *p, const char *dir, const char *unit, unsigned n) {
    char path[SPEECH_PART_LEN];
    snprintf(path, sizeof path, "tokens/%s/%02u.wav", dir, n);
    if (n >= 1u && n < 60u && has(path)) { speech_add(p, path); return; }
    if (n == 1u) add(p, "tokens/num_f/001.wav", 0);             // "eine" (Stunde, Minute, Sekunde)
    else de_num(p, n);
    snprintf(path, sizeof path, "tokens/units/%s_%s.wav", unit, n == 1u ? "1" : "n");
    speech_add(p, path);
}

// "eine Stunde zehn Minuten", "fünf Minuten dreißig Sekunden", "null Sekunden".
static void de_duration(speech_plan_t *p, uint32_t seconds) {
    unsigned h = (unsigned)(seconds / 3600u), m = (unsigned)(seconds / 60u % 60u), s = (unsigned)(seconds % 60u);
    if (h) de_count(p, "hours_dur", "hour", h);
    if (m) de_count(p, "minutes", "minute", m);
    if (s) de_count(p, "seconds", "second", s);
    if (!h && !m && !s) { add(p, "tokens/num/000.wav", 0); add(p, "tokens/units/second_n.wav", 0); }
}

// "sieben Uhr", "ein Uhr", "sieben Uhr fünf"; "genau" before a whole hour when recorded and asked for.
static void de_time(speech_plan_t *p, unsigned hour, unsigned minute, bool exactly) {
    if (exactly && !minute && exact && has("tokens/words/exactly.wav")) add(p, "tokens/words/exactly.wav", 0);
    char path[SPEECH_PART_LEN];
    snprintf(path, sizeof path, "tokens/hours/%02u.wav", hour);
    if (hour < 24u && has(path)) speech_add(p, path);
    else {
        if (hour == 1u) add(p, "tokens/num_ein/001.wav", 0);  // "ein Uhr"
        else de_num(p, hour);
        add(p, "tokens/words/uhr.wav", 0);
    }
    if (minute) de_num(p, minute);                             // "zwei Uhr eins", "sieben Uhr dreißig"
}

static void de_date(speech_plan_t *p, unsigned weekday, unsigned day, unsigned month, unsigned year) {
    if (weekday >= 1u && weekday <= 7u) add(p, "tokens/weekday/%u.wav", weekday);
    if (day >= 1u && day <= 31u) add(p, "tokens/ord_n/%03u.wav", day);   // "der erste"
    if (month >= 1u && month <= 12u) add(p, "tokens/month/%02u.wav", month);
    if (year < 2000u || year > 2099u) year = 2000u + year % 100u;
    add(p, "tokens/words/two_thousand.wav", 0);                // "zweitausend | sechsundzwanzig"
    if (year % 100u) de_num(p, year % 100u);
}

static void de_next_alarm(speech_plan_t *p, bool any, speech_day_t when, unsigned weekday, unsigned hour, unsigned minute) {
    if (!any) { add(p, "phrases/alarm.none.wav", 0); return; }
    add(p, "tokens/words/next_alarm.wav", 0);
    if (when == SPEECH_DAY_TODAY) add(p, "tokens/words/today_at.wav", 0);
    else if (when == SPEECH_DAY_TOMORROW) add(p, "tokens/words/tomorrow_at.wav", 0);
    else add(p, "tokens/words/on_weekday_%u.wav", weekday >= 1u && weekday <= 7u ? weekday : 1u);
    de_time(p, hour, minute, false);                           // "um null Uhr", no "Mitternacht", no "genau"
}

// "Timer eins, noch fünf Minuten"; "Timer eins angehalten, noch ..."; "Timer eins ist nicht gestartet".
static void de_timer(speech_plan_t *p, unsigned index, speech_timer_state_t state, uint32_t left_s) {
    add(p, "tokens/words/timer_%u.wav", index + 1u);
    if (state == SPEECH_TIMER_IDLE) { add(p, "tokens/words/not_running.wav", 0); return; }
    if (state == SPEECH_TIMER_PAUSED) add(p, "tokens/words/paused.wav", 0);
    add(p, "tokens/words/left.wav", 0);
    de_duration(p, left_s);
}

static void de_timer_event(speech_plan_t *p, unsigned index, speech_timer_event_t event, uint32_t duration_s, uint32_t left_s) {
    static const char *const name[] = {"started", "paused", "resumed", "cancelled", "finished"};
    char whole[SPEECH_PART_LEN];
    snprintf(whole, sizeof whole, "phrases/timer.%u.%s.wav", index + 1u, name[event]);
    if (has(whole)) {                                          // "Timer eins gestartet. | Fünf Minuten."
        speech_add(p, whole);
        if (event == SPEECH_EVENT_STARTED) de_duration(p, duration_s);
        if (event == SPEECH_EVENT_RESUMED) { add(p, "tokens/words/left.wav", 0); de_duration(p, left_s); }
        return;
    }
    switch (event) {
    case SPEECH_EVENT_STARTED:                                 // "Timer eins auf fünf Minuten gestellt"
        add(p, "tokens/words/timer_%u_on.wav", index + 1u);
        de_duration(p, duration_s);
        add(p, "tokens/words/set.wav", 0);
        break;
    case SPEECH_EVENT_FINISHED:                                // "Timer eins über fünf Minuten ist abgelaufen"
        add(p, "tokens/words/timer_%u_over.wav", index + 1u);
        de_duration(p, duration_s);
        add(p, "tokens/words/finished.wav", 0);
        break;
    case SPEECH_EVENT_PAUSED:    add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/paused.wav", 0); break;
    case SPEECH_EVENT_RESUMED:                                 // "Timer eins fortgesetzt, noch fünf Minuten"
        add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/resumed.wav", 0);
        add(p, "tokens/words/left.wav", 0);
        de_duration(p, left_s);
        break;
    case SPEECH_EVENT_CANCELLED: add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/cancelled.wav", 0); break;
    }
}

// "Alles Gute zum Geburtstag! Wird zweiundvierzig Jahre alt." / "Wird ein Jahr alt."
static void de_birthday(speech_plan_t *p, unsigned age) {
    add(p, "phrases/birthday.today.wav", 0);
    if (!age || age > 130u) return;
    add(p, "tokens/words/turns.wav", 0);
    if (age == 1u) add(p, "tokens/num_ein/001.wav", 0);
    else de_num(p, age);
    add(p, age == 1u ? "tokens/units/years_old_1.wav" : "tokens/units/years_old_n.wav", 0);
}
