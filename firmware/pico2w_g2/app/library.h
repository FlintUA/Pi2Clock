#pragma once
#include <stdbool.h>
#include <stdint.h>

// Music library of the G2 card (0.7.0, scheme approved 2026-12-01): PI2CLOCK/music/collections/<name>/
// with MP3 and WAV files under any (long, UTF-8) names. The firmware scans the folders at start and on
// request; no catalog file is needed. Collections are sorted by name, tracks by name within their
// collection ("2" before "10"). A track is identified by a hash of "collection/file", which does not
// change when other files are added (alarms keep it). Pure logic, host-tested (tests/library_test.c).
#define LIB_MAX_COLLECTIONS 48u
#define LIB_MAX_TRACKS 1500u
#define LIB_POOL_BYTES 98304u
#define LIB_ROOT "PI2CLOCK/music/collections"

typedef struct { uint32_t name; uint16_t first, count; } lib_collection_t;   // name: offset in the pool
typedef struct { uint32_t name; uint16_t coll; } lib_track_t;
typedef struct {
    char pool[LIB_POOL_BYTES];
    uint32_t used;
    lib_collection_t coll[LIB_MAX_COLLECTIONS];
    lib_track_t track[LIB_MAX_TRACKS];
    unsigned ncoll, ntrack;
    bool truncated;               // more than fits: the rest is left out (logged)
} library_t;

void lib_clear(library_t *l);
int lib_add_collection(library_t *l, const char *name);          // index, or -1 when full
bool lib_add_track(library_t *l, unsigned coll, const char *file);
void lib_finish(library_t *l);                                   // sort; tracks grouped by collection
bool lib_is_audio(const char *file);                             // .mp3 / .wav, not hidden ("._x", ".x")
int lib_name_cmp(const char *a, const char *b);                  // case-insensitive (ASCII), numbers by value

const char *lib_coll_name(const library_t *l, unsigned c);
const char *lib_track_file(const library_t *l, unsigned t);
unsigned lib_track_coll(const library_t *l, unsigned t);
// File name without the extension, for the screen.
void lib_track_title(const library_t *l, unsigned t, char *out, unsigned size);
void lib_track_path(const library_t *l, unsigned t, char *out, unsigned size);
uint32_t lib_track_id(const library_t *l, unsigned t);           // never 0
int lib_find_id(const library_t *l, uint32_t id);                // track index, or -1
uint32_t lib_coll_id(const library_t *l, unsigned c);
int lib_find_coll_id(const library_t *l, uint32_t id);

// A play list is a range of tracks: one collection, or everything (coll = -1).
void lib_range(const library_t *l, int coll, unsigned *first, unsigned *count);

// Order within a range of `count` tracks: in order, shuffle (no repeat of the last few) or repeat one.
typedef enum { LIB_ORDER, LIB_SHUFFLE, LIB_REPEAT_ONE } lib_mode_t;
#define LIB_HISTORY 32u
typedef struct {
    unsigned count, pos;
    lib_mode_t mode;
    uint16_t history[LIB_HISTORY];        // positions played before (shuffle: previous goes back)
    unsigned history_len;
    uint32_t rnd;
} lib_play_t;
void lib_play_init(lib_play_t *p, unsigned count, lib_mode_t mode, uint32_t seed);
unsigned lib_play_next(lib_play_t *p, bool automatic);           // the end of a track or "next"
unsigned lib_play_previous(lib_play_t *p);
void lib_play_cycle_mode(lib_play_t *p);
