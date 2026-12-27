#include "receiver.h"
#include <math.h>
#include <string.h>
#include <winsock2.h>

enum { HEADER_BYTES = 20, PORT = 17620 };
static SOCKET connection = INVALID_SOCKET;
static int winsock_ready, retry_ticks;
static unsigned char packet[HEADER_BYTES + (MAX_CHANNELS + 1) * MAX_POINTS * 4];
static size_t received, wanted = HEADER_BYTES;

static uint32_t word(size_t offset) {
    const unsigned char *p = packet + offset;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static float sample(size_t offset) {
    uint32_t bits = word(offset);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void disconnect(void) {
    if (connection != INVALID_SOCKET) closesocket(connection);
    connection = INVALID_SOCKET;
    received = 0;
    wanted = HEADER_BYTES;
    retry_ticks = 10;
}

int receiver_start(void) {
    WSADATA info;
    winsock_ready = WSAStartup(MAKEWORD(2, 2), &info) == 0;
    retry_ticks = 0;
    return winsock_ready;
}

static void dial(void) {
    struct sockaddr_in destination = {0};
    u_long nonblocking = 1;
    connection = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (connection == INVALID_SOCKET) return;
    if (ioctlsocket(connection, FIONBIO, &nonblocking) != 0) {
        disconnect();
        return;
    }
    destination.sin_family = AF_INET;
    destination.sin_port = htons(PORT);
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(connection, (const struct sockaddr *)&destination, sizeof(destination)) == SOCKET_ERROR &&
        WSAGetLastError() != WSAEWOULDBLOCK) disconnect();
}

static int unpack(ScanFrame *frame) {
    const uint32_t points = word(12);
    const uint32_t channels = word(8);
    size_t offset = HEADER_BYTES;
    for (uint32_t i = 0; i < points; ++i, offset += 4) {
        double value = sample(offset);
        if (!isfinite(value) || (i && value <= frame->x[i-1])) return 0;
        frame->x[i] = value;
    }
    for (uint32_t ch = 0; ch < channels; ++ch) {
        for (uint32_t i = 0; i < points; ++i, offset += 4) {
            double value = sample(offset);
            if (!isfinite(value)) return 0;
            frame->y[ch][i] = value;
        }
    }
    frame->points = points;
    frame->channels = channels;
    frame->sequence = word(4);
    frame->interval_us = word(16);
    return 1;
}

int receiver_poll(ScanFrame *frame) {
    if (!winsock_ready) return 0;
    if (connection == INVALID_SOCKET) {
        if (retry_ticks > 0) --retry_ticks;
        else dial();
        return 0;
    }
    for (int read = 0; read < 16; ++read) {
        int count = recv(connection, (char *)packet + received, (int)(wanted-received), 0);
        if (count <= 0) {
            if (count == 0 || WSAGetLastError() != WSAEWOULDBLOCK) disconnect();
            return 0;
        }
        received += (size_t)count;
        if (received < wanted) continue;
        if (wanted == HEADER_BYTES) {
            const uint32_t channels = word(8);
            const uint32_t points = word(12);
            if (memcmp(packet, "LXY1", 4) || channels < 1 || channels > MAX_CHANNELS ||
                points < 2 || points > MAX_POINTS || !word(16)) {
                disconnect();
                return 0;
            }
            wanted = HEADER_BYTES + (channels + 1) * points * 4;
        } else {
            int valid = unpack(frame);
            received = 0;
            wanted = HEADER_BYTES;
            return valid;
        }
    }
    return 0;
}

void receiver_stop(void) {
    disconnect();
    if (winsock_ready) WSACleanup();
    winsock_ready = 0;
}
