/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SWAYSUPPORT_TREE_H
#define SWAYSUPPORT_TREE_H

#include <stddef.h>
#include "state.h"

bool tree_read(const char *data, size_t length, window_state_t *state);
bool subscription_accepted(const char *data, size_t length);

#endif
