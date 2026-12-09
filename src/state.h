/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SWAYSUPPORT_STATE_H
#define SWAYSUPPORT_STATE_H

#include <plugins.h>

typedef struct {
    int64_t id;
    int32_t x, y, width, height;
    bool active;
} window_state_t;

void state_update(window_state_t *current, window_state_t next, set_active_ie_func notify);

#endif
