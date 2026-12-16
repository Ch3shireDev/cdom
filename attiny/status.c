/* status: a CDOM page served by an ATtiny85 over a serial line.
 *
 * The chip keeps a node pool of 6 nodes, formats a few numbers into it and
 * streams the page as HTML through an 8 byte buffer into a bit-banged UART.
 * No shadow pool and no command buffer: this target only renders (SSR).
 *
 * Wiring (ATtiny85, internal 8 MHz clock):
 *   PB0 (pin 5)  button to GND (internal pull-up)
 *   PB1 (pin 6)  LED with a resistor to GND
 *   PB3 (pin 2)  serial TX, 9600 8N1, to the RX of a USB-serial adapter
 *
 * Built without __AVR__ (make host), the same file runs on a PC: pins are
 * simulated and the page goes to stdout. That is how the output on the
 * tutorial page is produced. */
#define CDOM_TINY
#define CDOM_TEXT_SIZE 16 /* "Uptime 65535s" fits */

#ifdef __AVR__
#include <avr/io.h>
#include <avr/pgmspace.h>
/* util/delay.h is not C89 (it pulls in math.h with inline), so the GCC
 * builtin it wraps is called directly. F_CPU comes from the Makefile. */
#define CDOM_ROM PROGMEM
#define CDOM_ROM_BYTE(address) ((char)pgm_read_byte(address))
#define CDOM_ROM_TEMPLATE_READ(destination, source) memcpy_P((destination), (source), sizeof *(destination))
#else
#include <stdio.h>
#endif

#define CDOM_IMPLEMENTATION
#include "cdom.h"
#define STATUS_TEMPLATE_IMPLEMENTATION
#include "status.gen.h"

static const char status_page_head[] CDOM_ROM =
    "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>ATtiny85</title></head><body>";
static const char status_page_tail[] CDOM_ROM = "</body></html>\r\n";
static const char status_on[] = "on";
static const char status_off[] = "off";

static struct cdom_node status_nodes[STATUS_NODE_COUNT];
static struct cdom_ui status_ui;
static unsigned int status_seconds;
static unsigned int status_presses;
static unsigned char status_led;
static unsigned char status_button_was_down;
static unsigned char status_ticks;

/* ---- platform: the only part that differs between the chip and a PC ---- */

#ifdef __AVR__

static void status_serial_byte(unsigned char byte)
{
    unsigned char bit;
    PORTB &= (unsigned char)~(1 << PB3); /* start bit */
    __builtin_avr_delay_cycles(F_CPU / 9600UL); /* one bit at 9600 baud */
    for (bit = 0; bit < 8; bit++) {
        if (byte & 1) {
            PORTB |= (unsigned char)(1 << PB3);
        } else {
            PORTB &= (unsigned char)~(1 << PB3);
        }
        byte >>= 1;
        __builtin_avr_delay_cycles(F_CPU / 9600UL); /* one bit at 9600 baud */
    }
    PORTB |= (unsigned char)(1 << PB3); /* stop bit */
    __builtin_avr_delay_cycles(F_CPU / 9600UL); /* one bit at 9600 baud */
}

static void status_pins_init(void)
{
    DDRB = (unsigned char)((1 << PB1) | (1 << PB3));
    PORTB = (unsigned char)((1 << PB0) | (1 << PB3)); /* pull-up on the button, TX idles high */
}

static unsigned char status_button_down(void)
{
    return (unsigned char)!(PINB & (1 << PB0));
}

static void status_led_set(unsigned char on)
{
    if (on) {
        PORTB |= (unsigned char)(1 << PB1);
    } else {
        PORTB &= (unsigned char)~(1 << PB1);
    }
}

static void status_wait_tick(void)
{
    __builtin_avr_delay_cycles(F_CPU / 100UL); /* 10 ms */
}
#else
static unsigned int status_host_tick;

static void status_serial_byte(unsigned char byte)
{
    putchar(byte);
}

static void status_pins_init(void)
{
}

/* Simulated finger: presses the button around ticks 120 and 250. */
static unsigned char status_button_down(void)
{
    return (unsigned char)((status_host_tick >= 120 && status_host_tick < 125) ||
                           (status_host_tick >= 250 && status_host_tick < 256));
}

static void status_led_set(unsigned char on)
{
    (void)on;
}

static void status_wait_tick(void)
{
    status_host_tick++;
}
#endif

/* ---- the app: same shape as in the browser, app_init + app_frame -------- */

static void status_send_rom(const char *text)
{
    unsigned int i;
    for (i = 0; CDOM_ROM_BYTE(text + i); i++) {
        status_serial_byte((unsigned char)CDOM_ROM_BYTE(text + i));
    }
}

static void status_send_page(void)
{
    struct cdom_render render;
    char chunk[8];
    unsigned int length;
    unsigned int i;

    cdom_node_format(&status_ui, STATUS_UPTIME, status_seconds);
    cdom_node_format(&status_ui, STATUS_PRESSES, status_presses);
    cdom_node_format(&status_ui, STATUS_LED, status_led ? status_on : status_off);
    status_ui.node[STATUS_HINT].hidden = status_presses != 0;

    status_send_rom(status_page_head);
    cdom_render_begin(&status_ui, &render);
    while ((length = cdom_render_chunk(&status_ui, &render, chunk, sizeof chunk)) != 0) {
        for (i = 0; i < length; i++) {
            status_serial_byte((unsigned char)chunk[i]);
        }
    }
    status_send_rom(status_page_tail);
}

static void app_init(void)
{
    status_pins_init();
    /* no shadow pool and no command buffer: render only */
    cdom_init(&status_ui, status_nodes, 0, STATUS_NODE_COUNT, 0, 0);
    if (cdom_load_template(&status_ui, status_template, STATUS_NODE_COUNT) == CDOM_NONE) {
        return;
    }
    status_send_page();
}

/* One 10 ms tick: read the button, count time, send the page on a press. */
static void app_frame(void)
{
    unsigned char down = status_button_down();
    if (down && !status_button_was_down) {
        status_presses++;
        status_led = (unsigned char)!status_led;
        status_led_set(status_led);
        status_send_page();
    }
    status_button_was_down = down;
    status_wait_tick();
    if (++status_ticks == 100) {
        status_ticks = 0;
        status_seconds++;
    }
}

int main(void)
{
#ifdef __AVR__
    app_init();
    for (;;) {
        app_frame();
    }
#else
    unsigned int frame;
    app_init();
    for (frame = 0; frame < 300; frame++) {
        app_frame();
    }
    fprintf(stderr, "host run: %u presses, %u seconds, %u assertion failures\n", status_presses,
            status_seconds, cdom_assert_count());
    return cdom_assert_count() != 0;
#endif
}
