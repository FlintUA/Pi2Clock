// Music library (app/library.c): sorting, ids, ranges and play order.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "library.h"

static library_t lib;

int main(void) {
    assert(lib_name_cmp("2.mp3", "10.mp3") < 0 && lib_name_cmp("010.mp3", "9.mp3") > 0);
    assert(lib_name_cmp("abc", "ABD") < 0 && lib_name_cmp("Track", "track") == 0 && lib_name_cmp("a", "ab") < 0);
    assert(lib_is_audio("000.mp3") && lib_is_audio("Song NAME.MP3") && lib_is_audio("x.wav"));
    assert(!lib_is_audio("._000.mp3") && !lib_is_audio(".hidden.mp3") && !lib_is_audio("cover.jpg") &&
           !lib_is_audio("mp3") && !lib_is_audio("a.mp34"));

    lib_clear(&lib);
    int disco = lib_add_collection(&lib, "disco"), blues = lib_add_collection(&lib, "Blues");
    int ru = lib_add_collection(&lib, "ru_music");
    assert(disco == 0 && blues == 1 && ru == 2);
    assert(lib_add_track(&lib, 0, "10 - Last.mp3") && lib_add_track(&lib, 0, "2 - Second.mp3"));
    assert(lib_add_track(&lib, 1, "000.mp3"));
    assert(lib_add_track(&lib, 2, "Песня.mp3") && lib_add_track(&lib, 2, "001.wav"));
    lib_finish(&lib);
    assert(!strcmp(lib_coll_name(&lib, 0), "Blues") && !strcmp(lib_coll_name(&lib, 1), "disco"));
    assert(lib.coll[0].first == 0 && lib.coll[0].count == 1);
    assert(lib.coll[1].first == 1 && lib.coll[1].count == 2);
    assert(!strcmp(lib_track_file(&lib, 1), "2 - Second.mp3") && !strcmp(lib_track_file(&lib, 2), "10 - Last.mp3"));
    assert(!strcmp(lib_track_file(&lib, 3), "001.wav") && lib_track_coll(&lib, 4) == 2);
    char s[96];
    lib_track_title(&lib, 4, s, sizeof s);
    assert(!strcmp(s, "Песня"));
    lib_track_path(&lib, 2, s, sizeof s);
    assert(!strcmp(s, "PI2CLOCK/music/collections/disco/10 - Last.mp3"));
    unsigned first, count;
    lib_range(&lib, 1, &first, &count);
    assert(first == 1 && count == 2);
    lib_range(&lib, -1, &first, &count);
    assert(first == 0 && count == 5);

    // ids survive new files
    uint32_t id = lib_track_id(&lib, 2), cid = lib_coll_id(&lib, 1);
    assert(id && lib_find_id(&lib, id) == 2 && lib_find_coll_id(&lib, cid) == 1);
    lib_clear(&lib);
    lib_add_collection(&lib, "disco");
    lib_add_collection(&lib, "Abba");
    lib_add_track(&lib, 1, "x.mp3");
    lib_add_track(&lib, 0, "1 - First.mp3");
    lib_add_track(&lib, 0, "10 - Last.mp3");
    lib_finish(&lib);
    assert(lib_find_id(&lib, id) == 2 && lib_find_coll_id(&lib, cid) == 1 && lib_find_id(&lib, 12345u) == -1);

    // limits
    lib_clear(&lib);
    for (unsigned i = 0; i < LIB_MAX_COLLECTIONS; ++i) { char n[8]; snprintf(n, sizeof n, "c%u", i); assert(lib_add_collection(&lib, n) >= 0); }
    assert(lib_add_collection(&lib, "one too many") == -1 && lib.truncated);

    // play order
    lib_play_t p;
    lib_play_init(&p, 5, LIB_ORDER, 1);
    assert(p.pos == 0 && lib_play_next(&p, true) == 1 && lib_play_previous(&p) == 0 && lib_play_previous(&p) == 4);
    p.mode = LIB_REPEAT_ONE;
    assert(lib_play_next(&p, true) == 4 && lib_play_next(&p, false) == 0);   // automatic repeats, "next" moves on
    lib_play_init(&p, 20, LIB_SHUFFLE, 7);
    unsigned seen[20] = {0}, prev = p.pos, a = p.pos;
    for (int i = 0; i < 200; ++i) {
        unsigned n = lib_play_next(&p, true);
        assert(n < 20 && n != prev);
        ++seen[n]; prev = n;
    }
    for (int i = 0; i < 20; ++i) assert(seen[i] > 0);                         // every track comes
    lib_play_init(&p, 20, LIB_SHUFFLE, 9);
    a = p.pos;
    unsigned b = lib_play_next(&p, false);
    lib_play_next(&p, false);
    assert(lib_play_previous(&p) == b && lib_play_previous(&p) == a);       // back through the history
    lib_play_init(&p, 1, LIB_SHUFFLE, 3);
    assert(lib_play_next(&p, true) == 0);
    lib_play_cycle_mode(&p);
    assert(p.mode == LIB_REPEAT_ONE);
    return 0;
}
