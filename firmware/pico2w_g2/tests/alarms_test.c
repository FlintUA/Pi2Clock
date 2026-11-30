#include <assert.h>
#include <string.h>
#include "alarms.h"

static ds1302_datetime_t at(uint8_t day, uint8_t h, uint8_t m, uint8_t s) {
    // 2026-11-30 is a Monday
    return (ds1302_datetime_t){2026, 11, day, 0, h, m, s};
}

int main(void) {
    alarm_entry_t a[CLOCK_ALARM_COUNT];
    alarm_defaults(a);
    a[0].enabled = true; a[0].hour = 7; a[0].minute = 0; a[0].weekdays = CLOCK_ALARM_DAYS_WEEKDAYS;
    g2_alarms_t s;
    g2_alarms_init(&s);
    ds1302_datetime_t t = at(30, 6, 59, 50);

    // not due yet; untrusted time never rings
    assert(g2_alarms_service(&s, a, &t, 0) == G2_ALARM_NONE && s.ringing < 0);
    t = at(30, 7, 0, 0);
    assert(g2_alarms_service(&s, a, NULL, 1000) == G2_ALARM_NONE);
    assert(g2_alarms_service(&s, a, &t, 1000) == G2_ALARM_RING && s.ringing == 0);
    assert(g2_alarms_service(&s, a, &t, 2000) == G2_ALARM_NONE);          // once per minute

    // snooze: 3 minutes, shown as 07:03, rings again from the snooze
    t = at(30, 7, 0, 20);
    assert(g2_alarms_snooze(&s, 20000, &t) && s.ringing < 0);
    assert(g2_alarms_next_snooze(&s) == 0 && s.snooze[0].hour == 7 && s.snooze[0].minute == 3);
    assert(g2_alarms_service(&s, a, &t, 20000 + G2_ALARM_SNOOZE_MS - 1) == G2_ALARM_NONE);
    assert(g2_alarms_service(&s, a, &t, 20000 + G2_ALARM_SNOOZE_MS) == G2_ALARM_RING && s.ringing == 0);
    assert(s.ring_hour == 7 && s.ring_minute == 3 && !s.snooze[0].pending && s.ring_from_snooze);

    // no reaction: stops after five minutes and leaves a missed mark
    uint64_t r = s.ring_started_ms;
    assert(g2_alarms_service(&s, a, &t, r + G2_ALARM_RING_MS - 1) == G2_ALARM_NONE && s.ringing == 0);
    assert(g2_alarms_service(&s, a, &t, r + G2_ALARM_RING_MS) == G2_ALARM_MISSED && s.ringing < 0);
    assert(g2_alarms_first_missed(&s) == 0 && s.missed_minute[0] == 3);
    g2_alarms_acknowledge_missed(&s);
    assert(g2_alarms_first_missed(&s) < 0);

    // weekend: Mon-Fri alarm does not ring on Saturday 2026-12-05
    g2_alarms_init(&s);
    t = (ds1302_datetime_t){2026, 12, 5, 0, 7, 0, 0};
    assert(g2_alarms_service(&s, a, &t, 0) == G2_ALARM_NONE);

    // a ring stamped after the caller's `now` (USB test) is not "missed" at once (0.3.0 bug)
    g2_alarms_init(&s);
    assert(g2_alarms_ring_now(&s, 0, 7, 0, 5000));
    assert(g2_alarms_service(&s, a, NULL, 4990) == G2_ALARM_NONE && s.ringing == 0);
    assert(g2_alarms_service(&s, a, NULL, 5000 + G2_ALARM_RING_MS) == G2_ALARM_MISSED);

    // stop, cancel snoozes, forget
    g2_alarms_init(&s);
    assert(g2_alarms_ring_now(&s, 2, 9, 0, 0) && g2_alarms_stop(&s) == 2 && g2_alarms_stop(&s) == -1);
    assert(g2_alarms_ring_now(&s, 1, 8, 0, 0) && g2_alarms_snooze(&s, 0, NULL));
    assert(g2_alarms_ring_now(&s, 3, 9, 0, 0) && g2_alarms_snooze(&s, 1000, NULL));
    assert(g2_alarms_next_snooze(&s) == 1);
    g2_alarms_forget(&s, 1);
    assert(g2_alarms_next_snooze(&s) == 3 && g2_alarms_cancel_snoozes(&s) == 1 && g2_alarms_next_snooze(&s) < 0);

    // a newly due alarm replaces the ringing one
    g2_alarms_init(&s);
    a[1] = a[0]; a[1].minute = 2;
    t = at(30, 7, 0, 0);
    assert(g2_alarms_service(&s, a, &t, 0) == G2_ALARM_RING && s.ringing == 0);
    t = at(30, 7, 2, 0);
    assert(g2_alarms_service(&s, a, &t, 120000) == G2_ALARM_RING && s.ringing == 1 && s.ring_started_ms == 120000);

    // ten slots (G2 0.4.1): slot 10 rings and leaves a missed mark beyond the first eight bits
    assert(CLOCK_ALARM_COUNT == 10u);
    alarm_defaults(a);
    a[9].enabled = true; a[9].hour = 21; a[9].minute = 15;
    g2_alarms_init(&s);
    t = at(30, 21, 15, 0);
    assert(g2_alarms_service(&s, a, &t, 0) == G2_ALARM_RING && s.ringing == 9);
    assert(g2_alarms_service(&s, a, &t, G2_ALARM_RING_MS) == G2_ALARM_MISSED && g2_alarms_first_missed(&s) == 9);
    a[9].enabled = false;
    a[0].enabled = true; a[0].hour = 7; a[0].minute = 0; a[0].weekdays = CLOCK_ALARM_DAYS_WEEKDAYS;

    // fade-in: -30 dB at the start, full volume after 10 s, never 0 for a nonzero target
    assert(g2_alarm_ramp_volume(60, false, 0) == 60);
    assert(g2_alarm_ramp_volume(60, true, 0) == 2);
    assert(g2_alarm_ramp_volume(60, true, 5000) > 2 && g2_alarm_ramp_volume(60, true, 5000) < 20);
    assert(g2_alarm_ramp_volume(60, true, G2_ALARM_RAMP_MS) == 60);
    assert(g2_alarm_ramp_volume(5, true, 0) == 1 && g2_alarm_ramp_volume(0, true, 0) == 0);

    // editor: proposes ON, Custom days, music track, nothing applied before the end
    g2_alarm_editor_t e;
    alarm_entry_t off = a[4];
    g2_alarm_editor_open(&e, 4, &off);
    assert(e.draft.enabled && e.field == G2_AE_ENABLED);
    assert(g2_alarm_editor_back(&e) == G2_AE_CANCEL);
    g2_alarm_editor_open(&e, 4, &off);
    assert(g2_alarm_editor_next(&e) == G2_AE_STAY && e.field == G2_AE_HOUR);
    g2_alarm_editor_rotate(&e, -1, 10);
    assert(e.draft.hour == 10);                                            // default 11:00 for slot 5
    g2_alarm_editor_next(&e);
    g2_alarm_editor_rotate(&e, -1, 10);
    assert(e.draft.minute == 59);                                          // wraps
    g2_alarm_editor_next(&e);
    assert(e.field == G2_AE_DAYS && e.days == G2_DAYS_DAILY);
    g2_alarm_editor_rotate(&e, 1, 10);
    assert(e.draft.weekdays == CLOCK_ALARM_DAYS_WEEKDAYS);
    g2_alarm_editor_rotate(&e, 1, 10); g2_alarm_editor_rotate(&e, 1, 10);
    assert(e.days == G2_DAYS_CUSTOM && e.draft.weekdays == CLOCK_ALARM_DAYS_WEEKEND);
    g2_alarm_editor_next(&e);
    assert(e.field == G2_AE_DAY_EACH && e.day == 0);
    for (unsigned d = 0; d < 7; ++d) {                                     // turn every day off
        if (e.draft.weekdays & (1u << e.day)) g2_alarm_editor_rotate(&e, 1, 10);
        if (d < 6) assert(g2_alarm_editor_next(&e) == G2_AE_STAY);
    }
    assert(g2_alarm_editor_next(&e) == G2_AE_REFUSED && e.field == G2_AE_DAY_EACH);
    g2_alarm_editor_rotate(&e, 1, 10);                                     // Sunday on
    assert(g2_alarm_editor_next(&e) == G2_AE_STAY && e.field == G2_AE_SOUND);
    char buf[8];
    assert(!strcmp(g2_alarm_days_text(e.draft.weekdays, buf), "......S"));
    assert(g2_alarm_editor_back(&e) == G2_AE_STAY && e.field == G2_AE_DAY_EACH && e.day == 6);
    g2_alarm_editor_next(&e);
    g2_alarm_editor_rotate(&e, 1, 10);
    assert(e.draft.sound == ALARM_SOUND_MUSIC);
    assert(g2_alarm_editor_next(&e) == G2_AE_STAY && e.field == G2_AE_TRACK);
    g2_alarm_editor_rotate(&e, -1, 10);
    assert(e.draft.track == 10);                                           // wraps within the card's tracks
    assert(g2_alarm_editor_next(&e) == G2_AE_SAVE);
    assert(alarm_entry_valid(&e.draft) && !off.enabled);
    // random and signal save from the sound field
    g2_alarm_editor_open(&e, 0, &a[0]);
    e.field = G2_AE_SOUND; e.draft.sound = ALARM_SOUND_RANDOM;
    assert(g2_alarm_editor_next(&e) == G2_AE_SAVE);
    assert(!strcmp(g2_alarm_days_text(CLOCK_ALARM_DAYS_WEEKDAYS, buf), "Mon-Fri"));
    return 0;
}
