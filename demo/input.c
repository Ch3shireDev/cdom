/* input: a captioned text field. The value lives in the <input> node's
 * text; cdom.js writes it there and queues a CDOM_EVENT_INPUT. */
#include "cdom.h"
#include "input.gen.h"

struct input_input {
    unsigned char clear; /* request: empty the field */
};

struct input_output {
    unsigned char changed; /* interrupt flag */
    const char *value;
    unsigned int length;
};

static void input_update(struct cdom_ui *ui, unsigned int base, const struct input_input *input,
                         struct input_output *output, const struct cdom_event *event)
{
    struct cdom_node *field = &ui->node[base + INPUT_FIELD];
    output->changed = event->type == CDOM_EVENT_INPUT && event->node == base + INPUT_FIELD;
    if (input->clear && field->text[0]) {
        field->text[0] = 0;
        output->changed = 1;
    }
    output->value = field->text;
    output->length = cdom_text_length(field->text);
}
