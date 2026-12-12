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
    if (weekday >= 1u && weekday <= 7u) add(p, "tokens/weekday/%u.wav", weekday);
    if (day >= 1u && day <= 31u) add(p, "tokens/ord_n/%03u.wav", day);
    if (month >= 1u && month <= 12u) add(p, "tokens/month_g/%02u.wav", month);
    year_g(p, year);
    add(p, "tokens/units/year_2.wav", 0);           // "года"
}

void speech_next_alarm(speech_plan_t *p, bool any, speech_day_t when, unsigned weekday, unsigned hour, unsigned minute) {
    if (!any) { add(p, "phrases/alarm.none.wav", 0); return; }
    add(p, "tokens/words/next_alarm.wav", 0);
    if (when == SPEECH_DAY_TODAY) add(p, "tokens/words/today_at.wav", 0);
    else if (when == SPEECH_DAY_TOMORROW) add(p, "tokens/words/tomorrow_at.wav", 0);
    else add(p, "tokens/words/on_weekday_%u.wav", weekday >= 1u && weekday <= 7u ? weekday : 1u);
    clock_time(p, hour, minute);                    // "в ноль часов ровно", no "Полночь." mid-sentence
}

void speech_timer(speech_plan_t *p, unsigned index, speech_timer_state_t state, uint32_t left_s) {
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
    add(p, "phrases/birthday.today.wav", 0);         // "С днём рождения!"
    if (!age || age > 130u) return;
    add(p, "tokens/words/turns.wav", 0);              // "Исполняется"
    num_m(p, age);
    unit(p, "year", age);                             // год / года / лет
}
