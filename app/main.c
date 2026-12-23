/**
 * @file    main.c
 * @brief   lwIP demo + text command console for the MCP servo server.
 *
 * Console: USART1 (DB9 via MAX232), 115200 8N1. One command per line (Enter):
 *   S<deg> - move servo, 0..180      -> "OK <deg>"
 *   SOFF   - release servo           -> "OK OFF"
 *   S?     - current servo angle     -> "S <deg>" or "S OFF"
 *   P?     - PIR motion sensor       -> "P1" (motion) or "P0"
 *   A<deg> - auto mode on, 0..180    -> "OK A<deg>"
 *   AOFF   - auto mode off           -> "OK AOFF"
 *   A?     - auto mode state         -> "A <deg>" or "A OFF"
 *   M?     - motion log              -> "M <count> <s since last>" or "M 0 -1"
 *   MCLR   - clear the motion log    -> "OK MCLR"
 *   C?     - camera snapshot         -> "C 160 120 38400 <crc32>" + raw RGB565
 *   CBAR   - same, but the sensor's own colour bars: checks the data wires
 *   CTEST  - same, computed colour bars: checks the UART, no camera needed
 *   CINIT  - configure the camera again -> "OK CAM"
 *   CS?    - last capture statistics -> "CS <samples> <lines> <min> <max> <period ms>"
 *   s      - link state and MAC/DMA counters
 *   r      - dump PHY registers
 * Errors: "ERR RANGE", "ERR CMD", "ERR BUSY", "ERR CAM <reason>".
 * Unsolicited: "EVT MOTION" when auto mode reacts to a PIR rising edge.
 *
 * Auto mode (off after reset): on a PIR 0->1 edge the servo turns to the
 * angle given by A<deg>; when the PIR output returns to 0 the servo goes
 * back to 90. S<deg> and SOFF switch auto mode off.
 *
 * Motion log: every filtered PIR 0->1 edge since reset (or MCLR) is counted,
 * with auto mode on or off, and the time of the last one is kept.
 *
 * Servo: PB1 (TIM3_CH4). PIR SR505 output: PA0. Camera pins: see camera.h.
 * LED1 blinks at 1 Hz (superloop alive), LED2 = Ethernet link up.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "board.h"
#include "systick.h"
#include "uart.h"
#include "console.h"
#include "gpio.h"
#include "servo.h"
#include "camera.h"
#include "net_app.h"
#include "net_config.h"

#define FW_NAME     "f407-lwip-baremetal"
#define FW_VERSION  "0.7.0"

#define PIR_PORT    GPIOA
#define PIR_PIN     0U

#define PIR_FILTER_MS       50U     /* a new PIR level must hold this long */
#define AUTO_RETURN_ANGLE   90      /* angle after the PIR output drops */

#define CMD_BUF_SIZE 16U

#define HELP_TEXT   "Commands: S<0..180>, SOFF, S?, P?, A<0..180>, AOFF, A?, " \
                    "M?, MCLR, C?, CBAR, CTEST, CINIT, CS?, s = status, r = PHY registers\n"

static int32_t  s_auto_deg = -1;    /* auto mode target angle, -1 = off */
static uint32_t s_motion_count;     /* filtered PIR rising edges */
static uint32_t s_motion_last_ms;   /* systick_ms() of the last edge */

/* Parse 1..3 decimal digits and nothing else */
static bool parse_angle(const char *s, int32_t *out)
{
    int32_t  v = 0;
    uint32_t n;

    for (n = 0U; s[n] != '\0'; n++) {
        if ((s[n] < '0') || (s[n] > '9') || (n >= 3U)) {
            return false;
        }
        v = (v * 10) + (int32_t)(s[n] - '0');
    }
    *out = v;
    return n > 0U;
}

static bool pir_read(void)
{
    return gpio_read(PIR_PORT, PIR_PIN) != 0U;
}

/* Superloop task: filter the PIR level, log its rising edges and react to
 * them in auto mode. The level is tracked even with auto mode off, so
 * enabling auto mode while the PIR is already active waits for the next
 * rising edge. */
static void auto_poll(void)
{
    static bool     level;          /* filtered PIR level */
    static bool     raw_last;
    static uint32_t t_raw;          /* when the raw level last changed */
    static bool     moved;          /* servo was moved by the current edge */
    const bool      raw = pir_read();
    const uint32_t  now = systick_ms();

    if (raw != raw_last) {
        raw_last = raw;
        t_raw = now;
        return;
    }
    if ((raw == level) || ((now - t_raw) < PIR_FILTER_MS)) {
        return;
    }
    level = raw;

    if (level) {
        s_motion_count++;
        s_motion_last_ms = now;
        if (s_auto_deg >= 0) {
            (void)servo_set_angle(s_auto_deg);
            console_printf("EVT MOTION\n");
            moved = true;
        }
    } else {
        if (moved && (s_auto_deg >= 0)) {
            (void)servo_set_angle(AUTO_RETURN_ANGLE);
        }
        moved = false;
    }
}

/* CRC-32 as in zip and Python's zlib.crc32() */
static uint32_t crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;
    uint32_t bit;

    for (i = 0U; i < len; i++) {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++) {
            crc = ((crc & 1U) != 0U) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
        }
    }
    return ~crc;
}

/* Header line, then the raw frame in the background */
static void frame_send(void)
{
    const uint8_t *frame = camera_frame();

    console_printf("C %u %u %u %08lX\n", (unsigned)CAM_WIDTH, (unsigned)CAM_HEIGHT,
                   (unsigned)CAM_FRAME_BYTES, (unsigned long)crc32(frame, CAM_FRAME_BYTES));
    (void)uart_console_bin_start(frame, CAM_FRAME_BYTES);
}

static void frame_request(bool bars)
{
    if ((camera_init_status() != CAM_OK) && (camera_init() != CAM_OK)) {
        console_printf("ERR CAM %s\n", camera_status_text(camera_init_status()));
        return;
    }
    if (!camera_start(bars)) {
        console_printf("ERR BUSY\n");
    }
}

/* Superloop task: send the frame when the capture is finished */
static void camera_task(void)
{
    if (camera_poll() == CAM_DONE) {
        if (camera_result() == CAM_OK) {
            frame_send();
        } else {
            console_printf("ERR CAM %s\n", camera_status_text(camera_result()));
        }
    }
}

static void camera_command(const char *cmd)
{
    const cam_parser_t *st = camera_stats();

    if (strcmp(cmd, "CS?") == 0) {
        console_printf("CS %lu %lu %lu %lu %lu\n", (unsigned long)st->samples,
                       (unsigned long)st->line, (unsigned long)st->min_len,
                       (unsigned long)st->max_len, (unsigned long)camera_frame_period_ms());
    } else if (uart_console_bin_busy() || camera_busy()) {
        console_printf("ERR BUSY\n");      /* the frame buffer is in use */
    } else if (strcmp(cmd, "C?") == 0) {
        frame_request(false);
    } else if (strcmp(cmd, "CBAR") == 0) {
        frame_request(true);
    } else if (strcmp(cmd, "CTEST") == 0) {
        camera_fill_test();
        frame_send();
    } else if (strcmp(cmd, "CINIT") == 0) {
        if (camera_init() == CAM_OK) {
            console_printf("OK CAM\n");
        } else {
            console_printf("ERR CAM %s\n", camera_status_text(camera_init_status()));
        }
    } else {
        console_printf("ERR CMD\n");
    }
}

static void command_execute(const char *cmd, bool net_ok)
{
    int32_t deg;

    if (strcmp(cmd, "S?") == 0) {
        deg = servo_get_angle();
        if (deg < 0) {
            console_printf("S OFF\n");
        } else {
            console_printf("S %ld\n", (long)deg);
        }
    } else if (strcmp(cmd, "SOFF") == 0) {
        s_auto_deg = -1;
        servo_off();
        console_printf("OK OFF\n");
    } else if ((cmd[0] == 'S') && parse_angle(&cmd[1], &deg)) {
        if (servo_set_angle(deg)) {
            s_auto_deg = -1;
            console_printf("OK %ld\n", (long)deg);
        } else {
            console_printf("ERR RANGE\n");
        }
    } else if (strcmp(cmd, "A?") == 0) {
        if (s_auto_deg < 0) {
            console_printf("A OFF\n");
        } else {
            console_printf("A %ld\n", (long)s_auto_deg);
        }
    } else if (strcmp(cmd, "AOFF") == 0) {
        s_auto_deg = -1;
        console_printf("OK AOFF\n");
    } else if ((cmd[0] == 'A') && parse_angle(&cmd[1], &deg)) {
        if ((deg >= SERVO_ANGLE_MIN) && (deg <= SERVO_ANGLE_MAX)) {
            s_auto_deg = deg;
            console_printf("OK A%ld\n", (long)deg);
        } else {
            console_printf("ERR RANGE\n");
        }
    } else if (strcmp(cmd, "M?") == 0) {
        if (s_motion_count == 0U) {
            console_printf("M 0 -1\n");
        } else {
            /* Unsigned difference stays correct across the ms counter wrap */
            console_printf("M %lu %lu\n", (unsigned long)s_motion_count,
                           (unsigned long)((systick_ms() - s_motion_last_ms) / 1000U));
        }
    } else if (strcmp(cmd, "MCLR") == 0) {
        s_motion_count = 0U;
        s_motion_last_ms = 0U;
        console_printf("OK MCLR\n");
    } else if (strcmp(cmd, "P?") == 0) {
        console_printf("P%u\n", pir_read() ? 1U : 0U);
    } else if (cmd[0] == 'C') {
        camera_command(cmd);
    } else if (strcmp(cmd, "s") == 0) {
        if (net_ok) {
            net_print_status();
        }
    } else if (strcmp(cmd, "r") == 0) {
        if (net_ok) {
            net_dump_phy();
        }
    } else if ((strcmp(cmd, "h") == 0) || (strcmp(cmd, "?") == 0)) {
        console_printf(HELP_TEXT);
    } else {
        console_printf("ERR CMD\n");
    }
}

/* Collect characters into a line, execute it on CR or LF */
static void console_poll(bool net_ok)
{
    static char     line[CMD_BUF_SIZE];
    static uint32_t len;
    static bool     overflow;
    char c;

    while (uart_console_getc(&c)) {
        if ((c == '\r') || (c == '\n')) {
            if (overflow) {
                console_printf("ERR CMD\n");
            } else if (len > 0U) {
                line[len] = '\0';
                command_execute(line, net_ok);
            }
            len = 0U;
            overflow = false;
        } else if (len < (CMD_BUF_SIZE - 1U)) {
            line[len] = c;
            len++;
        } else {
            overflow = true;    /* drop the whole line */
        }
    }
}

int main(void)
{
    bool     clk_ok;
    bool     net_ok;
    uint32_t t_led = 0U;

    clk_ok = board_clock_init();
    systick_init(SystemCoreClock);
    board_gpio_init();
    servo_init(SystemCoreClock);
    gpio_config(PIR_PORT, PIR_PIN, GPIO_MODE_IN, GPIO_OT_PP,
                GPIO_SPEED_LOW, GPIO_PULL_DOWN, 0U);
    uart_console_init(clk_ok ? BOARD_PCLK2_HZ : SystemCoreClock, 115200U);

    console_printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
    console_printf("SYSCLK: %lu Hz %s\n", (unsigned long)SystemCoreClock,
                   clk_ok ? "(HSE 25 MHz + PLL)" : "(HSE/PLL FAILED, running on HSI)");

    console_printf("CAM: %s\n", camera_status_text(camera_init()));

    net_ok = net_init(SystemCoreClock);
    if (net_ok) {
        console_printf("Try: ping %d.%d.%d.%d\n",
                       NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3);
    }
    console_printf(HELP_TEXT);

    for (;;) {
        net_poll();
        console_poll(net_ok);
        auto_poll();
        camera_task();
        uart_console_poll();

        if (systick_elapsed(&t_led, 500U)) {
            board_led_toggle(LED1);
        }
    }
}
