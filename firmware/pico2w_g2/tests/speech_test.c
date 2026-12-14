// Host test of the Russian speech plans (0.13.0): the token paths of ru-RU.csv in the right order.
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "speech.h"

static int failures;

// German (1.1.0): every path a plan names must be in de-DE.csv.
static char de_paths[700][SPEECH_PART_LEN];
static unsigned de_n;
static bool de_listed(const char *path) {
    for (unsigned i = 0; i < de_n; ++i) if (!strcmp(de_paths[i], path)) return true;
    return false;
}
static bool de_recorded_old(const char *path) {          // the first German takes: numbers 001..329 only
    return de_listed(path) && strncmp(path, "tokens/hours", 12) && strncmp(path, "tokens/minutes/", 15) &&
           strncmp(path, "tokens/seconds/", 15) && strcmp(path, "tokens/words/exactly.wav") &&
           strncmp(path, "phrases/timer.1.", 16) && strncmp(path, "phrases/timer.2.", 16);
}
static void de_all_listed(const speech_plan_t *p, const char *what) {
    for (unsigned i = 0; i < p->n; ++i)
        if (!de_listed(p->part[i])) { printf("FAIL %s: %s not in de-DE.csv\n", what, p->part[i]); ++failures; }
}
static bool all_files(const char *path) { (void)path; return true; }
static bool only_minutes(const char *path) { return !strncmp(path, "tokens/minutes/", 15); }

// Short names: "num/014 units/hour_5" for "tokens/num/014.wav tokens/units/hour_5.wav".
static void expect(const speech_plan_t *p, const char *want, const char *what) {
    char got[1024] = "";
    for (unsigned i = 0; i < p->n; ++i) {
        const char *s = p->part[i];
        if (!strncmp(s, "tokens/", 7)) s += 7;
        size_t len = strlen(s);
        if (i) strcat(got, " ");
        strncat(got, s, len >= 4 && !strcmp(s + len - 4, ".wav") ? len - 4 : len);
    }
    if (strcmp(got, want)) { printf("FAIL %s\n  want: %s\n  got:  %s\n", what, want, got); ++failures; }
}

static void time_case(unsigned h, unsigned m, const char *want) {
    speech_plan_t p; speech_clear(&p); speech_time(&p, h, m);
    char what[32]; snprintf(what, sizeof what, "time %02u:%02u", h, m);
    expect(&p, want, what);
}

static void timer_case(unsigned i, speech_timer_state_t st, unsigned s, const char *want) {
    speech_plan_t p; speech_clear(&p); speech_timer(&p, i, st, s);
    char what[48]; snprintf(what, sizeof what, "timer %u state %d left %u", i + 1, st, s);
    expect(&p, want, what);
}

int main(void) {
    // plural forms (VOICE.md: test 1, 2, 5, 11, 12, 14, 21, 22, 25, 101)
    static const unsigned n[] = {1, 2, 5, 11, 12, 14, 21, 22, 25, 101, 0, 111, 104};
    static const unsigned f[] = {1, 2, 5, 5, 5, 5, 1, 2, 5, 1, 5, 5, 2};
    for (unsigned i = 0; i < sizeof n / sizeof n[0]; ++i)
        if (speech_ru_form(n[i]) != f[i]) { printf("FAIL form %u: %u\n", n[i], speech_ru_form(n[i])); ++failures; }

    time_case(0, 0, "phrases/clock.midnight");
    time_case(1, 0, "num/001 units/hour_1 words/exactly");
    time_case(2, 1, "num/002 units/hour_2 num_f/001 units/minute_1");
    time_case(5, 2, "num/005 units/hour_5 num_f/002 units/minute_2");
    time_case(14, 25, "num/014 units/hour_5 num/025 units/minute_5");
    time_case(21, 11, "num/021 units/hour_1 num/011 units/minute_5");
    time_case(22, 12, "num/022 units/hour_2 num/012 units/minute_5");
    time_case(23, 59, "num/023 units/hour_2 num/059 units/minute_5");
    time_case(0, 15, "num/000 units/hour_5 num/015 units/minute_5");
    time_case(12, 52, "num/012 units/hour_5 num_f/052 units/minute_2");

    speech_plan_t p;
    speech_clear(&p); speech_date(&p, 6, 5, 12, 2026);
    expect(&p, "weekday/6 ord_n/005 month_g/12 words/two_thousand num/020 ord_g/006 units/year_2", "date 2026-12-05");
    speech_clear(&p); speech_date(&p, 7, 1, 11, 2026);
    expect(&p, "weekday/7 ord_n/001 month_g/11 words/two_thousand num/020 ord_g/006 units/year_2", "date 2026-11-01");
    speech_clear(&p); speech_date(&p, 3, 31, 1, 2030);
    expect(&p, "weekday/3 ord_n/031 month_g/01 words/two_thousand ord_g/030 units/year_2", "date 2030");
    speech_clear(&p); speech_date(&p, 1, 21, 3, 2027);
    expect(&p, "weekday/1 ord_n/021 month_g/03 words/two_thousand num/020 ord_g/007 units/year_2", "date 2027");
    speech_clear(&p); speech_date(&p, 2, 2, 2, 2099);
    expect(&p, "weekday/2 ord_n/002 month_g/02 words/two_thousand num/090 ord_g/009 units/year_2", "date 2099");
    speech_clear(&p); speech_date(&p, 6, 1, 1, 2000);
    expect(&p, "weekday/6 ord_n/001 month_g/01 words/year_2000 units/year_2", "date 2000");
    speech_clear(&p); speech_date(&p, 6, 1, 1, 2015);
    expect(&p, "weekday/6 ord_n/001 month_g/01 words/two_thousand ord_g/015 units/year_2", "date 2015");

    speech_clear(&p); speech_next_alarm(&p, false, SPEECH_DAY_TODAY, 0, 0, 0);
    expect(&p, "phrases/alarm.none", "no alarm");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_TOMORROW, 0, 7, 30);
    expect(&p, "words/next_alarm words/tomorrow_at num/007 units/hour_5 num/030 units/minute_5", "alarm tomorrow");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_TODAY, 0, 15, 0);
    expect(&p, "words/next_alarm words/today_at num/015 units/hour_5 words/exactly", "alarm today");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_WEEKDAY, 3, 0, 0);
    expect(&p, "words/next_alarm words/on_weekday_3 num/000 units/hour_5 words/exactly", "alarm wednesday midnight");

    timer_case(0, SPEECH_TIMER_RUNNING, 14 * 60 + 5, "words/timer_1 words/left_n num/014 units/minute_5 num/005 units/second_5");
    timer_case(1, SPEECH_TIMER_RUNNING, 60, "words/timer_2 words/left_f num_f/001 units/minute_1");
    timer_case(0, SPEECH_TIMER_RUNNING, 3600 + 120 + 3, "words/timer_1 words/left_m num/001 units/hour_1 num_f/002 units/minute_2 num/003 units/second_2");
    timer_case(0, SPEECH_TIMER_RUNNING, 2 * 3600, "words/timer_1 words/left_n num/002 units/hour_2");
    timer_case(1, SPEECH_TIMER_RUNNING, 21, "words/timer_2 words/left_f num_f/021 units/second_1");
    timer_case(1, SPEECH_TIMER_RUNNING, 0, "words/timer_2 words/left_n num/000 units/second_5");
    timer_case(0, SPEECH_TIMER_PAUSED, 22 * 60, "words/timer_1 words/paused_m words/left_n num_f/022 units/minute_2");
    timer_case(1, SPEECH_TIMER_IDLE, 0, "words/timer_2 words/not_running");
    timer_case(0, SPEECH_TIMER_RUNNING, 23 * 3600 + 59 * 60 + 59,
               "words/timer_1 words/left_n num/023 units/hour_2 num/059 units/minute_5 num/059 units/second_5");

    // two timers in one plan stay within the limit
    speech_clear(&p);
    speech_timer(&p, 0, SPEECH_TIMER_PAUSED, 23 * 3600 + 59 * 60 + 59);
    speech_timer(&p, 1, SPEECH_TIMER_PAUSED, 23 * 3600 + 59 * 60 + 59);
    if (p.n != 18) { printf("FAIL two timers: %u parts\n", p.n); ++failures; }

    // timer events (0.13.8)
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 5 * 60, 0);
    expect(&p, "words/timer_1_on num/005 units/minute_5", "event started 5 min");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_STARTED, 60 + 21, 0);
    expect(&p, "words/timer_2_on num_f_acc/001 units/minute_1_acc num_f_acc/021 units/second_1_acc", "event started 1:21");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 3600 + 11 * 60 + 2, 0);
    expect(&p, "words/timer_1_on num/001 units/hour_1 num/011 units/minute_5 num_f/002 units/second_2", "event started 1:11:02");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_FINISHED, 15 * 60, 0);
    expect(&p, "words/timer_1_on num/015 units/minute_5 words/finished", "event finished");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_PAUSED, 0, 0);
    expect(&p, "words/timer_2 words/paused_m", "event paused");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_RESUMED, 0, 5 * 60 + 30);
    expect(&p, "words/timer_1 words/resumed_m words/left_n num/005 units/minute_5 num/030 units/second_5", "event resumed");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_CANCELLED, 0, 0);
    expect(&p, "words/timer_2 words/cancelled_m", "event cancelled");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 30, 0);
    expect(&p, "words/timer_1_on num/030 units/second_5", "event started 30 s");

    // birthday (0.13.9)
    speech_clear(&p); speech_birthday(&p, 42);
    expect(&p, "phrases/birthday.today words/turns num/042 units/year_2", "birthday 42");
    speech_clear(&p); speech_birthday(&p, 21);
    expect(&p, "phrases/birthday.today words/turns num/021 units/year_1", "birthday 21");
    speech_clear(&p); speech_birthday(&p, 5);
    expect(&p, "phrases/birthday.today words/turns num/005 units/year_5", "birthday 5");
    speech_clear(&p); speech_birthday(&p, 101);
    expect(&p, "phrases/birthday.today words/turns num/100 num/001 units/year_1", "birthday 101");
    speech_clear(&p); speech_birthday(&p, 0);
    expect(&p, "phrases/birthday.today", "birthday without year");
    speech_clear(&p); speech_birthday(&p, 111);
    expect(&p, "phrases/birthday.today words/turns num/100 num/011 units/year_5", "birthday 111");

    // whole recordings when the pack has them (0.13.10)
    speech_set_has(all_files);
    time_case(7, 22, "hours/07 minutes/22");
    time_case(15, 0, "hours/15 words/exactly");
    time_case(0, 0, "phrases/clock.midnight");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 5 * 60, 0);
    expect(&p, "phrases/timer.1.started minutes/05", "whole started");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_STARTED, 3600 + 21, 0);
    expect(&p, "phrases/timer.2.started hours/01 seconds/21", "whole started 1:00:21");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_RESUMED, 600, 61);
    expect(&p, "phrases/timer.1.resumed words/left_f minutes/01 seconds/01", "whole resumed 1:01");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_FINISHED, 600, 0);
    expect(&p, "phrases/timer.2.finished", "whole finished");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_CANCELLED, 600, 0);
    expect(&p, "phrases/timer.1.cancelled", "whole cancelled");
    speech_clear(&p); speech_timer(&p, 0, SPEECH_TIMER_RUNNING, 2 * 3600 + 22 * 60);
    expect(&p, "words/timer_1 words/left_n hours/02 minutes/22", "whole timer left");
    speech_set_has(only_minutes);                       // partly recorded: pairs where present, pieces elsewhere
    time_case(7, 22, "num/007 units/hour_5 minutes/22");
    speech_set_has(NULL);
    speech_set_exact(false);                            // 0.14.7: no "ровно"
    time_case(15, 0, "num/015 units/hour_5");
    time_case(0, 0, "phrases/clock.midnight");
    speech_set_exact(true);

    // every path of the recording list fits a plan part whole (0.13.11: 32 bytes cut
    // "phrases/sound.silent_mode_on.wav" to ".wa", so quiet mode said nothing)
    FILE *csv = fopen(RU_CSV, "r");
    if (!csv) { printf("FAIL cannot open %s\n", RU_CSV); ++failures; }
    else {
        char line[512]; unsigned rows = 0;
        while (fgets(line, sizeof line, csv)) {
            char *a = strchr(line, ','), *b = a ? strchr(a + 1, ',') : NULL;
            if (!b || (strncmp(a + 1, "phrases/", 8) && strncmp(a + 1, "tokens/", 7))) continue;
            *b = 0; ++rows;
            speech_clear(&p); speech_add(&p, a + 1);
            if (strcmp(p.part[0], a + 1)) { printf("FAIL path cut: %s -> %s\n", a + 1, p.part[0]); ++failures; }
        }
        fclose(csv);
        if (rows < 400) { printf("FAIL only %u paths in %s\n", rows, RU_CSV); ++failures; }
    }

    // ---- German (1.1.0) ----
    FILE *dcsv = fopen(DE_CSV, "r");
    if (!dcsv) { printf("FAIL cannot open %s\n", DE_CSV); ++failures; }
    else {
        char line[512];
        while (fgets(line, sizeof line, dcsv) && de_n < 700u) {
            char *a = strchr(line, ','), *b = a ? strchr(a + 1, ',') : NULL;
            if (!b || (strncmp(a + 1, "phrases/", 8) && strncmp(a + 1, "tokens/", 7))) continue;
            *b = 0; snprintf(de_paths[de_n++], SPEECH_PART_LEN, "%s", a + 1);
        }
        fclose(dcsv);
        if (de_n < 500u) { printf("FAIL only %u paths in %s\n", de_n, DE_CSV); ++failures; }
    }
    speech_set_lang(SPEECH_LANG_DE);
    speech_set_has(de_recorded_old);                    // the pack as first recorded: pieces
    time_case(0, 0, "phrases/clock.midnight");
    time_case(1, 0, "num_ein/001 words/uhr");
    time_case(2, 1, "num/002 words/uhr num/001");
    time_case(14, 25, "num/014 words/uhr num/025");
    time_case(0, 15, "num/000 words/uhr num/015");
    speech_clear(&p); speech_date(&p, 1, 14, 12, 2026);
    expect(&p, "weekday/1 ord_n/014 month/12 words/two_thousand num/026", "de date 2026-12-14");
    speech_clear(&p); speech_date(&p, 6, 1, 1, 2000);
    expect(&p, "weekday/6 ord_n/001 month/01 words/two_thousand", "de date 2000");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_WEEKDAY, 3, 7, 30);
    expect(&p, "words/next_alarm words/on_weekday_3 num/007 words/uhr num/030", "de alarm Wednesday");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_TOMORROW, 0, 0, 0);
    expect(&p, "words/next_alarm words/tomorrow_at num/000 words/uhr", "de alarm 0:00");
    speech_clear(&p); speech_next_alarm(&p, false, SPEECH_DAY_TODAY, 0, 0, 0);
    expect(&p, "phrases/alarm.none", "de no alarm");
    timer_case(0, SPEECH_TIMER_RUNNING, 5 * 60 + 30, "words/timer_1 words/left num/005 units/minute_n num/030 units/second_n");
    timer_case(1, SPEECH_TIMER_PAUSED, 3600 + 60 + 1, "words/timer_2 words/paused words/left num_f/001 units/hour_1 num_f/001 units/minute_1 num_f/001 units/second_1");
    timer_case(0, SPEECH_TIMER_IDLE, 0, "words/timer_1 words/not_running");
    timer_case(0, SPEECH_TIMER_RUNNING, 0, "words/timer_1 words/left num/000 units/second_n");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 5 * 60, 0);
    expect(&p, "words/timer_1_on num/005 units/minute_n words/set", "de started");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_FINISHED, 60, 0);
    expect(&p, "words/timer_2_over num_f/001 units/minute_1 words/finished", "de finished");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_RESUMED, 600, 90);
    expect(&p, "words/timer_1 words/resumed words/left num_f/001 units/minute_1 num/030 units/second_n", "de resumed");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_CANCELLED, 600, 0);
    expect(&p, "words/timer_2 words/cancelled", "de cancelled");
    speech_clear(&p); speech_birthday(&p, 42);
    expect(&p, "phrases/birthday.today words/turns num/042 units/years_old_n", "de birthday 42");
    speech_clear(&p); speech_birthday(&p, 1);
    expect(&p, "phrases/birthday.today words/turns num_ein/001 units/years_old_1", "de birthday 1");
    speech_clear(&p); speech_birthday(&p, 105);
    expect(&p, "phrases/birthday.today words/turns num/100 num/005 units/years_old_n", "de birthday 105");
    speech_set_has(de_listed);                          // the full list: whole recordings
    time_case(7, 0, "words/exactly hours/07");
    time_case(7, 22, "hours/07 num/022");
    speech_clear(&p); speech_timer_event(&p, 0, SPEECH_EVENT_STARTED, 3600 + 5 * 60, 0);
    expect(&p, "phrases/timer.1.started hours_dur/01 minutes/05", "de whole started");
    speech_clear(&p); speech_timer_event(&p, 1, SPEECH_EVENT_RESUMED, 600, 30);
    expect(&p, "phrases/timer.2.resumed words/left seconds/30", "de whole resumed");
    speech_clear(&p); speech_next_alarm(&p, true, SPEECH_DAY_TODAY, 0, 7, 0);
    expect(&p, "words/next_alarm words/today_at hours/07", "de alarm, no genau");
    // every plan names listed files only, with and without the later recordings
    for (unsigned pass = 0; pass < 2; ++pass) {
        speech_set_has(pass ? de_listed : de_recorded_old);
        for (unsigned h = 0; h < 24; ++h) for (unsigned m = 0; m < 60; ++m) {
            speech_clear(&p); speech_time(&p, h, m); de_all_listed(&p, "de time");
            speech_clear(&p); speech_next_alarm(&p, true, (speech_day_t)(m % 3), m % 7 + 1, h, m); de_all_listed(&p, "de alarm");
        }
        for (unsigned d = 1; d <= 31; ++d) { speech_clear(&p); speech_date(&p, d % 7 + 1, d, d % 12 + 1, 2000 + d * 3); de_all_listed(&p, "de date"); }
        for (uint32_t t = 0; t < 30u * 3600u; t += 37u)
            for (unsigned e = 0; e < 5; ++e) {
                speech_clear(&p); speech_timer_event(&p, t & 1u, (speech_timer_event_t)e, t, t / 2u); de_all_listed(&p, "de timer event");
                speech_clear(&p); speech_timer(&p, t & 1u, (speech_timer_state_t)(e % 3), t); de_all_listed(&p, "de timer");
            }
        for (unsigned a = 0; a <= 131; ++a) { speech_clear(&p); speech_birthday(&p, a); de_all_listed(&p, "de birthday"); }
    }
    speech_set_has(NULL);
    speech_set_lang(SPEECH_LANG_RU);

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    puts("speech: all cases passed");
    return 0;
}
