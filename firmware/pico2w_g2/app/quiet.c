#include "quiet.h"

const uint8_t quiet_default_actions[QE_COUNT] = {QA_SOUND_LIGHT, QA_LIGHT, QA_LIGHT, QA_NOTHING, QA_LIGHT};

void quiet_schedule(quiet_t *q, bool inside) {
    if (!inside) q->lifted = false;            // the next quiet hours are quiet again
    q->scheduled = inside;
}

bool quiet_active(const quiet_t *q) { return q->manual || (q->scheduled && !q->lifted); }

bool quiet_toggle(quiet_t *q) {
    if (quiet_active(q)) {
        q->manual = false;
        if (q->scheduled) q->lifted = true;
    } else {
        q->manual = true;
        q->lifted = false;
    }
    return quiet_active(q);
}

quiet_action_t quiet_action(const quiet_t *q, const uint8_t actions[QE_COUNT], quiet_event_t e) {
    if (!quiet_active(q) || e >= QE_COUNT) return QA_SOUND_LIGHT;
    return actions[e] <= QA_NOTHING ? (quiet_action_t)actions[e] : QA_SOUND_LIGHT;
}
