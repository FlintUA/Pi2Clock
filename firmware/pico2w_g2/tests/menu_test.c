// SETTINGS menu navigation (app/menu.c): lists, live values with revert, information pages,
// the date and time editor.
#include <assert.h>
#include <string.h>
#include "menu.h"
#include "led_level.h"

int main(void) {
    {   // quiet hours with the days off (0.15.7): 11 rows, the days in a sub-list of seven
        menu_item_t r[MENU_MAX_ROWS];
        assert(menu_children(MI_QUIET, r, MENU_MAX_ROWS) == 11 && r[3] == MI_QUIET_OFF_START && r[5] == MI_QUIET_DAYS);
        assert(menu_children(MI_QUIET_DAYS, r, MENU_MAX_ROWS) == 7 && r[0] == MI_QD_1 && r[6] == MI_QD_7);
        assert(menu_info(MI_QUIET_DAYS)->kind == MK_SUB && menu_info(MI_QD_6)->kind == MK_CHOICE);
    }
    // LED levels (0.14.0): old percents map to the nearest level; strictly rising, 0 off, 20 full
    assert(led_level_from_percent(0) == 0 && led_level_from_percent(100) == 20);
    assert(led_level_value[led_level_from_percent(20)] == 48 && led_level_value[led_level_from_percent(10)] == 28);
    for (unsigned l = 1; l <= LED_LEVELS; ++l) assert(led_level_value[l] > led_level_value[l - 1]);
    menu_t m;
    menu_ctx_t ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.value[MI_FACE] = 2; ctx.value[MI_BRIGHTNESS] = 8; ctx.value[MI_LANGUAGE] = 0;
    ctx.year = 2026; ctx.month = 11; ctx.day = 30; ctx.hour = 21; ctx.minute = 58;

    menu_open(&m);
    assert(m.mode == MENU_LIST && m.parent == MI_ROOT && menu_selected(&m) == MI_DISPLAY);
    menu_rotate(&m, -1, &ctx);                                   // wraps to the last row
    assert(menu_selected(&m) == MI_TEST);                        // the last row (0.8.4)
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_DISPLAY);
    assert(menu_back(&m).kind == MENU_R_EXIT);                   // MINUS at the top: clock

    // Display > clock face: live preview, MINUS restores, press saves
    menu_press(&m, &ctx);
    assert(m.parent == MI_DISPLAY && menu_selected(&m) == MI_FACE);
    menu_result_t r = menu_press(&m, &ctx);
    assert(r.kind == MENU_R_PREVIEW && r.item == MI_FACE && r.value == 2 && m.mode == MENU_VALUE);
    r = menu_rotate(&m, 2, &ctx);
    assert(r.kind == MENU_R_PREVIEW && r.value == 0);            // 2 -> 3 -> 0 (wraps)
    r = menu_back(&m);
    assert(r.kind == MENU_R_REVERT && r.item == MI_FACE && r.value == 2 && m.mode == MENU_LIST);
    menu_press(&m, &ctx);
    menu_rotate(&m, 1, &ctx);
    r = menu_press(&m, &ctx);
    assert(r.kind == MENU_R_COMMIT && r.value == 3 && m.mode == MENU_LIST);

    // brightness is clamped, not wrapped
    menu_rotate(&m, 2, &ctx);
    assert(menu_selected(&m) == MI_BRIGHTNESS);
    menu_press(&m, &ctx);
    r = menu_rotate(&m, 20, &ctx);
    assert(r.value == 16);
    r = menu_rotate(&m, -30, &ctx);
    assert(r.value == 1);
    r = menu_leave(&m);                                          // ALARM / idle while changing: revert
    assert(r.kind == MENU_R_REVERT && r.value == 8 && m.parent == MI_ROOT && m.mode == MENU_LIST);

    // back from a submenu returns to its row
    menu_rotate(&m, 2, &ctx);
    menu_press(&m, &ctx);
    assert(m.parent == MI_TIME && menu_selected(&m) == MI_SYNC);
    assert(menu_press(&m, &ctx).kind == MENU_R_ACTION);
    assert(menu_back(&m).kind == MENU_R_NONE && m.parent == MI_ROOT && menu_selected(&m) == MI_TIME);

    // date and time editor: 30.11. -> February clamps the day; last field press sets the time
    menu_press(&m, &ctx);
    menu_rotate(&m, 1, &ctx);
    menu_press(&m, &ctx);
    assert(m.mode == MENU_DATETIME && m.field == DT_DAY && m.dt[DT_DAY] == 30 && m.dt[DT_YEAR] == 2026);
    menu_rotate(&m, 1, &ctx);                                    // November has 30 days: 30 -> 1
    assert(m.dt[DT_DAY] == 1);
    menu_rotate(&m, -1, &ctx);
    assert(m.dt[DT_DAY] == 30);
    menu_press(&m, &ctx);
    menu_rotate(&m, 3, &ctx);                                    // November -> February
    assert(m.dt[DT_MONTH] == 2 && m.dt[DT_DAY] == 28);
    menu_press(&m, &ctx);
    menu_rotate(&m, 2, &ctx);                                    // 2028 is a leap year, the day stays 28
    assert(m.dt[DT_YEAR] == 2028 && m.dt[DT_DAY] == 28);
    menu_rotate(&m, 500, &ctx);
    assert(m.dt[DT_YEAR] == 2099);
    assert(menu_back(&m).kind == MENU_R_NONE && m.field == DT_MONTH);
    menu_press(&m, &ctx); menu_press(&m, &ctx);
    menu_rotate(&m, 3, &ctx);                                    // 21 -> 0
    assert(m.dt[DT_HOUR] == 0);
    menu_press(&m, &ctx);
    r = menu_press(&m, &ctx);
    assert(r.kind == MENU_R_SET_TIME && m.mode == MENU_LIST);
    assert(menu_days_in_month(2100, 2) == 28 && menu_days_in_month(2000, 2) == 29);

    // Quiet hours: start in quarter hours 0..95, clamped
    menu_back(&m);
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_QUIET);
    menu_press(&m, &ctx);
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_QUIET_START);
    ctx.value[MI_QUIET_START] = 88;                              // 22:00
    menu_press(&m, &ctx);
    r = menu_rotate(&m, 10, &ctx);
    assert(r.value == 95);
    menu_back(&m); menu_back(&m);
    // Signals: hourly chime off / strikes / double beep / voice (0.14.0) wraps
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_SIGNALS);
    menu_press(&m, &ctx);
    assert(menu_selected(&m) == MI_CHIME);
    ctx.value[MI_CHIME] = 2;
    menu_press(&m, &ctx);
    r = menu_rotate(&m, 1, &ctx);
    assert(r.item == MI_CHIME && r.value == 3);
    r = menu_rotate(&m, 1, &ctx);
    assert(r.item == MI_CHIME && r.value == 0);
    menu_press(&m, &ctx);                                           // commit, back to the rows
    // the LEDs at the end of SIGNALS (0.14.3): brightness levels 0..20 (0.14.0), then their own night
    menu_rotate(&m, 4, &ctx);
    assert(menu_selected(&m) == MI_EXACT);                         // 0.14.7: "ровно" before the LEDs
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_LED_BRIGHTNESS);
    ctx.value[MI_LED_BRIGHTNESS] = 4;
    r = menu_press(&m, &ctx);
    assert(r.kind == MENU_R_PREVIEW && r.value == 4);
    r = menu_rotate(&m, 30, &ctx);
    assert(r.value == 20);
    r = menu_rotate(&m, -30, &ctx);
    assert(r.value == 0);
    assert(menu_press(&m, &ctx).kind == MENU_R_COMMIT);
    menu_rotate(&m, 2, &ctx);
    assert(menu_selected(&m) == MI_LED_NIGHT_FROM);
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_LED_NIGHT_TO);
    menu_back(&m);
    // Voice commands (0.15.0): an action row after SIGNALS
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_VCMD && menu_info(MI_VCMD)->kind == MK_ACTION);

    // Sound (0.9.1 "Bluetooth", 0.9.9 routes first, 1.2.0 all the volumes first): twelve rows
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_BT);
    {
        menu_item_t sr[MENU_MAX_ROWS];
        static const menu_item_t want[12] = {MI_VOLUME, MI_CHIME_VOLUME, MI_ALARM_VOLUME, MI_ALARM_RAMP, MI_BT_VOLUME,
            MI_BT_R_MUSIC, MI_BT_R_CHIME, MI_BT_R_ALARM, MI_BT_R_TIMER, MI_BT_SPEAKER, MI_BT_CONNECT, MI_BT_FORGET};
        assert(menu_children(MI_BT, sr, MENU_MAX_ROWS) == 12);
        for (unsigned i = 0; i < 12; ++i) assert(sr[i] == want[i]);
        // the signal volume left "Сигналы"; nothing is listed twice anywhere
        menu_item_t sg[MENU_MAX_ROWS];
        unsigned ns = menu_children(MI_SIGNALS, sg, MENU_MAX_ROWS);
        for (unsigned i = 0; i < ns; ++i) assert(sg[i] != MI_CHIME_VOLUME);
        assert(menu_info(MI_VOLUME)->kind == MK_RANGE && menu_info(MI_VOLUME)->max == 50);
        assert(menu_info(MI_ALARM_VOLUME)->kind == MK_RANGE && menu_info(MI_ALARM_VOLUME)->max == 20);
        assert(menu_info(MI_ALARM_RAMP)->kind == MK_CHOICE && menu_info(MI_ALARM_RAMP)->max == 1);
    }
    menu_press(&m, &ctx);
    assert(menu_selected(&m) == MI_VOLUME);
    ctx.value[MI_VOLUME] = 15;                                    // 30 %: a range is clamped at both ends
    r = menu_press(&m, &ctx);
    assert(r.kind == MENU_R_PREVIEW && r.value == 15);
    r = menu_rotate(&m, 100, &ctx);
    assert(r.item == MI_VOLUME && r.value == 50);
    r = menu_rotate(&m, -100, &ctx);
    assert(r.value == 0);
    assert(menu_press(&m, &ctx).kind == MENU_R_COMMIT);
    menu_rotate(&m, 3, &ctx);
    assert(menu_selected(&m) == MI_ALARM_RAMP);
    ctx.value[MI_ALARM_RAMP] = 1;
    menu_press(&m, &ctx);
    r = menu_rotate(&m, 1, &ctx);
    assert(r.item == MI_ALARM_RAMP && r.value == 0);
    menu_back(&m);
    // routes are two-way choices, the speaker list is an action
    menu_rotate(&m, 2, &ctx);
    assert(menu_selected(&m) == MI_BT_R_MUSIC);
    ctx.value[MI_BT_R_MUSIC] = 1;
    menu_press(&m, &ctx);
    r = menu_rotate(&m, 1, &ctx);
    assert(r.item == MI_BT_R_MUSIC && r.value == 0);
    menu_back(&m);
    menu_rotate(&m, 4, &ctx);
    assert(menu_selected(&m) == MI_BT_SPEAKER && menu_press(&m, &ctx).kind == MENU_R_ACTION);
    menu_rotate(&m, -4, &ctx);
    menu_rotate(&m, -6, &ctx);                                   // wraps to the last row
    assert(menu_selected(&m) == MI_BT_FORGET);
    menu_back(&m);

    // information page scrolls within its lines
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_NETWORK);
    menu_press(&m, &ctx);                                        // 0.10.0: a submenu, the state page second
    assert(menu_selected(&m) == MI_NET_SELECT && menu_press(&m, &ctx).kind == MENU_R_ACTION);
    menu_rotate(&m, 1, &ctx);
    assert(menu_selected(&m) == MI_NET_INFO);
    menu_press(&m, &ctx);
    assert(m.mode == MENU_INFO);
    ctx.info_lines = 6;
    menu_rotate(&m, 5, &ctx);
    assert(m.scroll == 2);
    menu_rotate(&m, -9, &ctx);
    assert(m.scroll == 0);
    menu_back(&m);
    assert(m.mode == MENU_LIST);
    menu_back(&m);
    assert(menu_selected(&m) == MI_NETWORK && menu_leave(&m).kind == MENU_R_EXIT);
    return 0;
}
