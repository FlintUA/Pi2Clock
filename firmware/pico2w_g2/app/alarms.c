#include "alarms.h"
#include <math.h>
#include <string.h>

void g2_alarms_init(g2_alarms_t *s) {
    memset(s, 0, sizeof *s);
    alarm_scheduler_init(&s->scheduler);
    s->ringing = -1;
}

static void start_ring(g2_alarms_t *s, unsigned slot, uint8_t hour, uint8_t minute, uint64_t now, bool snooze) {
    s->ringing = (int)slot;
    s->ring_from_snooze = snooze;
    s->ring_started_ms = now;
    s->ring_hour = hour; s->ring_minute = minute;
    s->snooze[slot].pending = false;
}

g2_alarm_event_t g2_alarms_service(g2_alarms_t *s, const alarm_entry_t alarms[CLOCK_ALARM_COUNT],
                                   const ds1302_datetime_t *local, uint64_t now) {
    // now may be slightly older than a ring started from a command: never a negative age.
    if (s->ringing >= 0 && now >= s->ring_started_ms && now - s->ring_started_ms >= G2_ALARM_RING_MS) {
        unsigned i = (unsigned)s->ringing;
        s->missed_mask |= (alarm_mask_t)(1u << i);
        s->missed_hour[i] = s->ring_hour; s->missed_minute[i] = s->ring_minute;
        s->ringing = -1;
        return G2_ALARM_MISSED;
    }
    if (local) {
        int due = alarm_scheduler_claim_due(&s->scheduler, alarms, local->year, local->month, local->day,
                                            local->hour, local->minute, NULL);
        if (due >= 0) {
            start_ring(s, (unsigned)due, alarms[due].hour, alarms[due].minute, now, false);
            return G2_ALARM_RING;
        }
    }
    if (s->ringing < 0) {
        int n = g2_alarms_next_snooze(s);
        if (n >= 0 && now >= s->snooze[n].deadline_ms) {
            start_ring(s, (unsigned)n, s->snooze[n].hour, s->snooze[n].minute, now, true);
            return G2_ALARM_RING;
        }
    }
    return G2_ALARM_NONE;
}

bool g2_alarms_ring_now(g2_alarms_t *s, unsigned slot, uint8_t hour, uint8_t minute, uint64_t now) {
    if (slot >= CLOCK_ALARM_COUNT) return false;
    start_ring(s, slot, hour, minute, now, false);
    return true;
}

int g2_alarms_stop(g2_alarms_t *s) {
    int was = s->ringing;
    s->ringing = -1;
    return was;
}

bool g2_alarms_snooze(g2_alarms_t *s, uint64_t now, const ds1302_datetime_t *local) {
    if (s->ringing < 0) return false;
    g2_snooze_t *z = &s->snooze[s->ringing];
    z->pending = true;
    z->deadline_ms = now + G2_ALARM_SNOOZE_MS;
    if (local) {
        unsigned t = (local->hour * 3600u + local->minute * 60u + local->second + G2_ALARM_SNOOZE_MS / 1000u) % 86400u;
        z->hour = (uint8_t)(t / 3600u); z->minute = (uint8_t)(t / 60u % 60u);
    } else { z->hour = s->ring_hour; z->minute = s->ring_minute; }
    s->ringing = -1;
    return true;
}

unsigned g2_alarms_cancel_snoozes(g2_alarms_t *s) {
    unsigned n = 0;
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) if (s->snooze[i].pending) { s->snooze[i].pending = false; ++n; }
    return n;
}

void g2_alarms_forget(g2_alarms_t *s, unsigned slot) {
    if (slot >= CLOCK_ALARM_COUNT) return;
    s->snooze[slot].pending = false;
    s->missed_mask &= (alarm_mask_t)~(1u << slot);
}

int g2_alarms_next_snooze(const g2_alarms_t *s) {
    int best = -1;
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i)
        if (s->snooze[i].pending && (best < 0 || s->snooze[i].deadline_ms < s->snooze[best].deadline_ms)) best = (int)i;
    return best;
}

int g2_alarms_first_missed(const g2_alarms_t *s) {
    for (unsigned i = 0; i < CLOCK_ALARM_COUNT; ++i) if (s->missed_mask & (1u << i)) return (int)i;
    return -1;
}

void g2_alarms_acknowledge_missed(g2_alarms_t *s) { s->missed_mask = 0; }

unsigned g2_alarm_ramp_volume(unsigned target, bool ramp, uint64_t elapsed_ms) {
    if (!ramp || elapsed_ms >= G2_ALARM_RAMP_MS || target == 0) return target;
    float db = -30.0f * (1.0f - (float)elapsed_ms / (float)G2_ALARM_RAMP_MS);
    unsigned v = (unsigned)lroundf((float)target * powf(10.0f, db / 20.0f));
    return v ? v : 1u;
}

// ---- Editor ---------------------------------------------------------------------------------
static g2_days_choice_t choice_of(uint8_t mask) {
    return mask == CLOCK_ALARM_DAYS_ALL ? G2_DAYS_DAILY : mask == CLOCK_ALARM_DAYS_WEEKDAYS ? G2_DAYS_WEEKDAYS :
           mask == CLOCK_ALARM_DAYS_WEEKEND ? G2_DAYS_WEEKEND : G2_DAYS_CUSTOM;
}

void g2_alarm_editor_open(g2_alarm_editor_t *e, unsigned slot, const alarm_entry_t *current) {
    memset(e, 0, sizeof *e);
    e->slot = slot;
    e->draft = *current;
    e->draft.enabled = true;
    if (!e->draft.weekdays) e->draft.weekdays = CLOCK_ALARM_DAYS_ALL;
    if (!e->draft.track) e->draft.track = 1;
    e->track_index = (uint16_t)(e->draft.track - 1u);
    e->field = G2_AE_ENABLED;
    e->days = choice_of(e->draft.weekdays);
}

static int wrap(int v, int lo, int hi) { return v < lo ? hi : v > hi ? lo : v; }

void g2_alarm_editor_rotate(g2_alarm_editor_t *e, int dir, unsigned track_count) {
    if (!dir) return;
    dir = dir > 0 ? 1 : -1;
    alarm_entry_t *d = &e->draft;
    switch (e->field) {
    case G2_AE_ENABLED: d->enabled = !d->enabled; break;
    case G2_AE_HOUR: d->hour = (uint8_t)wrap(d->hour + dir, 0, 23); break;
    case G2_AE_MINUTE: d->minute = (uint8_t)wrap(d->minute + dir, 0, 59); break;
    case G2_AE_DAYS:
        e->days = (g2_days_choice_t)wrap((int)e->days + dir, G2_DAYS_DAILY, G2_DAYS_CUSTOM);
        if (e->days == G2_DAYS_DAILY) d->weekdays = CLOCK_ALARM_DAYS_ALL;
        else if (e->days == G2_DAYS_WEEKDAYS) d->weekdays = CLOCK_ALARM_DAYS_WEEKDAYS;
        else if (e->days == G2_DAYS_WEEKEND) d->weekdays = CLOCK_ALARM_DAYS_WEEKEND;
        break;   // Custom starts from the mask shown before
    case G2_AE_DAY_EACH: d->weekdays ^= (uint8_t)(1u << e->day); break;
    case G2_AE_SOUND: d->sound = (alarm_sound_t)wrap((int)d->sound + dir, ALARM_SOUND_SIGNAL, ALARM_SOUND_RANDOM); break;
    case G2_AE_TRACK: {         // over the library; d->track follows (1..255) so the entry stays valid
        int max = track_count ? (int)track_count : (int)CLOCK_ALARM_MAX_TRACK;
        int i = e->track_index >= max ? max - 1 : (int)e->track_index;
        e->track_index = (uint16_t)wrap(i + dir, 0, max - 1);
        d->track = (uint8_t)(e->track_index % 255u + 1u);
        break;
    }
    }
}

g2_alarm_editor_result_t g2_alarm_editor_next(g2_alarm_editor_t *e) {
    switch (e->field) {
    case G2_AE_ENABLED: e->field = G2_AE_HOUR; break;
    case G2_AE_HOUR: e->field = G2_AE_MINUTE; break;
    case G2_AE_MINUTE: e->field = G2_AE_DAYS; break;
    case G2_AE_DAYS:
        if (e->days == G2_DAYS_CUSTOM) { e->field = G2_AE_DAY_EACH; e->day = 0; }
        else e->field = G2_AE_SOUND;
        break;
    case G2_AE_DAY_EACH:
        if (e->day < 6) { ++e->day; break; }
        if (!(e->draft.weekdays & CLOCK_ALARM_DAYS_ALL)) return G2_AE_REFUSED;
        e->field = G2_AE_SOUND;
        break;
    case G2_AE_SOUND:
        if (e->draft.sound != ALARM_SOUND_MUSIC) return G2_AE_SAVE;
        e->field = G2_AE_TRACK;
        break;
    case G2_AE_TRACK: return G2_AE_SAVE;
    }
    return G2_AE_STAY;
}

g2_alarm_editor_result_t g2_alarm_editor_back(g2_alarm_editor_t *e) {
    switch (e->field) {
    case G2_AE_ENABLED: return G2_AE_CANCEL;
    case G2_AE_HOUR: e->field = G2_AE_ENABLED; break;
    case G2_AE_MINUTE: e->field = G2_AE_HOUR; break;
    case G2_AE_DAYS: e->field = G2_AE_MINUTE; break;
    case G2_AE_DAY_EACH: if (e->day) --e->day; else e->field = G2_AE_DAYS; break;
    case G2_AE_SOUND:
        if (e->days == G2_DAYS_CUSTOM) { e->field = G2_AE_DAY_EACH; e->day = 6; }
        else e->field = G2_AE_DAYS;
        break;
    case G2_AE_TRACK: e->field = G2_AE_SOUND; break;
    }
    return G2_AE_STAY;
}

const char *g2_alarm_days_text(uint8_t mask, char out[8]) {
    if (mask == CLOCK_ALARM_DAYS_ALL) return "Daily";
    if (mask == CLOCK_ALARM_DAYS_WEEKDAYS) return "Mon-Fri";
    if (mask == CLOCK_ALARM_DAYS_WEEKEND) return "Sat-Sun";
    static const char letters[] = "MTWTFSS";
    for (unsigned i = 0; i < 7; ++i) out[i] = (mask & (1u << i)) ? letters[i] : '.';
    out[7] = 0;
    return out;
}
