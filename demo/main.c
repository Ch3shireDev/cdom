/* main: the root component and the application entry points.
 *
 * Unity build: this file includes the implementation of cdom.h and the
 * child components, so the whole app is one translation unit (handy for
 * WebAssembly and for microcontrollers alike).
 *
 * The parent owns all state. Children get a const input struct, fill an
 * output struct, and talk to each other only through this file. */
#ifndef CDOM_TEXT_SIZE
#define CDOM_TEXT_SIZE 64 /* bytes per node text, the input value included */
#endif
#define CDOM_IMPLEMENTATION
#include "cdom.h"
#include "button.c"
#include "input.c"
#include "label.c"
#define MAIN_TEMPLATE_IMPLEMENTATION
#include "main.gen.h"

void app_init(void);
void app_frame(void);

struct main_state {
    unsigned int clicks;
    unsigned char text_empty;
};

static struct cdom_node main_nodes[MAIN_NODE_COUNT];
static struct cdom_shadow main_shadows[MAIN_NODE_COUNT];
static unsigned char main_commands[1024];
static struct cdom_ui main_ui;
static struct main_state main_state;

static void main_update(struct cdom_ui *ui, unsigned int base, struct main_state *state,
                        const struct cdom_event *event)
{
    struct button_input increment_input;
    struct button_output increment_output;
    struct button_input clear_input;
    struct button_output clear_output;
    struct input_input name_input;
    struct input_output name_output;
    struct label_input status_input;

    increment_input.disabled = 0;
    button_update(ui, base + MAIN_INCREMENT, &increment_input, &increment_output, event);
    if (increment_output.clicked) {
        state->clicks++;
    }

    clear_input.disabled = state->text_empty;
    button_update(ui, base + MAIN_CLEAR, &clear_input, &clear_output, event);

    name_input.clear = clear_output.clicked;
    input_update(ui, base + MAIN_NAME, &name_input, &name_output, event);
    state->text_empty = name_output.length == 0;

    status_input.count = state->clicks;
    status_input.text = name_output.value;
    label_update(ui, base + MAIN_STATUS, &status_input);

    cdom_node_format(ui, base + MAIN_LENGTH, name_output.length);
    ui->node[base + MAIN_MILESTONE].hidden = state->clicks < 10;
}

void app_init(void)
{
    struct cdom_event event;
    cdom_init(&main_ui, main_nodes, main_shadows, MAIN_NODE_COUNT, main_commands, sizeof main_commands);
    if (cdom_load_template(&main_ui, main_template, MAIN_NODE_COUNT) == CDOM_NONE) {
        return; /* pool too small: nothing to show */
    }
    main_state.clicks = 0;
    main_state.text_empty = 1;
    cdom_event_poll(&main_ui, &event); /* empty queue: a CDOM_EVENT_NONE */
    main_update(&main_ui, 0, &main_state, &event);
    cdom_sync(&main_ui);
}

/* Called by cdom.js on every animation frame, or by for (;;) on a device. */
void app_frame(void)
{
    struct cdom_event event;
    int more;
    do {
        more = cdom_event_poll(&main_ui, &event);
        main_update(&main_ui, 0, &main_state, &event);
    } while (more);
    cdom_sync(&main_ui);
}
