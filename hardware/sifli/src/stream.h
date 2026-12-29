// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "engine.h"
#include <string.h>

// Single core. The IRQ owns one side of each transfer. The worker calls
// take_input / submit_output with local interrupts masked, never during DSP.
// KEY2 is sampled once per 160-frame block. Require 20 ms stable on each
// edge. A key held through startup cannot trigger until first released.
struct home_key { unsigned stable, armed; };
static inline int home_event(struct home_key *key, int pressed) {
    if (!!pressed != !!key->armed) {
        key->stable = 0;
        return 0;
    }
    if (++key->stable < 6) return 0;
    key->stable = 0;
    key->armed = !key->armed;
    return !!pressed;
}

struct stream_stats {
    uint32_t rx, tx, rx_replaced, bad_size, tx_empty, tx_replaced;
    uint32_t rendered, worst_cycles, late, ready;
};

struct stream {
    struct stream_stats stats;
    int16_t input[VOCO_BLOCK];
    int16_t output[2][VOCO_BLOCK];
    uint32_t stamp;
    unsigned pending, next, queued;
};

// One wakeup per pending input, even if the worker is preempted for a whole block.
static inline int receive_input(struct stream *s, const void *data, unsigned bytes, uint32_t now) {
    if (!data || bytes != sizeof(s->input)) {
        ++s->stats.bad_size;
        return 0;
    }
    ++s->stats.rx;
    memcpy(s->input, data, bytes);
    s->stamp = now;
    if (s->pending) {
        ++s->stats.rx_replaced;
        return 0;
    }
    s->pending = 1;
    return 1;
}

static inline uint32_t take_input(struct stream *s, int16_t *dst) {
    memcpy(dst, s->input, sizeof(s->input));
    s->pending = 0;
    return s->stamp;
}

static inline void submit_output(struct stream *s, const int16_t *src,
                                 uint32_t cycles, uint32_t budget) {
    if (s->queued == 2) {
        ++s->stats.tx_replaced;
        s->next ^= 1;
        --s->queued;
    }
    memcpy(s->output[s->next ^ s->queued], src, sizeof(s->input));
    ++s->queued;
    ++s->stats.rendered;
    if (cycles > s->stats.worst_cycles) s->stats.worst_cycles = cycles;
    if (budget && cycles >= budget) ++s->stats.late;
}

static inline void fill_output(struct stream *s, void *dst) {
    ++s->stats.tx;
    if (!s->queued) {
        if (s->stats.ready) ++s->stats.tx_empty;
        memset(dst, 0, sizeof(s->input));
        return;
    }
    memcpy(dst, s->output[s->next], sizeof(s->input));
    s->next ^= 1;
    --s->queued;
}
