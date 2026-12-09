/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ipc.h"

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static const char magic[] = "i3-ipc";
enum { length_offset = sizeof(magic) - 1, type_offset = length_offset + 4 };

int ipc_open(struct ipc_connection *connection, const char *path)
{
    struct sockaddr_un address = { .sun_family = AF_UNIX };
    if (!path || !*path || strlen(path) >= sizeof(address.sun_path)) {
        errno = EINVAL;
        return -1;
    }
    strcpy(address.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    /* Linux AF_UNIX returns EAGAIN when the listener backlog is full. */
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    connection->fd = fd;
    return 0;
}

void ipc_consume(struct ipc_connection *connection)
{
    free(connection->payload);
    connection->payload = NULL;
    connection->header_read = 0;
    connection->payload_read = 0;
    connection->length = 0;
}

void ipc_close(struct ipc_connection *connection)
{
    if (connection->fd >= 0)
        close(connection->fd);
    ipc_consume(connection);
    *connection = (struct ipc_connection){ .fd = -1 };
}

bool ipc_queue(struct ipc_connection *connection, uint32_t type, const char *payload)
{
    size_t size = payload ? strlen(payload) : 0;
    if (connection->outgoing_size || size > sizeof(connection->outgoing) - IPC_HEADER_SIZE)
        return false;

    uint32_t length = size;
    memcpy(connection->outgoing, magic, length_offset);
    memcpy(connection->outgoing + length_offset, &length, sizeof(length));
    memcpy(connection->outgoing + type_offset, &type, sizeof(type));
    if (size)
        memcpy(connection->outgoing + IPC_HEADER_SIZE, payload, size);
    connection->outgoing_size = IPC_HEADER_SIZE + size;
    return true;
}

static bool retryable(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

int ipc_flush(struct ipc_connection *connection)
{
    if (connection->outgoing_size == 0)
        return 1;

    struct iovec bytes = {
        .iov_base = connection->outgoing + connection->sent,
        .iov_len = connection->outgoing_size - connection->sent
    };
    struct msghdr message = { .msg_iov = &bytes, .msg_iovlen = 1 };
    ssize_t written = sendmsg(connection->fd, &message, MSG_NOSIGNAL);
    if (written < 0)
        return retryable() ? 0 : -1;
    if (written == 0) {
        errno = EPIPE;
        return -1;
    }
    connection->sent += written;
    if (connection->sent < connection->outgoing_size)
        return 0;
    connection->sent = 0;
    connection->outgoing_size = 0;
    return 1;
}

static int receive_bytes(int fd, void *buffer, size_t length, size_t *offset, size_t *budget)
{
    /* Bound syscall count as well as bytes when the peer writes tiny chunks. */
    for (unsigned i = 0; i < 16 && *offset < length && *budget; ++i) {
        size_t remaining = length - *offset;
        if (remaining > *budget)
            remaining = *budget;
        ssize_t count = recv(fd, (char *)buffer + *offset, remaining, 0);
        if (count < 0)
            return retryable() ? 0 : -1;
        if (count == 0) {
            errno = ECONNRESET;
            return -1;
        }
        *budget -= count;
        *offset += count;
    }
    return *offset == length;
}

int ipc_receive(struct ipc_connection *connection, size_t *budget)
{
    int status = receive_bytes(connection->fd, connection->header, IPC_HEADER_SIZE,
                               &connection->header_read, budget);
    if (status <= 0)
        return status;

    if (!connection->payload) {
        if (memcmp(connection->header, magic, length_offset) != 0) {
            errno = EPROTO;
            return -1;
        }
        memcpy(&connection->length, connection->header + length_offset, sizeof(uint32_t));
        memcpy(&connection->type, connection->header + type_offset, sizeof(uint32_t));
        if (connection->length > IPC_MAX_PAYLOAD) {
            errno = EMSGSIZE;
            return -1;
        }
        connection->payload = malloc(connection->length + 1);
        if (!connection->payload)
            return -1;
        connection->payload[connection->length] = '\0';
    }

    return receive_bytes(connection->fd, connection->payload, connection->length,
                         &connection->payload_read, budget);
}

int ipc_check(struct ipc_connection *connection)
{
    struct pollfd descriptor = { .fd = connection->fd, .events = POLLIN };
    int status = poll(&descriptor, 1, 0);
    if (status < 0)
        return errno == EINTR ? 0 : -1;
    if (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        errno = ECONNRESET;
        return -1;
    }
    return (descriptor.revents & POLLIN) != 0;
}
