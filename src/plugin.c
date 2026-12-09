/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ipc.h"
#include "tree.h"

#include <errno.h>
#include <time.h>

enum {
    poll_interval_ms = 200,
    reply_timeout_ms = 500,
    retry_initial_ms = 1000,
    retry_max_ms = 30000,
    tick_read_budget = 512 * 1024,
    event_limit = 16
};

#define EXPORT __attribute__((visibility("default")))

/* ABI 0.0.2 has no user-data slot. wl_shimeji loads one instance of this library. */
static struct {
    plugin_t *owner;
    set_active_ie_func notify;
    struct ipc_connection request, events;
    window_state_t current;
    uint64_t retry_at, poll_at, query_deadline, event_deadline;
    unsigned retry_delay;
    bool subscribed, dirty, online;
} plugin = { .request.fd = -1, .events.fd = -1 };

static uint64_t now_ms(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static void disconnect(void)
{
    ipc_close(&plugin.request);
    ipc_close(&plugin.events);
    plugin.subscribed = false;
    plugin.query_deadline = 0;
    plugin.event_deadline = 0;
}

static int connect_sway(uint64_t now)
{
    const char *path = getenv("SWAYSOCK");
    if (ipc_open(&plugin.request, path) < 0 || ipc_open(&plugin.events, path) < 0)
        return -1;

    ipc_queue(&plugin.events, IPC_SUBSCRIBE, "[\"window\",\"workspace\",\"output\",\"shutdown\"]");
    plugin.event_deadline = now + reply_timeout_ms;
    plugin.dirty = true;
    return 0;
}

static void retry_later(uint64_t now, int error)
{
    if (plugin.online || plugin.retry_delay == retry_initial_ms)
        WARN("[swaysupport] Sway IPC unavailable: %s", strerror(error));
    plugin.online = false;
    disconnect();
    state_update(&plugin.current, (window_state_t){0}, plugin.notify);
    plugin.retry_at = now + plugin.retry_delay;
    plugin.retry_delay *= 2;
    if (plugin.retry_delay > retry_max_ms)
        plugin.retry_delay = retry_max_ms;
}

static int process_events(uint64_t now)
{
    if (plugin.event_deadline && now >= plugin.event_deadline) {
        errno = ETIMEDOUT;
        return -1;
    }
    int status = ipc_flush(&plugin.events);
    if (status <= 0)
        return status;

    size_t budget = tick_read_budget;
    for (unsigned i = 0; i < event_limit && budget; ++i) {
        status = ipc_receive(&plugin.events, &budget);
        if (status < 0)
            return -1;
        if (status == 0) {
            if (plugin.events.header_read && !plugin.event_deadline)
                plugin.event_deadline = now + reply_timeout_ms;
            return 0;
        }

        uint32_t type = plugin.events.type;
        if (!plugin.subscribed) {
            if (type != IPC_SUBSCRIBE ||
                !subscription_accepted(plugin.events.payload, plugin.events.length)) {
                errno = EPROTO;
                return -1;
            }
            plugin.subscribed = true;
        } else if (type == IPC_EVENT_SHUTDOWN) {
            errno = ECONNRESET;
            return -1;
        } else if (type == IPC_EVENT_WINDOW || type == IPC_EVENT_WORKSPACE ||
                   type == IPC_EVENT_OUTPUT) {
            plugin.dirty = true;
        }
        ipc_consume(&plugin.events);
        plugin.event_deadline = 0;
    }
    return 0;
}

static int update_window(uint64_t now)
{
    int ready = ipc_check(&plugin.request);
    if (ready < 0)
        return -1;
    if (!plugin.query_deadline) {
        if (ready) {
            errno = EPROTO;
            return -1;
        }
        if (!plugin.subscribed || (!plugin.dirty && now < plugin.poll_at))
            return 0;
        ipc_queue(&plugin.request, IPC_GET_TREE, NULL);
        plugin.query_deadline = now + reply_timeout_ms;
        plugin.poll_at = now + poll_interval_ms;
        plugin.dirty = false;
    }

    if (now >= plugin.query_deadline) {
        errno = ETIMEDOUT;
        return -1;
    }
    int status = ipc_flush(&plugin.request);
    if (status <= 0)
        return status;

    size_t budget = tick_read_budget;
    status = ipc_receive(&plugin.request, &budget);
    if (status <= 0)
        return status;

    window_state_t next;
    if (plugin.request.type != IPC_GET_TREE ||
        !tree_read(plugin.request.payload, plugin.request.length, &next)) {
        errno = EPROTO;
        return -1;
    }
    ipc_consume(&plugin.request);
    plugin.query_deadline = 0;
    if (!plugin.online)
        INFO("[swaysupport] Sway IPC connected");
    plugin.online = true;
    plugin.retry_delay = retry_initial_ms;
    state_update(&plugin.current, next, plugin.notify);
    return 0;
}

EXPORT int wl_shimeji_plugin_init(plugin_t *self, set_cursor_pos_func cursor_cb,
                                  set_active_ie_func ie_cb, window_moved_hint_func moved_cb)
{
    (void)cursor_cb;
    (void)moved_cb;
    if (!self || !ie_cb || plugin.owner)
        return -1;
    const int64_t api = version_to_i64("0.0.2");
    if (api != version_to_i64(WL_SHIMEJI_PLUGIN_TARGET_VERSION))
        return -1;

    if (connect_sway(now_ms()) < 0) {
        disconnect();
        return -1;
    }
    if (plugin_init(self, "wl_shimeji.swaysupport", "0.1.0",
                    "wl_shimeji.swaysupport contributors", "Sway window interactions", api) != 0) {
        disconnect();
        return -1;
    }

    plugin.owner = self;
    plugin.notify = ie_cb;
    plugin.retry_delay = retry_initial_ms;
    return 0;
}

EXPORT int wl_shimeji_plugin_tick(plugin_t *self)
{
    if (!self || self != plugin.owner)
        return -1;
    uint64_t now = now_ms();
    if (plugin.request.fd < 0) {
        if (now < plugin.retry_at)
            return 0;
        if (connect_sway(now) < 0) {
            retry_later(now, errno);
            return 0;
        }
    }

    if (ipc_check(&plugin.events) < 0 || process_events(now) < 0 || update_window(now) < 0)
        retry_later(now, errno);
    return 0;
}

EXPORT void wl_shimeji_plugin_deinit(plugin_t *self)
{
    if (!self || self != plugin.owner)
        return;
    disconnect();
    state_update(&plugin.current, (window_state_t){0}, plugin.notify);
    plugin.owner = NULL;
    plugin.notify = NULL;
    plugin.online = false;
}
