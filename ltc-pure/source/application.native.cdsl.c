#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include "lv_cdsl_api.h"
#include "lv_native_vi_api.h"
#include "ltc2500_native.generated.h"

#define COMMAND_QUEUE "ltc2500.native.commands"
#define PACKET_QUEUE "ltc2500.native.packets"
#define COMMAND_CAPACITY 16
#define PACKET_CAPACITY 4096
#define IO_TIMEOUT_MS 50
#define PACKET_BYTES 1472
#define SAMPLES_PER_PACKET 366
#define SAMPLE_BYTES (SAMPLES_PER_PACKET * 4)
#define CAPTURE_PACKETS ((60000000 + SAMPLES_PER_PACKET - 1) / SAMPLES_PER_PACKET)
#define VIEW_SAMPLES 4096

// Positive commands carry the local port to open.
enum { STOP = -2, CLOSE = -3, SHUTDOWN = -4, CAPTURE_DONE = -5, SAVE_CSV = -6,
       CAPTURE_READY = -7, SHOW_WINDOW = -8, CAPTURE_FAILED = -9, START = -100 };
enum { DATA, RESET, PUBLISH, EXIT, CSV, WINDOW };
enum { IDLE, WAIT_FOR_BUFFER, STOP_BEFORE_START, SET_DURATION, BEGIN_CAPTURE, STOP_CAPTURE };

typedef struct {
    int32_t kind;
    uint32_t length;
    uint32_t target;
    uint8_t bytes[PACKET_BYTES + 1];
} Packet;

static uint32_t read_word(const uint8_t *bytes, int offset, int stride) {
    return (uint32_t)bytes[offset] * 16777216u
         + (uint32_t)bytes[offset + stride] * 65536u
         + (uint32_t)bytes[offset + 2 * stride] * 256u
         + (uint32_t)bytes[offset + 3 * stride];
}

static double volts(uint32_t word) {
    double code = (double)word;
    if (word >= 0x80000000u) code -= 4294967296.0;
    return code * (4.096 / 2147483648.0);
}

static void send_command(int32_t command) {
    int32_t error = 0;
    uint32_t queue = lv_queue_obtain(COMMAND_QUEUE, 0, COMMAND_CAPACITY, &error);
    lv_queue_enqueue(queue, &command, IO_TIMEOUT_MS, &error);
    lv_queue_release(queue, &error);
}

static void on_open(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.openUdp.value = 0;
    double port = ltc2500_native_ui.udpPort.value;
    if (port >= 1.0 && port <= 65535.0) send_command((int32_t)port);
}

static void on_port(LV_Context *ctx, const LV_NumberEvent *event) {
    (void)ctx;
    double port = event->value;
    if (!(port >= 1.0 && port <= 65535.0)) port = 1234.0;
    ltc2500_native_ui.udpPort.value = (int32_t)port;
}

static void on_close(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.closeUdp.value = 0;
    send_command(CLOSE);
}

static void on_start(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.startCap.value = 0;
    int32_t index = (int32_t)ltc2500_native_ui.capTime.currentIndex;
    if (index >= 0 && index < 5) send_command(START - index);
}

static void on_duration(LV_Context *ctx, const LV_IndexEvent *event) {
    (void)ctx;
    (void)event;
}

static void on_stop(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.stopCap.value = 0;
    send_command(STOP);
}

static void on_csv(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.saveCsv.value = 0;
    send_command(SAVE_CSV);
}

static void on_png_path(LV_Context *ctx, const LV_TextEvent *event) {
    (void)ctx;
    (void)event;
}

static void on_png(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.savePng.value = 0;
    const char *path = ltc2500_native_ui.pngPath.text;
    if (strlen(path) != 0) {
        ltc2500_native_ui.pngError.value = __builtin_lv_graph_export_png(lv_id(ltc2500_native_ui.wave), path);
    }
}

static void on_window(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    if (!event->value) return;
    ltc2500_native_ui.showWindow.value = 0;
    send_command(SHOW_WINDOW);
}

void receive_packets(void) {
    int32_t command_error = 0;
    int32_t packet_error = 0;
    uint32_t commands = lv_queue_obtain(COMMAND_QUEUE, 0, COMMAND_CAPACITY, &command_error);
    uint32_t packets = lv_queue_obtain(PACKET_QUEUE, 0, PACKET_CAPACITY, &packet_error);
    int running = command_error == 0 && packet_error == 0;
    ltc2500_native_ui.ready.value = running;

    Packet packet = {0};
    while (running) {
        int32_t command = 0;
        int32_t wait_error = 0;
        int command_ready = lv_queue_dequeue(commands, &command, IO_TIMEOUT_MS, &wait_error);
        if (command_ready && wait_error == 0) {
            if (command == SHUTDOWN) running = 0;
            if (command == SAVE_CSV || command == SHOW_WINDOW) {
                int32_t save_error = 0;
                packet.kind = command == SAVE_CSV ? CSV : WINDOW;
                lv_queue_enqueue(packets, &packet, IO_TIMEOUT_MS, &save_error);
            }
            if (command > 0) {
                int32_t open_error = 0;
                uint32_t session = lv_udp_open((uint16_t)command, &open_error);
                ltc2500_native_ui.udpError.value = open_error;
                if (open_error == 0) {
                    ltc2500_native_ui.udpOn.value = 1;
                    int32_t end = 0;
                    int32_t close_after_stop = 0;
                    int32_t phase = IDLE;
                    int32_t sent = 0;
                    uint32_t phase_start = 0;
                    uint32_t capture_start = 0;
                    uint32_t seconds = 1;
                    int active = 0;
                    uint32_t durations[] = {1, 2, 5, 10, 60};
                    uint8_t command_bytes[4] = {0};
                    while (end == 0) {
                        uint32_t now = lv_tick_ms();
                        int32_t next = 0;
                        int32_t poll_error = 0;
                        int pending = lv_queue_dequeue(commands, &next, 0, &poll_error);
                        if (pending && poll_error == 0) {
                            if ((next == SAVE_CSV || next == SHOW_WINDOW) && !active && phase == IDLE) {
                                int32_t save_error = 0;
                                packet.kind = next == SAVE_CSV ? CSV : WINDOW;
                                lv_queue_enqueue(packets, &packet, IO_TIMEOUT_MS, &save_error);
                            }
                            if (next == CAPTURE_READY && phase == WAIT_FOR_BUFFER) {
                                phase = STOP_BEFORE_START;
                                phase_start = now;
                                sent = 0;
                            }
                            if (next == CAPTURE_FAILED && phase == WAIT_FOR_BUFFER) phase = IDLE;
                            if (next == CAPTURE_DONE) {
                                active = 0;
                                ltc2500_native_ui.capturing.value = 0;
                            }
                            if (next <= START && next > START - 5 && !active && phase == IDLE) {
                                seconds = durations[START - next];
                                int32_t reset_error = 0;
                                packet.kind = RESET;
                                packet.target = seconds * 1000000u;
                                lv_queue_enqueue(packets, &packet, -1, &reset_error);
                                if (reset_error == 0) {
                                    phase = WAIT_FOR_BUFFER;
                                    phase_start = now;
                                    sent = 0;
                                }
                            }
                            if (next == STOP || next == CLOSE || next == SHUTDOWN) {
                                if (active || phase != IDLE) {
                                    int32_t publish_error = 0;
                                    packet.kind = PUBLISH;
                                    lv_queue_enqueue(packets, &packet, -1, &publish_error);
                                    ltc2500_native_ui.capturing.value = publish_error != 0;
                                    active = 0;
                                    phase = STOP_CAPTURE;
                                    phase_start = now;
                                    sent = 0;
                                    if (next != STOP) close_after_stop = next;
                                } else if (next != STOP) {
                                    end = next;
                                }
                            }
                        }
                        uint32_t elapsed = now - phase_start;
                        if (phase != IDLE && sent == 8 && elapsed >= 180) {
                            if (phase == STOP_BEFORE_START) phase = SET_DURATION;
                            else if (phase == SET_DURATION) phase = BEGIN_CAPTURE;
                            else {
                                if (phase == STOP_CAPTURE) end = close_after_stop;
                                phase = IDLE;
                            }
                            phase_start = now;
                            elapsed = 0;
                            sent = 0;
                        }
                        if (phase >= STOP_BEFORE_START && sent < 8 && elapsed >= (uint32_t)sent * 20u) {
                            uint8_t code = phase == BEGIN_CAPTURE ? 'A' : 'B';
                            command_bytes[0] = code;
                            command_bytes[1] = code;
                            command_bytes[2] = code;
                            command_bytes[3] = code;
                            if (phase == SET_DURATION) {
                                command_bytes[0] = 'T';
                                command_bytes[1] = '0';
                                command_bytes[2] = seconds == 60 ? '6' : (seconds == 10 ? '1' : '0');
                                command_bytes[3] = seconds >= 10 ? '0' : (uint8_t)('0' + seconds);
                            }
                            int32_t write_error = 0;
                            lv_udp_write(session, ltc2500_native_ui.fpgaIp.text,
                                         (uint16_t)ltc2500_native_ui.fpgaPort.value,
                                         command_bytes, sizeof(command_bytes), &write_error);
                            ltc2500_native_ui.udpError.value = write_error;
                            if (phase == BEGIN_CAPTURE && sent == 0 && write_error == 0) {
                                active = 1;
                                capture_start = now;
                                ltc2500_native_ui.capturing.value = 1;
                            }
                            sent += 1;
                        }
                        if (active && now - capture_start >= (seconds + 5u) * 1000u) {
                            int32_t timeout_error = 0;
                            packet.kind = PUBLISH;
                            lv_queue_enqueue(packets, &packet, -1, &timeout_error);
                            ltc2500_native_ui.capturing.value = timeout_error != 0;
                            active = 0;
                            phase = STOP_CAPTURE;
                            phase_start = now;
                            sent = 0;
                        }
                        if (end == 0) {
                            int32_t read_error = 0;
                            packet.kind = DATA;
                            packet.length = lv_udp_read(session, packet.bytes, sizeof(packet.bytes),
                                                        phase != IDLE ? 5 : IO_TIMEOUT_MS, &read_error);
                            if (active && read_error == 0) {
                                int32_t enqueue_error = 0;
                                lv_queue_enqueue(packets, &packet, IO_TIMEOUT_MS, &enqueue_error);
                            }
                        }
                    }
                    // Depend on the final loop state before closing the socket.
                    if (end != 0) {
                        int32_t close_error = 0;
                        lv_udp_close(session, &close_error);
                        ltc2500_native_ui.udpOn.value = close_error != 0;
                        ltc2500_native_ui.udpError.value = close_error;
                    }
                    if (end == SHUTDOWN) running = 0;
                }
            }
        }
    }

    if (!running && packet_error == 0) {
        int32_t exit_error = 0;
        packet.kind = EXIT;
        lv_queue_enqueue(packets, &packet, -1, &exit_error);
        lv_queue_release(packets, &exit_error);
    }
    if (!running && command_error == 0) {
        int32_t release_error = 0;
        lv_queue_release(commands, &release_error);
    }
}

// The index stores (file offset + 1) in the upper bits and the packet's
// byte order in the low bit. A zero entry marks a missing packet.
LV_NO_SUBVI static uint32_t load_packet(uint32_t archive, uint32_t entry,
                                       uint8_t *buffer, uint32_t count, int32_t *error) {
    lv_file_seek(archive, (entry >> 1) - 1u, error);
    return lv_file_read(archive, buffer, count * 4u, error);
}

static int32_t export_csv(uint32_t archive, const uint32_t *index,
                          uint32_t highest, uint32_t target) {
    int32_t error = 0;
    int32_t result = 0;
    const char *path = ltc2500_native_ui.csvPath.text;
    if (!highest || !strlen(path)) return -2;
    uint32_t csv = lv_file_open(path, LV_FILE_REPLACE, &error);
    result = error;
    if (error == 0) {
        char header[] = "\xef\xbb\xbf采样序号,时间(秒),ADC原始码,电压(伏)\r\n";
        lv_file_write(csv, header, sizeof(header) - 1, &error);
        char chunk[32768] = {0};
        uint8_t packet[SAMPLE_BYTES] = {0};
        uint32_t used = 0;
        uint32_t number = 0;
        int32_t archive_error = 0;
        for (uint32_t base = 0; base < highest && error == 0 && archive_error == 0;
             base += SAMPLES_PER_PACKET) {
            uint32_t entry = index[number];
            number += 1;
            if (entry) {
                uint32_t count = target - base;
                if (count > SAMPLES_PER_PACKET) count = SAMPLES_PER_PACKET;
                load_packet(archive, entry, packet, count, &archive_error);
                if (archive_error == 0) {
                    int start = (entry & 1u) ? 3 : 0;
                    int stride = (entry & 1u) ? -1 : 1;
                    for (uint32_t i = 0; i < count && error == 0; ++i) {
                        uint32_t word = read_word(packet, i * 4 + start, stride);
                        double code = (double)word;
                        if (word >= 0x80000000u) code -= 4294967296.0;
                        used += snprintf(chunk + used, 80, "%u,%.6f,%d,%.9f\r\n",
                                         base + i, (base + i) / 1000000.0, (int32_t)code,
                                         code * (4.096 / 2147483648.0));
                        if (used > sizeof(chunk) - 80) {
                            lv_file_write(csv, chunk, used, &error);
                            used = 0;
                        }
                    }
                }
            }
        }
        if (used && error == 0 && archive_error == 0) lv_file_write(csv, chunk, used, &error);
        lv_file_close(csv, &error);
        result = archive_error ? archive_error : error;
    }
    return result;
}

static void plot_capture(uint32_t archive, const uint32_t *index, uint32_t highest,
                         uint32_t target, int window) {
    double trace[VIEW_SAMPLES] = {0};
    uint8_t packet[SAMPLE_BYTES] = {0};
    uint32_t count = highest;
    if (count > VIEW_SAMPLES) count = VIEW_SAMPLES;
    uint32_t first = highest - count;
    if (window) {
        double position = 1000.0 * ltc2500_native_ui.windowStart.value;
        if (position >= 0.0 && position < (double)highest) first = (uint32_t)position;
        if (count > highest - first) count = highest - first;
    }
    int32_t error = 0;
    uint32_t offset = 0;
    while (offset < count && error == 0) {
        uint32_t i = first + offset;
        uint32_t number = (uint32_t)floor(i / 366.0);
        uint32_t base = number * SAMPLES_PER_PACKET;
        uint32_t begin = i - base;
        uint32_t available = target - base;
        if (available > SAMPLES_PER_PACKET) available = SAMPLES_PER_PACKET;
        uint32_t n = available - begin;
        if (n > count - offset) n = count - offset;
        uint32_t entry = index[number];
        if (entry) load_packet(archive, entry, packet, available, &error);
        int start = (entry & 1u) ? 3 : 0;
        int stride = (entry & 1u) ? -1 : 1;
        for (uint32_t point = 0; point < n; ++point) {
            double value = __builtin_nan("");
            if (entry && !error) value = volts(read_word(packet, (begin + point) * 4 + start, stride));
            trace[offset + point] = value;
        }
        offset += n;
    }
    if (error == 0) {
        lv_graph_replace_time(0, lv_id(ltc2500_native_ui.wave), first / 1000000.0,
                              0.000001, 1, count, trace);
    } else {
        ltc2500_native_ui.archiveError.value = error;
    }
}

void decode_packets(void) {
    int32_t obtain_error = 0;
    uint32_t queue = lv_queue_obtain(PACKET_QUEUE, 0, PACKET_CAPACITY, &obtain_error);
    int running = obtain_error == 0;
    int reset_pending = 0;
    Packet packet = {0};
    while (running) {
        if (!reset_pending) {
            int32_t wait_error = 0;
            int pending = lv_queue_dequeue(queue, &packet, IO_TIMEOUT_MS, &wait_error);
            if (pending && wait_error == 0) {
                if (packet.kind == EXIT) running = 0;
                if (packet.kind == RESET) reset_pending = 1;
            }
        }
        if (reset_pending && running) {
            reset_pending = 0;
            const char *path = ltc2500_native_ui.archivePath.text;
            if (strlen(path) == 0) {
                ltc2500_native_ui.archiveError.value = -2;
                send_command(CAPTURE_FAILED);
            } else {
                int32_t open_error = 0;
                uint32_t archive = lv_file_open(path, LV_FILE_REPLACE_READ_WRITE, &open_error);
                ltc2500_native_ui.archiveError.value = open_error;
                if (open_error != 0) {
                    send_command(CAPTURE_FAILED);
                } else {
                    uint32_t index[CAPTURE_PACKETS] = {0};
                    uint32_t target = packet.target;
                    uint32_t expected = (uint32_t)floor((target + SAMPLES_PER_PACKET - 1u) / 366.0);
                    uint32_t archive_offset = 0;
                    uint32_t valid = 0;
                    uint32_t rejected = 0;
                    uint32_t duplicates = 0;
                    uint32_t samples = 0;
                    uint32_t highest = 0;
                    double sequence = -1.0;
                    double voltage = 0.0;
                    int complete = 0;
                    int capturing = 1;
                    int unpublished = 0;
                    lv_graph_clear(0, lv_id(ltc2500_native_ui.wave));
                    ltc2500_native_ui.validPackets.value = 0;
                    ltc2500_native_ui.badPackets.value = 0;
                    ltc2500_native_ui.duplicates.value = 0;
                    ltc2500_native_ui.sampleCount.value = 0;
                    ltc2500_native_ui.missing.value = expected;
                    ltc2500_native_ui.complete.value = 0;
                    send_command(CAPTURE_READY);

                    while (running && !reset_pending) {
                        int32_t read_error = 0;
                        int pending = lv_queue_dequeue(queue, &packet, IO_TIMEOUT_MS, &read_error);
                        if (pending && read_error == 0) {
                            int plot = 0;
                            if (packet.kind == DATA && capturing) {
                                uint32_t magic = read_word(packet.bytes, 0, 1);
                                if (packet.length != PACKET_BYTES ||
                                    (magic != 0xaabbccddu && magic != 0xddccbbaau)) {
                                    rejected += 1;
                                } else {
                                    int start = magic == 0xaabbccddu ? 0 : 3;
                                    int stride = magic == 0xaabbccddu ? 1 : -1;
                                    uint32_t number = read_word(packet.bytes, 4 + start, stride);
                                    if (number >= expected) {
                                        rejected += 1;
                                    } else if (index[number]) {
                                        duplicates += 1;
                                    } else {
                                        uint32_t base = number * SAMPLES_PER_PACKET;
                                        uint32_t keep = target - base;
                                        if (keep > SAMPLES_PER_PACKET) keep = SAMPLES_PER_PACKET;
                                        int32_t write_error = 0;
                                        lv_file_write(archive, packet.bytes + 8, keep * 4u, &write_error);
                                        if (write_error == 0) {
                                            index[number] = (archive_offset + 1u) * 2u + (start != 0);
                                            archive_offset += keep * 4u;
                                            valid += 1;
                                            samples += keep;
                                            if (highest < base + keep) highest = base + keep;
                                            sequence = number;
                                            voltage = volts(read_word(packet.bytes, 8 + 4 * (keep - 1) + start, stride));
                                            if (valid == expected) {
                                                complete = 1;
                                                capturing = 0;
                                                plot = 1;
                                                send_command(CAPTURE_DONE);
                                            }
                                        } else {
                                            ltc2500_native_ui.archiveError.value = write_error;
                                            capturing = 0;
                                            send_command(STOP);
                                        }
                                    }
                                }
                                unpublished += 1;
                            }
                            if (packet.kind == PUBLISH) {
                                capturing = 0;
                                plot = 1;
                            }
                            if (packet.kind == CSV && !capturing) {
                                ltc2500_native_ui.csvError.value = export_csv(archive, index, highest, target);
                            }
                            if (packet.kind == WINDOW && !capturing) plot = 1;
                            if (highest && plot) plot_capture(archive, index, highest, target, packet.kind == WINDOW);
                            if (packet.kind != DATA || unpublished >= 64 || complete) {
                                ltc2500_native_ui.validPackets.value = valid;
                                ltc2500_native_ui.badPackets.value = rejected;
                                ltc2500_native_ui.duplicates.value = duplicates;
                                ltc2500_native_ui.sampleCount.value = samples;
                                ltc2500_native_ui.lastSequence.value = sequence;
                                ltc2500_native_ui.lastVoltage.value = voltage;
                                ltc2500_native_ui.missing.value = expected - valid;
                                ltc2500_native_ui.complete.value = complete;
                                unpublished = 0;
                            }
                            if (packet.kind == RESET) reset_pending = 1;
                            if (packet.kind == EXIT) running = 0;
                        }
                    }
                    if (reset_pending || !running) {
                        int32_t close_error = 0;
                        lv_file_close(archive, &close_error);
                        if (close_error) ltc2500_native_ui.archiveError.value = close_error;
                    }
                }
            }
        }
    }
    if (!running && obtain_error == 0) {
        int32_t release_error = 0;
        lv_queue_release(queue, &release_error);
    }
}

void app_init(LV_Context *ctx) {
    (void)ctx;
    lv_spawn_loop(receive_packets);
    lv_spawn_loop(decode_packets);
}

void app_shutdown(LV_Context *ctx) {
    (void)ctx;
    send_command(SHUTDOWN);
}

void dsl_main(void) {
    register_signal_handler(ltc2500_native_ui.capTime.value_changed, on_duration);
    register_signal_handler(ltc2500_native_ui.udpPort.value_changed, on_port);
    register_signal_handler(ltc2500_native_ui.openUdp.value_changed, on_open);
    register_signal_handler(ltc2500_native_ui.closeUdp.value_changed, on_close);
    register_signal_handler(ltc2500_native_ui.startCap.value_changed, on_start);
    register_signal_handler(ltc2500_native_ui.stopCap.value_changed, on_stop);
    register_signal_handler(ltc2500_native_ui.saveCsv.value_changed, on_csv);
    register_signal_handler(ltc2500_native_ui.savePng.value_changed, on_png);
    register_signal_handler(ltc2500_native_ui.pngPath.value_changed, on_png_path);
    register_signal_handler(ltc2500_native_ui.showWindow.value_changed, on_window);
}
