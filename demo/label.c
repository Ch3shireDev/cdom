/* label: shows a number and a string through the format the parent wrote
 * in its template (format='...'). No output, so no output struct. */
#include "cdom.h"
#include "label.gen.h"

struct label_input {
    unsigned int count;
    const char *text;
};

static void label_update(struct cdom_ui *ui, unsigned int base, const struct label_input *input)
{
    cdom_node_format(ui, base + LABEL_TEXT, input->count, input->text);
}
