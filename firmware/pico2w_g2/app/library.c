#include "library.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lib_clear(library_t *l) { l->used = 0; l->ncoll = l->ntrack = 0; l->truncated = false; }

static int pool_add(library_t *l, const char *s) {
    size_t n = strlen(s) + 1u;
    if (l->used + n > LIB_POOL_BYTES) { l->truncated = true; return -1; }
    memcpy(l->pool + l->used, s, n);
    l->used += (uint32_t)n;
    return (int)(l->used - n);
}

int lib_add_collection(library_t *l, const char *name) {
    if (l->ncoll >= LIB_MAX_COLLECTIONS) { l->truncated = true; return -1; }
    int off = pool_add(l, name);
    if (off < 0) return -1;
    l->coll[l->ncoll] = (lib_collection_t){(uint32_t)off, 0, 0};
    return (int)l->ncoll++;
}

bool lib_add_track(library_t *l, unsigned coll, const char *file) {
    if (coll >= l->ncoll || l->ntrack >= LIB_MAX_TRACKS) { l->truncated = true; return false; }
    int off = pool_add(l, file);
    if (off < 0) return false;
    l->track[l->ntrack++] = (lib_track_t){(uint32_t)off, (uint16_t)coll};
    return true;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int lib_name_cmp(const char *a, const char *b) {
    while (*a && *b) {
        if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {          // numbers by value
            while (*a == '0' && a[1] >= '0' && a[1] <= '9') ++a;
            while (*b == '0' && b[1] >= '0' && b[1] <= '9') ++b;
            size_t na = 0, nb = 0;
            while (a[na] >= '0' && a[na] <= '9') ++na;
            while (b[nb] >= '0' && b[nb] <= '9') ++nb;
            if (na != nb) return na < nb ? -1 : 1;
            int c = strncmp(a, b, na);
            if (c) return c;
            a += na; b += nb;
            continue;
        }
        int ca = lower((unsigned char)*a), cb = lower((unsigned char)*b);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++a; ++b;
    }
    return *a ? 1 : *b ? -1 : 0;
}

bool lib_is_audio(const char *f) {
    if (!f || f[0] == '.') return false;                                   // hidden, macOS "._name"
    const char *dot = strrchr(f, '.');
    if (!dot || dot == f) return false;
    char ext[5] = {0};
    for (int i = 0; i < 4 && dot[i + 1]; ++i) ext[i] = (char)lower((unsigned char)dot[i + 1]);
    return (!strcmp(ext, "mp3") || !strcmp(ext, "wav")) && strlen(dot) == 4;
}

static const library_t *sort_lib;
static int coll_rank[LIB_MAX_COLLECTIONS];
static int cmp_coll(const void *x, const void *y) {
    const lib_collection_t *a = x, *b = y;
    return lib_name_cmp(sort_lib->pool + a->name, sort_lib->pool + b->name);
}
static int cmp_track(const void *x, const void *y) {
    const lib_track_t *a = x, *b = y;
    if (a->coll != b->coll) return coll_rank[a->coll] - coll_rank[b->coll];
    return lib_name_cmp(sort_lib->pool + a->name, sort_lib->pool + b->name);
}

void lib_finish(library_t *l) {
    sort_lib = l;
    // sort the collections, remember where each old index went
    lib_collection_t old[LIB_MAX_COLLECTIONS];
    memcpy(old, l->coll, l->ncoll * sizeof old[0]);
    qsort(l->coll, l->ncoll, sizeof l->coll[0], cmp_coll);
    for (unsigned i = 0; i < l->ncoll; ++i)
        for (unsigned j = 0; j < l->ncoll; ++j)
            if (old[i].name == l->coll[j].name) coll_rank[i] = (int)j;
    qsort(l->track, l->ntrack, sizeof l->track[0], cmp_track);
    for (unsigned c = 0; c < l->ncoll; ++c) { l->coll[c].first = 0; l->coll[c].count = 0; }
    for (unsigned t = 0; t < l->ntrack; ++t) {
        unsigned c = (unsigned)coll_rank[l->track[t].coll];
        l->track[t].coll = (uint16_t)c;
        if (!l->coll[c].count) l->coll[c].first = (uint16_t)t;
        ++l->coll[c].count;
    }
}

const char *lib_coll_name(const library_t *l, unsigned c) { return c < l->ncoll ? l->pool + l->coll[c].name : ""; }
const char *lib_track_file(const library_t *l, unsigned t) { return t < l->ntrack ? l->pool + l->track[t].name : ""; }
unsigned lib_track_coll(const library_t *l, unsigned t) { return t < l->ntrack ? l->track[t].coll : 0; }

void lib_track_title(const library_t *l, unsigned t, char *out, unsigned size) {
    snprintf(out, size, "%s", lib_track_file(l, t));
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
}

void lib_track_path(const library_t *l, unsigned t, char *out, unsigned size) {
    snprintf(out, size, LIB_ROOT "/%s/%s", lib_coll_name(l, lib_track_coll(l, t)), lib_track_file(l, t));
}

static uint32_t fnv(uint32_t h, const char *s) {
    for (; *s; ++s) { h ^= (unsigned char)*s; h *= 16777619u; }
    return h;
}
uint32_t lib_track_id(const library_t *l, unsigned t) {
    uint32_t h = fnv(2166136261u, lib_coll_name(l, lib_track_coll(l, t)));
    h = fnv(h ^ '/', lib_track_file(l, t));
    return h ? h : 1u;
}
int lib_find_id(const library_t *l, uint32_t id) {
    for (unsigned t = 0; id && t < l->ntrack; ++t) if (lib_track_id(l, t) == id) return (int)t;
    return -1;
}
uint32_t lib_coll_id(const library_t *l, unsigned c) { uint32_t h = fnv(2166136261u, lib_coll_name(l, c)); return h ? h : 1u; }
int lib_find_coll_id(const library_t *l, uint32_t id) {
    for (unsigned c = 0; id && c < l->ncoll; ++c) if (lib_coll_id(l, c) == id) return (int)c;
    return -1;
}

void lib_range(const library_t *l, int coll, unsigned *first, unsigned *count) {
    if (coll >= 0 && (unsigned)coll < l->ncoll) { *first = l->coll[coll].first; *count = l->coll[coll].count; }
    else { *first = 0; *count = l->ntrack; }
}

// ---- Play order ---------------------------------------------------------------------------------
static uint32_t rnd(lib_play_t *p) { p->rnd = p->rnd * 1664525u + 1013904223u; return p->rnd >> 8; }

void lib_play_init(lib_play_t *p, unsigned count, lib_mode_t mode, uint32_t seed) {
    memset(p, 0, sizeof *p);
    p->count = count; p->mode = mode; p->rnd = seed | 1u;
    if (mode == LIB_SHUFFLE && count) p->pos = rnd(p) % count;
}

static bool recent(const lib_play_t *p, unsigned pos, unsigned window) {
    for (unsigned i = 0; i < p->history_len && i < window; ++i)
        if (p->history[p->history_len - 1 - i] == pos) return true;
    return false;
}

unsigned lib_play_next(lib_play_t *p, bool automatic) {
    if (!p->count) return 0;
    if (automatic && p->mode == LIB_REPEAT_ONE) return p->pos;
    if (p->history_len == LIB_HISTORY) { memmove(p->history, p->history + 1, (LIB_HISTORY - 1) * sizeof p->history[0]); --p->history_len; }
    p->history[p->history_len++] = (uint16_t)p->pos;
    if (p->mode == LIB_SHUFFLE && p->count > 1) {
        unsigned window = p->count / 2 < 8 ? p->count / 2 : 8, next;
        int tries = 0;
        do next = rnd(p) % p->count; while ((next == p->pos || recent(p, next, window)) && ++tries < 50);
        p->pos = next;
    } else p->pos = (p->pos + 1) % p->count;
    return p->pos;
}

unsigned lib_play_previous(lib_play_t *p) {
    if (!p->count) return 0;
    if (p->mode == LIB_SHUFFLE && p->history_len) p->pos = p->history[--p->history_len];
    else p->pos = (p->pos + p->count - 1) % p->count;
    return p->pos;
}

void lib_play_cycle_mode(lib_play_t *p) { p->mode = (lib_mode_t)((p->mode + 1) % 3); }
