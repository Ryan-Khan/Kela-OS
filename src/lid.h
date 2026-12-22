#pragma once
#include <stdint.h>
typedef struct { int open_level, candidate, closed; uint32_t since; } lid_t;
static inline lid_t lid_start(int open_level) {
    return (lid_t){open_level,0,0,0};
}
static inline int lid_update(lid_t *lid, int level, uint32_t now) {
    int next = level != lid->open_level;
    if (next != lid->candidate) {
        lid->candidate = next;
        lid->since = now;
    } else if (now - lid->since >= 140u) lid->closed = next;
    return lid->closed;
}

typedef struct { uint32_t lit_at; int dark; } cover_timer_t;
static inline void cover_light(cover_timer_t *t, uint32_t now) {
    t->lit_at = now;
    t->dark = 0;
}
static inline int cover_expire(cover_timer_t *t, uint32_t now) {
    if (t->dark || now-t->lit_at < 2800u) return 0;
    t->dark = 1;
    return 1;
}
