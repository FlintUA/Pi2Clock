#pragma once
#include <stdbool.h>
#include <stdint.h>

// Two independent G2 timers (decision 2026-11-29: two, not three). Pure logic, host-tested.
// A running timer's duration is never changed by rotation; start, pause, resume and reset are
// explicit. The finish is reported once and stays FINISHED until acknowledged.
#define G2_TIMER_COUNT 2
#define G2_TIMER_MAX_SECONDS (24u * 60u * 60u - 1u)

typedef enum { G2_TIMER_STOPPED, G2_TIMER_RUNNING, G2_TIMER_PAUSED, G2_TIMER_FINISHED } g2_timer_state_t;

typedef struct {
    uint32_t duration_s;      // set duration (kept after a reset)
    uint32_t started_s;       // duration at the last start (named in the finish message)
    g2_timer_state_t state;
    uint64_t deadline_ms;     // RUNNING
    uint32_t left_ms;         // PAUSED
    uint64_t finished_ms;     // FINISHED: when it reached zero
} g2_timer_t;

void g2_timer_init(g2_timer_t *t, uint32_t duration_s);
bool g2_timer_set_duration(g2_timer_t *t, uint32_t seconds);   // STOPPED only (FINISHED is acknowledged first)
bool g2_timer_start(g2_timer_t *t, uint64_t now_ms);           // STOPPED with a duration
bool g2_timer_pause(g2_timer_t *t, uint64_t now_ms);           // RUNNING
bool g2_timer_resume(g2_timer_t *t, uint64_t now_ms);          // PAUSED
void g2_timer_reset(g2_timer_t *t);                            // any state -> STOPPED, duration kept
bool g2_timer_toggle(g2_timer_t *t, uint64_t now_ms);          // start / pause / resume
uint32_t g2_timer_remaining_s(const g2_timer_t *t, uint64_t now_ms);   // rounded up; duration when stopped
bool g2_timer_service(g2_timer_t *t, uint64_t now_ms);         // true once when it reaches zero
void g2_timer_acknowledge(g2_timer_t *t);                      // FINISHED -> STOPPED
