/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SWAYSUPPORT_IPC_H
#define SWAYSUPPORT_IPC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IPC_HEADER_SIZE 14
#define IPC_MAX_PAYLOAD (4u * 1024 * 1024)

#define IPC_SUBSCRIBE 2u
#define IPC_GET_TREE 4u
#define IPC_EVENT_WORKSPACE UINT32_C(0x80000000)
#define IPC_EVENT_OUTPUT UINT32_C(0x80000001)
#define IPC_EVENT_WINDOW UINT32_C(0x80000003)
#define IPC_EVENT_SHUTDOWN UINT32_C(0x80000006)

struct ipc_connection {
    int fd;
    unsigned char outgoing[IPC_HEADER_SIZE + 64];
    size_t sent, outgoing_size;
    unsigned char header[IPC_HEADER_SIZE];
    size_t header_read, payload_read;
    uint32_t type, length;
    char *payload;
};

int ipc_open(struct ipc_connection *connection, const char *path);
void ipc_close(struct ipc_connection *connection);
bool ipc_queue(struct ipc_connection *connection, uint32_t type, const char *payload);
/* Return -1 on error, 0 while pending, or 1 on completion. */
int ipc_flush(struct ipc_connection *connection);
int ipc_receive(struct ipc_connection *connection, size_t *budget);
int ipc_check(struct ipc_connection *connection);
void ipc_consume(struct ipc_connection *connection);

#endif
