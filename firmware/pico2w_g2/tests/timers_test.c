#include <assert.h>
#include "timers.h"

int main(void) {
    g2_timer_t t;
    g2_timer_init(&t, 0);
    assert(!g2_timer_start(&t, 0));                         // no duration
    assert(g2_timer_set_duration(&t, 90));
    assert(g2_timer_remaining_s(&t, 0) == 90);
    assert(g2_timer_start(&t, 1000) && t.state == G2_TIMER_RUNNING && t.started_s == 90);
    assert(!g2_timer_set_duration(&t, 30) && t.duration_s == 90);   // rotation never changes a running timer
    assert(g2_timer_remaining_s(&t, 1000) == 90);
    assert(g2_timer_remaining_s(&t, 1001) == 90);           // rounded up
    assert(g2_timer_remaining_s(&t, 2000) == 89);
    assert(g2_timer_pause(&t, 31000) && g2_timer_remaining_s(&t, 999999) == 60);   // frozen while paused
    assert(!g2_timer_service(&t, 999999));
    assert(g2_timer_resume(&t, 50000) && g2_timer_remaining_s(&t, 50000) == 60);
    assert(!g2_timer_service(&t, 109999));
    assert(g2_timer_service(&t, 110000) && t.state == G2_TIMER_FINISHED);
    assert(!g2_timer_service(&t, 120000));                  // reported once
    assert(!g2_timer_start(&t, 120000) && !g2_timer_set_duration(&t, 10));   // acknowledge first
    g2_timer_acknowledge(&t);
    assert(t.state == G2_TIMER_STOPPED && t.duration_s == 90);
    // toggle: start -> pause -> resume; reset keeps the duration
    assert(g2_timer_toggle(&t, 0) && t.state == G2_TIMER_RUNNING);
    assert(g2_timer_toggle(&t, 5000) && t.state == G2_TIMER_PAUSED);
    assert(g2_timer_toggle(&t, 6000) && t.state == G2_TIMER_RUNNING);
    g2_timer_reset(&t);
    assert(t.state == G2_TIMER_STOPPED && g2_timer_remaining_s(&t, 0) == 90);
    // limits
    assert(!g2_timer_set_duration(&t, G2_TIMER_MAX_SECONDS + 1) && g2_timer_set_duration(&t, G2_TIMER_MAX_SECONDS));
    g2_timer_init(&t, 999999);
    assert(t.duration_s == G2_TIMER_MAX_SECONDS);
    // two timers are independent
    g2_timer_t a, b;
    g2_timer_init(&a, 60); g2_timer_init(&b, 120);
    g2_timer_start(&a, 0); g2_timer_start(&b, 0);
    assert(g2_timer_service(&a, 60000) && !g2_timer_service(&b, 60000));
    assert(g2_timer_remaining_s(&b, 60000) == 60);
    return 0;
}
