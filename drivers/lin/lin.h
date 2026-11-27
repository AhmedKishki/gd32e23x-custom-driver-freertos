#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "product.h"

/* product.h must select exactly one LIN node mode. This is a build-time
 * property: a responder build has no poll schedule, while a commander build
 * additionally exposes discovery and polling operations. */
#if defined(LIN_COMMANDER) && defined(LIN_RESPONDER)
#error "LIN_COMMANDER and LIN_RESPONDER are mutually exclusive"
#elif !defined(LIN_COMMANDER) && !defined(LIN_RESPONDER)
#error "product.h must define LIN_COMMANDER or LIN_RESPONDER"
#endif

#define LIN_SYNC_BYTE                  0x55U
#define LIN_COMMAND_DISCOVER           0x03U
#define LIN_COMMAND_POLL               0x80U

#define LIN_PACKET_SIZE                4U
#define LIN_HEADER_SIZE                LIN_PACKET_SIZE
#define LIN_PAYLOAD_SIZE               3U
#define LIN_FRAME_SIZE                 8U

#define LIN_AVAILABLE_TIMEOUT_MS       1000U

#if defined(LIN_COMMANDER)
#define LIN_MAX_ID_COUNT               16U
#define LIN_POLL_WINDOW_MS             100U
#define LIN_BREAK_DELAY_MS             1U  // needed for compatibilty with some slave devices
#define LIN_DISCOVERY_START_DELAY_MS   200U
#define LIN_DISCOVERY_ID_DELAY_MS      5U
#endif

/* The driver is the bus state machine: IDLE, POLLING (a header is on the
 * bus), RX (the header licenses a reply; the node listens) and TX (the node
 * replies). Its interrupts make the transitions and set these bits on the
 * registered task:
 *
 * LIN_NOTIFY_HEADER  a header is complete: answer it with lin_reply() if
 *                    there is data for its ID, or do nothing and listen
 * LIN_NOTIFY_FRAME   another node's frame is complete; the node's own reply
 *                    is never reported */
#define LIN_NOTIFY_HEADER              (1UL << 0)
#define LIN_NOTIFY_FRAME               (1UL << 1)


#if defined(LIN_COMMANDER)
void lin_init(uint8_t type);
#else
void lin_init(void);
#endif

void lin_register_task(TaskHandle_t task);

bool lin_check_available(void);
/* True when no LIN break has been detected for at least timeout_ms. Before
 * the first break, elapsed time is measured from lin_init(). */
bool lin_break_timed_out(uint32_t timeout_ms);

bool lin_get_header(uint8_t header[LIN_HEADER_SIZE]);
bool lin_get_data(uint8_t data[LIN_PAYLOAD_SIZE]);

/* Sends the reply the last header licensed. False, and nothing sent, unless
 * that header is still waiting for its reply. */
bool lin_reply(const uint8_t data[LIN_PAYLOAD_SIZE]);

#if defined(LIN_COMMANDER)
/* Registers an ID in the poll schedule. All IDs are polled once inside
 * LIN_POLL_WINDOW_MS, which is divided equally among them. */
void lin_add_id(uint8_t id);

/* Starts the schedule once the bus is powered: discovery begins
 * LIN_DISCOVERY_START_DELAY_MS later, then polling. Needs a registered ID. */
void lin_start(void);

/* Sends the header that is due, if any, and returns the ticks until the next
 * one: portMAX_DELAY before lin_start(). Never waits longer than the break. */
TickType_t lin_poll(void);
#endif
