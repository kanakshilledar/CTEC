/*
 * USB serial command interface (ASCII, one command per line, LF-terminated,
 * max 128 bytes). Based on the command list in CTEC protocol v1.0 draft.
 *
 * Replies start with OK or ERR. Every period: DATA:, DOOR:, CTRL: lines.
 * See README.md for the full command list.
 */
#ifndef CTEC_PROTOCOL_H
#define CTEC_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#define PROTO_LINE_MAX 128

/* Shared with main.c */
extern bool     g_stream_on;
extern uint32_t g_stream_period_ms;
extern uint32_t g_time_scale;      /* simulation speed-up, 1 on hardware */

/* Read whatever is waiting on USB (non-blocking) and run complete lines. */
void protocol_poll(void);

/* Print one DATA line. t_s = (simulated) time since boot in seconds. */
void protocol_print_data(float t_s);

#endif
