#pragma once
#include <stdbool.h>
#include <stdint.h>

// Quiet mode (G2 0.8.0, scheme approved 2026-12-02). One mode, shown as a crossed speaker:
// - switched by the volume encoder press (it replaced "mute");
// - on by itself during the quiet hours; a press then lifts it until the next quiet hours.
// For each event the user chooses what happens in quiet mode: sound and light, light only, nothing.
// Outside quiet mode every event has sound and light. Pure logic, host-tested (tests/quiet_test.c).
typedef enum { QE_ALARM, QE_TIMER, QE_CHIME, QE_HALF, QE_BIRTHDAY, QE_COUNT } quiet_event_t;
typedef enum { QA_SOUND_LIGHT, QA_LIGHT, QA_NOTHING } quiet_action_t;

typedef struct {
    bool manual;        // switched on by the encoder press
    bool lifted;        // the scheduled quiet hours were lifted by a press (until they end)
    bool scheduled;     // last known: inside the quiet hours
} quiet_t;

extern const uint8_t quiet_default_actions[QE_COUNT];   // alarm: sound and light, timer: light, chime: light,
                                                        // half hour: nothing, birthday: light
void quiet_schedule(quiet_t *q, bool inside_quiet_hours);   // call every minute or so
bool quiet_active(const quiet_t *q);
bool quiet_toggle(quiet_t *q);                              // encoder press; returns the new state
quiet_action_t quiet_action(const quiet_t *q, const uint8_t actions[QE_COUNT], quiet_event_t e);
static inline bool quiet_sound(quiet_action_t a) { return a == QA_SOUND_LIGHT; }
static inline bool quiet_light(quiet_action_t a) { return a != QA_NOTHING; }
