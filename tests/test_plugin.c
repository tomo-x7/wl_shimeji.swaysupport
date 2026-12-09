/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ipc.h"
#include <plugins.h>

#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <sys/socket.h>
#include <time.h>

int wl_shimeji_plugin_init(plugin_t *, set_cursor_pos_func, set_active_ie_func, window_moved_hint_func);
int wl_shimeji_plugin_tick(plugin_t *);
void wl_shimeji_plugin_deinit(plugin_t *);

static struct ipc_connection peers[2] = { { .fd = -1 }, { .fd = -1 } };
static unsigned connections, notifications;
static uint64_t time_ms = 100;
static bool active;
static int32_t width;

int __wrap_ipc_open(struct ipc_connection *connection, const char *path)
{
    if (!path) {
        errno = EINVAL;
        return -1;
    }
    unsigned peer = connections++ % 2;
    int pair[2];
    assert(peers[peer].fd == -1);
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair) == 0);
    connection->fd = pair[0];
    peers[peer].fd = pair[1];
    return 0;
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *value)
{
    assert(clock == CLOCK_MONOTONIC);
    value->tv_sec = time_ms / 1000;
    value->tv_nsec = (time_ms % 1000) * 1000000;
    return 0;
}

int __wrap_plugin_init(plugin_t *self, const char *name, const char *version,
                       const char *author, const char *description, int64_t api)
{
    assert(self && name && version && author && description);
    assert(api == version_to_i64("0.0.2"));
    return 0;
}

static void notify(bool enabled, int32_t x, int32_t y, int32_t w, int32_t h)
{
    assert((enabled && x == -500 && y == 30 && h == 250) ||
           (!enabled && x == 0 && y == 0 && w == 0 && h == 0));
    active = enabled;
    width = w;
    ++notifications;
}

static void expect_message(struct ipc_connection *peer, uint32_t type, const char *payload)
{
    size_t budget = 1024;
    assert(ipc_receive(peer, &budget) == 1);
    assert(peer->type == type && !strcmp(peer->payload, payload));
    ipc_consume(peer);
}

static void send_message(struct ipc_connection *peer, uint32_t type, const char *payload)
{
    char header[IPC_HEADER_SIZE] = "i3-ipc";
    uint32_t length = strlen(payload);
    memcpy(header + 6, &length, sizeof(length));
    memcpy(header + 10, &type, sizeof(type));
    assert(write(peer->fd, header, sizeof(header)) == (ssize_t)sizeof(header));
    assert(write(peer->fd, payload, length) == length);
}

#define TICK() assert(wl_shimeji_plugin_tick(self) == 0)
#define VIEW(width) "{\"type\":\"root\",\"nodes\":[{\"type\":\"con\",\"id\":1," \
    "\"shell\":\"xdg_shell\",\"focused\":true,\"visible\":true," \
    "\"rect\":{\"x\":-500,\"y\":30,\"width\":" #width ",\"height\":250}}]}"

static void start_session(plugin_t *self)
{
    TICK();
    expect_message(&peers[1], IPC_SUBSCRIBE, "[\"window\",\"workspace\",\"output\",\"shutdown\"]");
    send_message(&peers[1], IPC_SUBSCRIBE, "{\"success\":true}");
    TICK();
    expect_message(&peers[0], IPC_GET_TREE, "");
}

int main(void)
{
    void *library = dlopen("./build/libswaysupport.so", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        fprintf(stderr, "%s\n", dlerror());
    assert(library);
    assert(dlsym(library, "wl_shimeji_plugin_init"));
    assert(dlsym(library, "wl_shimeji_plugin_tick"));
    assert(dlsym(library, "wl_shimeji_plugin_deinit"));
    assert(!dlsym(library, "wl_shimeji_plugin_move"));
    dlclose(library);

    /* The mocked registration callback treats the opaque handle as a token. */
    max_align_t token;
    plugin_t *self = (void *)&token;
    assert(unsetenv("SWAYSOCK") == 0);
    assert(wl_shimeji_plugin_init(self, NULL, notify, NULL) == -1);
    assert(setenv("SWAYSOCK", "mock", 1) == 0);
    assert(wl_shimeji_plugin_init(self, NULL, notify, NULL) == 0);

    start_session(self);
    send_message(&peers[0], IPC_GET_TREE, VIEW(300));
    TICK();
    assert(notifications == 1 && active && width == 300);

    send_message(&peers[1], IPC_EVENT_WINDOW, "{}");
    TICK();
    expect_message(&peers[0], IPC_GET_TREE, "");
    send_message(&peers[0], IPC_GET_TREE, VIEW(330));
    TICK();
    assert(notifications == 2 && active && width == 330);

    time_ms += 200;
    TICK();
    expect_message(&peers[0], IPC_GET_TREE, "");
    time_ms += 500;
    TICK();
    assert(notifications == 3 && !active);
    ipc_close(&peers[0]);
    ipc_close(&peers[1]);

    time_ms += 999;
    TICK();
    assert(connections == 2);
    time_ms += 1;
    start_session(self);
    send_message(&peers[0], IPC_GET_TREE, VIEW(300));
    TICK();
    assert(connections == 4 && notifications == 4 && active);

    ipc_close(&peers[1]);
    TICK();
    assert(notifications == 5 && !active);
    ipc_close(&peers[0]);
    wl_shimeji_plugin_deinit(self);
}
