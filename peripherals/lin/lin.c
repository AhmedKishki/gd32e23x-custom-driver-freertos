#include "lin.h"

#include <stddef.h>

#include "FreeRTOS.h"
#include "gd32e23x_dma.h"
#include "gd32e23x_rcu.h"
#include "gd32e23x_syscfg.h"
#include "gd32e23x_usart.h"
#include "gpio.h"
#include "task.h"

#if !defined(LIN_GPIO_PORT) || !defined(LIN_TX_PIN) || !defined(LIN_RX_PIN) \
    || !defined(LIN_TX_AF) || !defined(LIN_RX_AF) \
    || !defined(LIN_USART_IRQ_PRIORITY) || !defined(LIN_DMA_IRQ_PRIORITY)
#error "lin requires LIN_GPIO_PORT, LIN_TX_PIN, LIN_RX_PIN, LIN_TX_AF, LIN_RX_AF, LIN_USART_IRQ_PRIORITY and LIN_DMA_IRQ_PRIORITY in product.h"
#endif

_Static_assert(LIN_TX_PIN != LIN_RX_PIN,
               "LIN_TX_PIN and LIN_RX_PIN must be different pins");

/* Driver behaviour shared within a selected LIN node mode. product.h
 * supplies LIN_COMMANDER or LIN_RESPONDER plus the bus pins, their AF and
 * the USART and DMA interrupt priorities. LIN is USART0 at 19200 baud, 8N1,
 * with a 10-bit break on push-pull AF pins. */
#define LIN_BAUDRATE                    19200U
#define LIN_GPIO_MODE                   GPIO_MODE_AF
#define LIN_GPIO_PUPD                   GPIO_PUPD_PULLUP
#define LIN_GPIO_OTYPE                  GPIO_OTYPE_PP
#define LIN_GPIO_SPEED                  GPIO_OSPEED_50MHZ
#define LIN_WORD_LENGTH                 USART_WL_8BIT
#define LIN_STOP_BITS                   USART_STB_1BIT
#define LIN_PARITY                      USART_PM_NONE
#define LIN_BREAK_DETECTION_LENGTH      USART_LBLEN_10B

/* LIN has one fixed DMA assignment on this driver target. The driver owns the
 * channels, remap, IRQ selection, and ISR names. */
#undef LIN_USART
#undef LIN_USART_CLOCK
#undef LIN_USART_IRQ
#undef LIN_USART_ISR
#undef LIN_DMA_CLOCK
#undef LIN_DMA_TX
#undef LIN_DMA_RX
#undef LIN_DMA_IRQ
#undef LIN_DMA_ISR
#undef LIN_DMA_REMAP_ENABLE
#undef LIN_DMA_REMAP_RCU
#undef LIN_DMA_TX_REMAP
#undef LIN_DMA_RX_REMAP
#define LIN_USART                       USART0
#define LIN_USART_CLOCK                 RCU_USART0
#define LIN_USART_IRQ                   USART0_IRQn
#define LIN_USART_ISR                   USART0_IRQHandler
#define LIN_DMA_CLOCK                   RCU_DMA
#define LIN_DMA_TX                      DMA_CH3
#define LIN_DMA_RX                      DMA_CH4
#define LIN_DMA_IRQ                     DMA_Channel3_4_IRQn
#define LIN_DMA_ISR                     DMA_Channel3_4_IRQHandler
#define LIN_DMA_REMAP_ENABLE            1U
#define LIN_DMA_REMAP_RCU               RCU_CFGCMP
#define LIN_DMA_TX_REMAP                SYSCFG_DMA_REMAP_USART0TX
#define LIN_DMA_RX_REMAP                SYSCFG_DMA_REMAP_USART0RX


static const gpio_t lin_tx = {
    .port  = LIN_GPIO_PORT,
    .pin   = LIN_TX_PIN,
    .mode  = LIN_GPIO_MODE,
    .pupd  = LIN_GPIO_PUPD,
    .otype = LIN_GPIO_OTYPE,
    .speed = LIN_GPIO_SPEED,
    .af    = LIN_TX_AF,
};

static const gpio_t lin_rx = {
    .port  = LIN_GPIO_PORT,
    .pin   = LIN_RX_PIN,
    .mode  = LIN_GPIO_MODE,
    .pupd  = LIN_GPIO_PUPD,
    .otype = LIN_GPIO_OTYPE,
    .speed = LIN_GPIO_SPEED,
    .af    = LIN_RX_AF,
};

static const gpio_t lin_pins = {
    .port  = LIN_GPIO_PORT,
    .pin   = LIN_TX_PIN | LIN_RX_PIN,
    .mode  = LIN_GPIO_MODE,
    .pupd  = LIN_GPIO_PUPD,
    .otype = LIN_GPIO_OTYPE,
    .speed = LIN_GPIO_SPEED,
    .af    = -1,
};

typedef union {
    uint8_t a[LIN_PACKET_SIZE];
    struct {
        uint8_t b0;
        uint8_t b1;
        uint8_t b2;
        uint8_t b3;
    } byte;
    uint32_t w;
} lin_packet_t;

typedef union {
    uint8_t a[LIN_FRAME_SIZE];
    struct {
        lin_packet_t header;
        lin_packet_t data;
    } packet;
    uint32_t w[2];
} lin_frame_t;

typedef struct {
    lin_packet_t tx;
    lin_frame_t rx;
} lin_buffer_t;

/* The bus state machine; lin_transition() is the one place it changes.
 *
 * State     Event                                  Next      Action
 * -------   ------------------------------------   -------   -----------------------------
 * any       commander: a header falls due          POLLING   send the break and the header
 * any       responder: break                       POLLING   stop TX, arm RX
 * POLLING   header complete, sync byte good        RX        notify LIN_NOTIFY_HEADER
 * POLLING   header complete, sync byte bad         IDLE      -
 * RX        lin_reply()                            TX        send the reply
 * RX        frame complete                         IDLE      notify LIN_NOTIFY_FRAME
 * TX        frame complete: the reply's own echo   IDLE      -
 *
 * Every other event is ignored. A responder that replied stops its RX DMA, so
 * it stays in TX until the next break. Headers of the commander's discovery
 * are not reported. */
typedef enum {
    LIN_STATE_IDLE = 0,
    LIN_STATE_POLLING,
    LIN_STATE_RX,
    LIN_STATE_TX,
} lin_state_t;

#if defined(LIN_COMMANDER)
typedef struct {
    uint8_t table[LIN_MAX_ID_COUNT];
    uint8_t length;
    TickType_t wait_ticks;
    bool started;
    TickType_t due;
    uint16_t discover_id;   /* past UINT8_MAX once discovery is over */
    uint8_t cursor;         /* the next table index to poll */
} lin_schedule_t;
#endif

typedef struct {
    lin_buffer_t buffer;

#if defined(LIN_COMMANDER)
    lin_schedule_t schedule;
    uint8_t type;
#endif

    lin_state_t state;
    bool report;            /* the task hears of this header and its frame */

    TickType_t last_tick;
    bool seen_break;

    TaskHandle_t task;
} lin_t;


static volatile lin_t lin = {0};


static void lin_dma_config(void);
static void lin_irq_config(void);
static void lin_gpio_config(void);
static void lin_rx_config(void);
static void lin_tx_config(void);

static void lin_update_last_tick(void);
static void lin_clear_flags(void);
static void lin_transition(lin_state_t next);
static void lin_notify_from_isr(uint32_t bits, BaseType_t *task_woken);
static void lin_tx_start(void);
static void lin_tx_stop(void);
static void lin_rx_stop(void);
static void lin_rx_start(void);

static bool lin_verify_checksum(const volatile lin_packet_t *packet);
static void lin_calc_checksum(volatile lin_packet_t *packet);

#if defined(LIN_COMMANDER)
static void lin_tx_break(void);
static void lin_tx_header(uint8_t command, uint8_t id);
static void lin_send_header(uint8_t command, uint8_t id, bool report);
static void lin_update_wait_ticks(void);
#endif


#if defined(LIN_COMMANDER)
void lin_init(uint8_t type)
#else
void lin_init(void)
#endif
{
    lin.buffer.tx.w = 0U;
    lin.buffer.rx.w[0] = 0U;
    lin.buffer.rx.w[1] = 0U;

#if defined(LIN_COMMANDER)
    lin.schedule.length = 0U;
    lin.schedule.wait_ticks = 1U;
    lin.schedule.started = false;
    lin.type = type;
#endif

    lin.state = LIN_STATE_IDLE;
    lin.report = true;

    lin.last_tick = xTaskGetTickCount();
    lin.seen_break = false;
    lin.task = NULL;

    /* UART and LIN may contend for ownership of one USART. Configure
     * the LIN pins and reset the USART before LIN takes ownership. */
    lin_gpio_config();
    rcu_periph_clock_enable(LIN_USART_CLOCK);

    usart_deinit(LIN_USART);
    usart_word_length_set(LIN_USART, LIN_WORD_LENGTH);
    usart_stop_bit_set(LIN_USART, LIN_STOP_BITS);
    usart_parity_config(LIN_USART, LIN_PARITY);
    usart_baudrate_set(LIN_USART, LIN_BAUDRATE);

    usart_lin_break_detection_length_config(
        LIN_USART, LIN_BREAK_DETECTION_LENGTH);
    usart_lin_mode_enable(LIN_USART);

    usart_receive_config(LIN_USART, USART_RECEIVE_ENABLE);
    usart_transmit_config(LIN_USART, USART_TRANSMIT_ENABLE);

    lin_dma_config();
    lin_clear_flags();

    usart_enable(LIN_USART);
    lin_irq_config();
}

static void lin_gpio_config(void)
{
    (void)gpio_enable_clock(&lin_tx);
    gpio_configure_af(&lin_tx);
    gpio_configure_af(&lin_rx);
    gpio_configure_mode(&lin_pins);
    gpio_configure_output(&lin_tx);
}

void lin_register_task(TaskHandle_t task)
{
    lin.task = task;
}

bool lin_check_available(void)
{
    taskENTER_CRITICAL();
    const bool seen_break = lin.seen_break;
    const TickType_t elapsed =
        (TickType_t)(xTaskGetTickCount() - lin.last_tick);
    taskEXIT_CRITICAL();

    if (!seen_break) {
        return false;
    }

    return elapsed < pdMS_TO_TICKS(LIN_AVAILABLE_TIMEOUT_MS);
}

bool lin_break_timed_out(uint32_t timeout_ms)
{
    taskENTER_CRITICAL();
    const TickType_t elapsed =
        (TickType_t)(xTaskGetTickCount() - lin.last_tick);
    taskEXIT_CRITICAL();

    return elapsed >= pdMS_TO_TICKS(timeout_ms);
}

bool lin_get_header(uint8_t header[LIN_HEADER_SIZE])
{
    header[0] = lin.buffer.rx.packet.header.byte.b0;
    header[1] = lin.buffer.rx.packet.header.byte.b1;
    header[2] = lin.buffer.rx.packet.header.byte.b2;
    header[3] = lin.buffer.rx.packet.header.byte.b3;

    return header[0] == LIN_SYNC_BYTE;
}

bool lin_get_data(uint8_t data[LIN_PAYLOAD_SIZE])
{
    if (!lin_verify_checksum(&lin.buffer.rx.packet.data)) {
        return false;
    }

    data[0] = lin.buffer.rx.packet.data.byte.b0;
    data[1] = lin.buffer.rx.packet.data.byte.b1;
    data[2] = lin.buffer.rx.packet.data.byte.b2;

    return true;
}

bool lin_reply(const uint8_t data[LIN_PAYLOAD_SIZE])
{
    bool sent = false;

    /* The interrupts change the state too, so check and send at once. */
    taskENTER_CRITICAL();
    if (lin.state == LIN_STATE_RX) {
        lin.buffer.tx.byte.b0 = data[0];
        lin.buffer.tx.byte.b1 = data[1];
        lin.buffer.tx.byte.b2 = data[2];
        lin_calc_checksum(&lin.buffer.tx);
        lin_tx_start();
        lin_transition(LIN_STATE_TX);
        sent = true;
    }
    taskEXIT_CRITICAL();

    return sent;
}

#if defined(LIN_COMMANDER)
void lin_start(void)
{
    configASSERT(lin.schedule.length > 0U);

    lin.schedule.started = true;
    lin.schedule.due = xTaskGetTickCount()
                     + pdMS_TO_TICKS(LIN_DISCOVERY_START_DELAY_MS);
    lin.schedule.discover_id = 0U;
    lin.schedule.cursor = 0U;
}

TickType_t lin_poll(void)
{
    TickType_t now = xTaskGetTickCount();

    if (!lin.schedule.started) {
        return portMAX_DELAY;
    }

    if ((int32_t)(now - lin.schedule.due) >= 0) {
        if (lin.schedule.discover_id <= UINT8_MAX) {
            lin_send_header(LIN_COMMAND_DISCOVER, (uint8_t)lin.schedule.discover_id, false);
            lin.schedule.discover_id++;
            /* Counted from the end of the send, so a reply fits before the
             * next break. */
            lin.schedule.due = xTaskGetTickCount()
                             + pdMS_TO_TICKS(LIN_DISCOVERY_ID_DELAY_MS);
        } else {
            lin_send_header(LIN_COMMAND_POLL, lin.schedule.table[lin.schedule.cursor], true);
            lin.schedule.cursor++;
            if (lin.schedule.cursor >= lin.schedule.length) {
                lin.schedule.cursor = 0U;
            }
            /* Fixed deadlines divide the window equally among the IDs. */
            lin.schedule.due += lin.schedule.wait_ticks;
        }
        now = xTaskGetTickCount();
    }

    if ((int32_t)(now - lin.schedule.due) >= 0) {
        return 0U;
    }
    return lin.schedule.due - now;
}
#endif

static void lin_dma_config(void)
{
    rcu_periph_clock_enable(LIN_DMA_CLOCK);

#if LIN_DMA_REMAP_ENABLE
    rcu_periph_clock_enable(LIN_DMA_REMAP_RCU);
    syscfg_dma_remap_enable(LIN_DMA_TX_REMAP);
    syscfg_dma_remap_enable(LIN_DMA_RX_REMAP);
#endif

    lin_rx_config();
    lin_tx_config();
}

static void lin_irq_config(void)
{
    usart_interrupt_enable(LIN_USART, USART_INT_LBD);
    nvic_irq_enable(LIN_USART_IRQ, LIN_USART_IRQ_PRIORITY);

    dma_interrupt_enable(LIN_DMA_RX, DMA_INT_HTF);
    dma_interrupt_enable(LIN_DMA_RX, DMA_INT_FTF);
    nvic_irq_enable(LIN_DMA_IRQ, LIN_DMA_IRQ_PRIORITY);
}

static void lin_rx_config(void)
{
    dma_parameter_struct dma_init_struct;

    dma_deinit(LIN_DMA_RX);

    dma_init_struct.direction = DMA_PERIPHERAL_TO_MEMORY;
    dma_init_struct.memory_addr =
        (uint32_t)(uintptr_t)lin.buffer.rx.a;
    dma_init_struct.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_struct.memory_width = DMA_MEMORY_WIDTH_8BIT;
    dma_init_struct.number = 0U;
    dma_init_struct.periph_addr =
        (uint32_t)(uintptr_t)&USART_RDATA(LIN_USART);
    dma_init_struct.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_struct.periph_width = DMA_PERIPHERAL_WIDTH_8BIT;
    dma_init_struct.priority = DMA_PRIORITY_ULTRA_HIGH;

    dma_init(LIN_DMA_RX, &dma_init_struct);
    dma_circulation_disable(LIN_DMA_RX);
    dma_memory_to_memory_disable(LIN_DMA_RX);

    dma_flag_clear(LIN_DMA_RX, DMA_FLAG_G);
    dma_channel_disable(LIN_DMA_RX);
    usart_dma_receive_config(LIN_USART, USART_DENR_DISABLE);
}

static void lin_tx_config(void)
{
    dma_parameter_struct dma_init_struct;

    dma_deinit(LIN_DMA_TX);

    dma_init_struct.direction = DMA_MEMORY_TO_PERIPHERAL;
    dma_init_struct.memory_addr =
        (uint32_t)(uintptr_t)lin.buffer.tx.a;
    dma_init_struct.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_struct.memory_width = DMA_MEMORY_WIDTH_8BIT;
    dma_init_struct.number = 0U;
    dma_init_struct.periph_addr =
        (uint32_t)(uintptr_t)&USART_TDATA(LIN_USART);
    dma_init_struct.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_struct.periph_width = DMA_PERIPHERAL_WIDTH_8BIT;
    dma_init_struct.priority = DMA_PRIORITY_ULTRA_HIGH;

    dma_init(LIN_DMA_TX, &dma_init_struct);
    dma_circulation_disable(LIN_DMA_TX);
    dma_memory_to_memory_disable(LIN_DMA_TX);

    dma_flag_clear(LIN_DMA_TX, DMA_FLAG_G);
    dma_channel_disable(LIN_DMA_TX);
    usart_dma_transmit_config(LIN_USART, USART_DENT_DISABLE);
}

static void lin_transition(lin_state_t next)
{
    lin.state = next;
}

static void lin_notify_from_isr(uint32_t bits, BaseType_t *task_woken)
{
    if (lin.task != NULL) {
        xTaskNotifyFromISR(lin.task, bits, eSetBits, task_woken);
    }
}

static void lin_tx_start(void)
{
#if defined(LIN_RESPONDER)
    /* Once a responder publishes the data field, the remaining RX bytes are
     * only its own bus echo. Do not report that echo as a second received
     * command; reception is rearmed by the next external break. */
    lin_rx_stop();
#endif
    lin_tx_stop();
    dma_transfer_number_config(LIN_DMA_TX, LIN_PACKET_SIZE);
    dma_channel_enable(LIN_DMA_TX);
    usart_dma_transmit_config(LIN_USART, USART_DENT_ENABLE);
}

static void lin_update_last_tick(void)
{
    lin.last_tick = xTaskGetTickCountFromISR();
    lin.seen_break = true;
}

static void lin_clear_flags(void)
{
    usart_flag_clear(LIN_USART, USART_FLAG_LBD);
    usart_flag_clear(LIN_USART, USART_FLAG_TBE);
    usart_flag_clear(LIN_USART, USART_FLAG_TC);
    usart_flag_clear(LIN_USART, USART_FLAG_RBNE);
    usart_flag_clear(LIN_USART, USART_FLAG_IDLE);
    usart_flag_clear(LIN_USART, USART_FLAG_ORERR);
    usart_flag_clear(LIN_USART, USART_FLAG_NERR);
    usart_flag_clear(LIN_USART, USART_FLAG_FERR);
    usart_flag_clear(LIN_USART, USART_FLAG_PERR);
}

static void lin_tx_stop(void)
{
    dma_channel_disable(LIN_DMA_TX);
    usart_dma_transmit_config(LIN_USART, USART_DENT_DISABLE);
    dma_flag_clear(LIN_DMA_TX, DMA_FLAG_G);
}

static void lin_rx_stop(void)
{
    dma_channel_disable(LIN_DMA_RX);
    usart_dma_receive_config(LIN_USART, USART_DENR_DISABLE);
    dma_flag_clear(LIN_DMA_RX, DMA_FLAG_G);
}

static void lin_rx_start(void)
{
    lin_rx_stop();
    (void)usart_data_receive(LIN_USART);
    dma_transfer_number_config(LIN_DMA_RX, LIN_FRAME_SIZE);
    dma_channel_enable(LIN_DMA_RX);
    usart_dma_receive_config(LIN_USART, USART_DENR_ENABLE);
}

static bool lin_verify_checksum(const volatile lin_packet_t *packet)
{
    uint16_t sum = 0U;

    sum += packet->byte.b0;
    if (sum >= 256U) {
        sum -= 255U;
    }

    sum += packet->byte.b1;
    if (sum >= 256U) {
        sum -= 255U;
    }

    sum += packet->byte.b2;
    if (sum >= 256U) {
        sum -= 255U;
    }

    return (uint8_t)(~sum) == packet->byte.b3;
}

static void lin_calc_checksum(volatile lin_packet_t *packet)
{
    uint16_t sum = 0U;

    sum += packet->byte.b0;
    if (sum >= 256U) {
        sum -= 255U;
    }

    sum += packet->byte.b1;
    if (sum >= 256U) {
        sum -= 255U;
    }

    sum += packet->byte.b2;
    if (sum >= 256U) {
        sum -= 255U;
    }

    packet->byte.b3 = (uint8_t)(~sum);
}

#if defined(LIN_COMMANDER)
static void lin_tx_break(void)
{
    lin_rx_stop();
    lin_tx_stop();

    while (!usart_flag_get(LIN_USART, USART_FLAG_TBE));
    usart_command_enable(LIN_USART, USART_CMD_SBKCMD);
    while (!usart_flag_get(LIN_USART, USART_FLAG_TC));
}

static void lin_tx_header(uint8_t command, uint8_t id)
{
    lin_packet_t header;

    header.byte.b0 = LIN_SYNC_BYTE;
    header.byte.b1 = command;
    header.byte.b2 = id;
    header.byte.b3 = lin.type;

    lin_tx_break();
    vTaskDelay(pdMS_TO_TICKS(LIN_BREAK_DELAY_MS));
    lin_clear_flags();
    lin_rx_start();

    lin.buffer.tx.w = header.w;
    lin_tx_start();
}

/* Whatever was still open is aborted: the break stops both DMAs. */
static void lin_send_header(uint8_t command, uint8_t id, bool report)
{
    lin.report = report;
    lin_transition(LIN_STATE_POLLING);
    lin_tx_header(command, id);
}

static void lin_update_wait_ticks(void)
{
    TickType_t wait_ticks;

    if (lin.schedule.length == 0U) {
        return;
    }

    wait_ticks =
        pdMS_TO_TICKS(LIN_POLL_WINDOW_MS) / lin.schedule.length;

    if (wait_ticks == 0U) {
        wait_ticks = 1U;
    }

    lin.schedule.wait_ticks = wait_ticks;
}

void lin_add_id(uint8_t id)
{
    if (lin.schedule.length >= LIN_MAX_ID_COUNT) {
        return;
    }

    for (uint8_t i = 0U; i < lin.schedule.length; i++) {
        if (lin.schedule.table[i] == id) {
            return;
        }
    }

    lin.schedule.table[lin.schedule.length] = id;
    lin.schedule.length++;
    lin_update_wait_ticks();
}
#endif

void LIN_USART_ISR(void) {
    if (RESET != usart_interrupt_flag_get(LIN_USART, USART_INT_FLAG_LBD)) {
        usart_interrupt_flag_clear(LIN_USART, USART_INT_FLAG_LBD);
#if defined(LIN_RESPONDER)
        /* An external commander starts a new frame. Abort any stale response
         * DMA before rearming reception. */
        lin_tx_stop();
        lin_transition(LIN_STATE_POLLING);
#endif
        lin_rx_start();
        lin_update_last_tick();
    }
    lin_clear_flags();
}

void LIN_DMA_ISR(void) {
    BaseType_t task_woken = pdFALSE;
    UBaseType_t mask;

    /* The break interrupt preempts this one and changes the state too. */
    mask = taskENTER_CRITICAL_FROM_ISR();

    if (RESET != dma_interrupt_flag_get(LIN_DMA_RX, DMA_INT_FLAG_HTF)) {
        dma_interrupt_flag_clear(LIN_DMA_RX, DMA_INT_FLAG_HTF);
        if (lin.state == LIN_STATE_POLLING) {
            if (lin.buffer.rx.packet.header.byte.b0 != LIN_SYNC_BYTE) {
                lin_transition(LIN_STATE_IDLE);
            } else {
                lin_transition(LIN_STATE_RX);
                if (lin.report) {
                    lin_notify_from_isr(LIN_NOTIFY_HEADER, &task_woken);
                }
            }
        }
    }

    if (RESET != dma_interrupt_flag_get(LIN_DMA_RX, DMA_INT_FLAG_FTF)) {
        dma_interrupt_flag_clear(LIN_DMA_RX, DMA_INT_FLAG_FTF);
        lin_rx_stop();
        if (lin.state == LIN_STATE_RX) {
            lin_transition(LIN_STATE_IDLE);
            if (lin.report) {
                lin_notify_from_isr(LIN_NOTIFY_FRAME, &task_woken);
            }
        } else if (lin.state == LIN_STATE_TX) {
            lin_transition(LIN_STATE_IDLE);
        }
    }

    taskEXIT_CRITICAL_FROM_ISR(mask);
    portYIELD_FROM_ISR(task_woken);
}
