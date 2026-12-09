#include "speech.h"

#include <stdio.h>
#include <string.h>

void speech_clear(speech_plan_t *p) { p->n = 0; }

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

// Clock time without the final midnight phrase (inside other messages).
static void clock_time(speech_plan_t *p, unsigned hour, unsigned minute) {
    num_m(p, hour);
    unit(p, "hour", hour);
    if (!minute) { add(p, "tokens/words/exactly.wav", 0); return; }
    num_f(p, minute);
    unit(p, "minute", minute);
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
    unsigned h = (unsigned)(left_s / 3600u), m = (unsigned)(left_s / 60u % 60u), s = (unsigned)(left_s % 60u);
    // "остался один час", "осталась одна минута", "осталось пять минут": the first number decides.
    bool masc = h > 0;
    unsigned first = h ? h : m ? m : s;
    add(p, speech_ru_form(first) != 1 ? "tokens/words/left_n.wav" : masc ? "tokens/words/left_m.wav" : "tokens/words/left_f.wav", 0);
    if (h) { num_m(p, h); unit(p, "hour", h); }
    if (m) { num_f(p, m); unit(p, "minute", m); }
    if (s || (!h && !m)) {
        if (s) num_f(p, s); else add(p, "tokens/num/000.wav", 0);
        unit(p, "second", s);
    }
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

void speech_timer_event(speech_plan_t *p, unsigned index, speech_timer_event_t event, uint32_t duration_s) {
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
    case SPEECH_EVENT_RESUMED:  add(p, "tokens/words/timer_%u.wav", index + 1u); add(p, "tokens/words/resumed_m.wav", 0); break;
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
