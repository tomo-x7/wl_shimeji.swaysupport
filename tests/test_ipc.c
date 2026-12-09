/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ipc.h"

#include <assert.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void header(unsigned char *data, uint32_t length, uint32_t type)
{
    memcpy(data, "i3-ipc", 6);
    memcpy(data + 6, &length, sizeof(length));
    memcpy(data + 10, &type, sizeof(type));
}

int main(void)
{
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sockets) == 0);
    struct ipc_connection connection = { .fd = sockets[0] };
    unsigned char message[IPC_HEADER_SIZE + 2];
    header(message, 2, IPC_GET_TREE);
    memcpy(message + IPC_HEADER_SIZE, "{}", 2);

    size_t budget = 64;
    assert(ipc_receive(&connection, &budget) == 0);
    assert(write(sockets[1], message, 5) == 5);
    assert(ipc_receive(&connection, &budget) == 0);
    assert(connection.header_read == 5);
    assert(write(sockets[1], message + 5, IPC_HEADER_SIZE - 4) == IPC_HEADER_SIZE - 4);
    assert(ipc_receive(&connection, &budget) == 0);
    assert(connection.payload_read == 1);
    assert(write(sockets[1], "}", 1) == 1);
    assert(ipc_receive(&connection, &budget) == 1);
    assert(connection.type == IPC_GET_TREE && !strcmp(connection.payload, "{}"));
    ipc_consume(&connection);

    assert(ipc_queue(&connection, IPC_SUBSCRIBE, "[]"));
    assert(!ipc_queue(&connection, IPC_GET_TREE, NULL));
    assert(ipc_flush(&connection) == 1);
    assert(read(sockets[1], message, sizeof(message)) == (ssize_t)sizeof(message));
    unsigned char expected[IPC_HEADER_SIZE];
    header(expected, 2, IPC_SUBSCRIBE);
    assert(!memcmp(message, expected, sizeof(expected)));
    assert(!memcmp(message + IPC_HEADER_SIZE, "[]", 2));

    header(message, IPC_MAX_PAYLOAD + 1, IPC_GET_TREE);
    assert(write(sockets[1], message, IPC_HEADER_SIZE) == IPC_HEADER_SIZE);
    assert(ipc_receive(&connection, &budget) == -1 && errno == EMSGSIZE);
    assert(!connection.payload);
    ipc_consume(&connection);

    header(message, 0, IPC_GET_TREE);
    message[0] = 'x';
    assert(write(sockets[1], message, IPC_HEADER_SIZE) == IPC_HEADER_SIZE);
    assert(ipc_receive(&connection, &budget) == -1 && errno == EPROTO);
    ipc_consume(&connection);

    close(sockets[1]);
    assert(ipc_check(&connection) == -1);
    assert(ipc_receive(&connection, &budget) == -1);
    assert(ipc_queue(&connection, IPC_GET_TREE, NULL));
    assert(ipc_flush(&connection) == -1);
    ipc_close(&connection);
}
