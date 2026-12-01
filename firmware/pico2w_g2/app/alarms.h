#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "alarm_engine.h"

// G2 alarms (0.3, scheme approved 2026-11-29). The schedule itself is the shared alarm_engine
// (five slots, weekdays, signal/music/random). This module adds what G2 decides differently
// from G1, as pure logic for the host tests:
//   - a ringing alarm stops by itself after five minutes and leaves a "missed" mark;
//   - snooze for three minutes, one pending snooze per slot (RAM only, monotonic time);
//   - alarms ring while timers run (G1 deferred them);
//   - a separate alarm volume with an optional 10 s fade-in;
//   - the OLED editor for one slot.
#define G2_ALARM_RING_MS (5u * 60000u)
#define G2_ALARM_SNOOZE_MS CLOCK_ALARM_SNOOZE_MS        // 3 minutes, as G1
#define G2_ALARM_RAMP_MS 10000u

typedef struct {
    bool pending;
    uint64_t deadline_ms;
    uint8_t hour, minute;       // local time when it rings again (for the clock screen)
} g2_snooze_t;

typedef struct {
    alarm_scheduler_t scheduler;
    int ringing;                // slot 0..4, or -1
    uint64_t ring_started_ms;
    uint8_t ring_hour, ring_minute;            // the scheduled time shown while ringing
    bool ring_from_snooze;                     // a repeat keeps the occurrence's random track
    g2_snooze_t snooze[CLOCK_ALARM_COUNT];
    alarm_mask_t missed_mask;
    uint8_t missed_hour[CLOCK_ALARM_COUNT], missed_minute[CLOCK_ALARM_COUNT];
} g2_alarms_t;

typedef enum { G2_ALARM_NONE, G2_ALARM_RING, G2_ALARM_MISSED } g2_alarm_event_t;

void g2_alarms_init(g2_alarms_t *s);
// Call every loop. `local` is NULL while the clock time is not trusted (no schedule then;
// snoozes still run on monotonic time). RING: s->ringing names the slot (a newly due alarm
// replaces one that is still ringing). MISSED: the ringing alarm timed out.
g2_alarm_event_t g2_alarms_service(g2_alarms_t *s, const alarm_entry_t alarms[CLOCK_ALARM_COUNT],
                                   const ds1302_datetime_t *local, uint64_t now_ms);
// Start ringing now (USB test). Returns false for a bad slot.
bool g2_alarms_ring_now(g2_alarms_t *s, unsigned slot, uint8_t hour, uint8_t minute, uint64_t now_ms);
int g2_alarms_stop(g2_alarms_t *s);                                   // slot that was ringing, or -1
// Snooze the ringing alarm; `local` gives the time shown for the repeat (may be NULL).
bool g2_alarms_snooze(g2_alarms_t *s, uint64_t now_ms, const ds1302_datetime_t *local);
unsigned g2_alarms_cancel_snoozes(g2_alarms_t *s);                    // number cancelled
void g2_alarms_forget(g2_alarms_t *s, unsigned slot);                 // slot edited/disabled
int g2_alarms_next_snooze(const g2_alarms_t *s);                      // earliest pending, or -1
int g2_alarms_first_missed(const g2_alarms_t *s);
void g2_alarms_acknowledge_missed(g2_alarms_t *s);
// Volume while ringing: with the fade-in it rises from -30 dB to the alarm volume in 10 s.
unsigned g2_alarm_ramp_volume(unsigned target, bool ramp, uint64_t elapsed_ms);

// ---- Editor for one slot ------------------------------------------------------------------
// ON/OFF -> hour -> minute -> days -> [7 single days when Custom] -> sound -> [track for MUSIC].
// Nothing is applied until the last field is confirmed.
typedef enum {
    G2_AE_ENABLED, G2_AE_HOUR, G2_AE_MINUTE, G2_AE_DAYS, G2_AE_DAY_EACH, G2_AE_SOUND, G2_AE_TRACK
} g2_alarm_field_t;
typedef enum { G2_DAYS_DAILY, G2_DAYS_WEEKDAYS, G2_DAYS_WEEKEND, G2_DAYS_CUSTOM } g2_days_choice_t;
typedef enum { G2_AE_STAY, G2_AE_SAVE, G2_AE_CANCEL, G2_AE_REFUSED } g2_alarm_editor_result_t;

typedef struct {
    unsigned slot;
    alarm_entry_t draft;
    g2_alarm_field_t field;
    g2_days_choice_t days;
    uint8_t day;                // 0 = Monday, cursor in G2_AE_DAY_EACH
    uint16_t track_index;       // G2_AE_TRACK: position in the music library (0.7.0; the caller sets it
                                // after opening and turns it into a track id when saving)
} g2_alarm_editor_t;

// Opening proposes ON: the editor is opened to set an alarm (cancel keeps the old state).
void g2_alarm_editor_open(g2_alarm_editor_t *e, unsigned slot, const alarm_entry_t *current);
void g2_alarm_editor_rotate(g2_alarm_editor_t *e, int direction, unsigned track_count);
g2_alarm_editor_result_t g2_alarm_editor_next(g2_alarm_editor_t *e);   // REFUSED: no day chosen
g2_alarm_editor_result_t g2_alarm_editor_back(g2_alarm_editor_t *e);   // CANCEL from the first field
// "Daily", "Mon-Fri", "Sat-Sun" or the days as letters, for example "M.W.F..".
const char *g2_alarm_days_text(uint8_t mask, char out[8]);
