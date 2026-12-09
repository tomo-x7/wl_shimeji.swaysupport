/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"
#include <assert.h>

static window_state_t calls[8];
static unsigned count;

static void notify(bool active, int32_t x, int32_t y, int32_t width, int32_t height)
{
    assert(count < sizeof(calls) / sizeof(calls[0]));
    calls[count++] = (window_state_t){ .active = active, .x = x, .y = y,
                                     .width = width, .height = height };
}

int main(void)
{
    window_state_t current = {0};
    window_state_t next = { .active = true, .id = 3, .x = -100, .width = 300, .height = 200 };
    state_update(&current, (window_state_t){0}, notify);
    assert(count == 0);
    state_update(&current, next, notify);
    state_update(&current, next, notify);
    assert(count == 1 && calls[0].active && calls[0].x == -100);

    next.width = 400;
    state_update(&current, next, notify);
    assert(count == 2 && calls[1].active && calls[1].width == 400);

    next.id++;
    state_update(&current, next, notify);
    assert(count == 4 && !calls[2].active && calls[2].width == 0 && calls[3].active);

    state_update(&current, (window_state_t){0}, notify);
    state_update(&current, (window_state_t){0}, notify);
    assert(count == 5 && !calls[4].active && !current.active);
}
