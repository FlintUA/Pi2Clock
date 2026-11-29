#include "timers.h"

void g2_timer_init(g2_timer_t *t, uint32_t duration_s) {
    *t = (g2_timer_t){0};
    t->duration_s = duration_s > G2_TIMER_MAX_SECONDS ? G2_TIMER_MAX_SECONDS : duration_s;
}

bool g2_timer_set_duration(g2_timer_t *t, uint32_t s) {
    if (t->state != G2_TIMER_STOPPED || !s || s > G2_TIMER_MAX_SECONDS) return false;
    t->duration_s = s;
    return true;
}

bool g2_timer_start(g2_timer_t *t, uint64_t now) {
    if (t->state != G2_TIMER_STOPPED || !t->duration_s) return false;
    t->started_s = t->duration_s;
    t->deadline_ms = now + (uint64_t)t->duration_s * 1000u;
    t->state = G2_TIMER_RUNNING;
    return true;
}

bool g2_timer_pause(g2_timer_t *t, uint64_t now) {
    if (t->state != G2_TIMER_RUNNING) return false;
    t->left_ms = t->deadline_ms > now ? (uint32_t)(t->deadline_ms - now) : 0u;
    t->state = G2_TIMER_PAUSED;
    return true;
}

bool g2_timer_resume(g2_timer_t *t, uint64_t now) {
    if (t->state != G2_TIMER_PAUSED) return false;
    t->deadline_ms = now + t->left_ms;
    t->state = G2_TIMER_RUNNING;
    return true;
}

void g2_timer_reset(g2_timer_t *t) { t->state = G2_TIMER_STOPPED; t->left_ms = 0; t->deadline_ms = 0; }

bool g2_timer_toggle(g2_timer_t *t, uint64_t now) {
    switch (t->state) {
        case G2_TIMER_STOPPED: return g2_timer_start(t, now);
        case G2_TIMER_RUNNING: return g2_timer_pause(t, now);
        case G2_TIMER_PAUSED: return g2_timer_resume(t, now);
        default: return false;
    }
}

uint32_t g2_timer_remaining_s(const g2_timer_t *t, uint64_t now) {
    switch (t->state) {
        case G2_TIMER_RUNNING: return t->deadline_ms > now ? (uint32_t)((t->deadline_ms - now + 999u) / 1000u) : 0u;
        case G2_TIMER_PAUSED: return (t->left_ms + 999u) / 1000u;
        case G2_TIMER_FINISHED: return 0u;
        default: return t->duration_s;
    }
}

bool g2_timer_service(g2_timer_t *t, uint64_t now) {
    if (t->state != G2_TIMER_RUNNING || now < t->deadline_ms) return false;
    t->state = G2_TIMER_FINISHED;
    t->finished_ms = now;
    return true;
}

void g2_timer_acknowledge(g2_timer_t *t) { if (t->state == G2_TIMER_FINISHED) g2_timer_reset(t); }
