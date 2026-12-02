// Quiet mode (app/quiet.c): encoder toggle, quiet hours, lifting until the next quiet hours, actions.
#include <assert.h>
#include "quiet.h"

int main(void) {
    quiet_t q = {0};
    uint8_t act[QE_COUNT];
    for (int i = 0; i < QE_COUNT; ++i) act[i] = quiet_default_actions[i];

    assert(!quiet_active(&q) && quiet_action(&q, act, QE_HALF) == QA_SOUND_LIGHT);   // normal: everything sounds
    assert(quiet_toggle(&q) && quiet_active(&q));                                     // press: quiet
    assert(quiet_action(&q, act, QE_ALARM) == QA_SOUND_LIGHT && quiet_action(&q, act, QE_TIMER) == QA_LIGHT);
    assert(quiet_action(&q, act, QE_CHIME) == QA_LIGHT && quiet_action(&q, act, QE_HALF) == QA_NOTHING);
    assert(quiet_action(&q, act, QE_BIRTHDAY) == QA_LIGHT);
    assert(!quiet_toggle(&q) && !quiet_active(&q));                                   // press again: normal

    quiet_schedule(&q, true);                                                         // quiet hours begin
    assert(quiet_active(&q));
    assert(!quiet_toggle(&q));                                                        // lifted by a press
    quiet_schedule(&q, true);
    assert(!quiet_active(&q));                                                        // stays lifted
    quiet_schedule(&q, false);                                                        // quiet hours over
    assert(!quiet_active(&q));
    quiet_schedule(&q, true);                                                         // next quiet hours
    assert(quiet_active(&q));
    quiet_schedule(&q, false);
    assert(!quiet_active(&q));

    assert(quiet_toggle(&q));                                                         // manual, then hours start and end
    quiet_schedule(&q, true); quiet_schedule(&q, false);
    assert(quiet_active(&q));                                                         // manual stays until pressed
    assert(!quiet_toggle(&q));

    act[QE_TIMER] = 9;                                                                // damaged value: sound
    assert(quiet_toggle(&q) && quiet_action(&q, act, QE_TIMER) == QA_SOUND_LIGHT);
    assert(quiet_light(QA_LIGHT) && !quiet_sound(QA_LIGHT) && !quiet_light(QA_NOTHING) && quiet_sound(QA_SOUND_LIGHT));
    return 0;
}
