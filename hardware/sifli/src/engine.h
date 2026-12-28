// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>

enum { VOCO_RATE = 48000, VOCO_BLOCK = 160, VOCO_CAPACITY = 1600000 };
struct voco_status {
    uint32_t picks, heads, vowels, slot, hz, input_peak, input_clips, output_peak;
    uint32_t demo, demo_vowels;
};

enum voco_command { VOCO_RUN, VOCO_HOME, VOCO_DEMO, VOCO_STOP };

#ifdef __cplusplus
extern "C" {
#endif
// Called once with a dedicated samples array of VOCO_CAPACITY floats.
int voco_init(float *samples);
void voco_process(const int16_t *input, int16_t *output, enum voco_command command,
                  struct voco_status *status);
#ifdef __cplusplus
}
#endif
