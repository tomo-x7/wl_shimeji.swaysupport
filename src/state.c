/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"

void state_update(window_state_t *current, window_state_t next, set_active_ie_func notify)
{
    if (current->active && (!next.active || current->id != next.id)) {
        notify(false, 0, 0, 0, 0);
        *current = (window_state_t){0};
    }

    if (next.active &&
        (!current->active || current->x != next.x || current->y != next.y ||
         current->width != next.width || current->height != next.height)) {
        notify(true, next.x, next.y, next.width, next.height);
        *current = next;
    }
}
