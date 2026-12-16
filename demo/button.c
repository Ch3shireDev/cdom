/* button: a clickable button. Caption comes from the parent template. */
#include "cdom.h"
#include "button.gen.h"

struct button_input {
    unsigned char disabled;
};

struct button_output {
    unsigned char clicked; /* interrupt flag: set for exactly one update */
};

static void button_update(struct cdom_ui *ui, unsigned int base, const struct button_input *input,
                          struct button_output *output, const struct cdom_event *event)
{
    struct cdom_node *element = &ui->node[base + BUTTON_ELEMENT];
    element->disabled = input->disabled;
    output->clicked = event->type == CDOM_EVENT_CLICK && event->node == base + BUTTON_ELEMENT;
}
