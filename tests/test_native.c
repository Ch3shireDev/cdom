/* Native tests: run the demo without a browser. Events are pushed the way
 * cdom.js pushes them; the command buffer and the SSR output are checked. */
#include <stdio.h>
#include <string.h>
#include "main.c"

static int test_failures;

static void test_check(int condition, const char *what)
{
    if (!condition) {
        printf("FAIL: %s\n", what);
        test_failures++;
    } else {
        printf("ok:   %s\n", what);
    }
}

static const char *test_render(const struct cdom_ui *ui, unsigned int chunk_size)
{
    static char html[8192];
    struct cdom_render render;
    char chunk[64];
    unsigned int length;
    unsigned int used = 0;
    cdom_render_begin(ui, &render);
    while ((length = cdom_render_chunk(ui, &render, chunk, chunk_size)) != 0) {
        memcpy(html + used, chunk, length);
        used += length;
    }
    html[used] = 0;
    return html;
}

/* Count commands of one kind in the last sync. */
static unsigned int test_commands(const struct cdom_ui *ui, unsigned int kind)
{
    unsigned int at = 0;
    unsigned int count = 0;
    unsigned int command;
    while (at < ui->command_length) {
        command = ui->command[at];
        if (command == kind) {
            count++;
        }
        if (command == CDOM_COMMAND_CREATE) {
            at += 3;
            at += 1 + ui->command[at];
            at += 1 + ui->command[at];
        } else if (command == CDOM_COMMAND_TEXT) {
            at += 3 + ui->command[at + 2];
        } else {
            at += 3;
        }
    }
    return count;
}

int main(void)
{
    char reference[8192];
    unsigned int i;

    app_init();
    test_check(main_ui.count == MAIN_NODE_COUNT, "template loaded into the pool");
    test_check(test_commands(&main_ui, CDOM_COMMAND_CREATE) == MAIN_NODE_COUNT, "first sync creates every node");
    test_check(test_commands(&main_ui, CDOM_COMMAND_APPEND) == MAIN_NODE_COUNT, "first sync attaches every node");
    test_check(cdom_rom_equal(main_ui.node[MAIN_INCREMENT + BUTTON_ELEMENT].format, main_ui.node[MAIN_INCREMENT + BUTTON_ELEMENT].format_length, "Click me"), "caption bound into child %s");
    test_check(main_ui.node[MAIN_INCREMENT + BUTTON_ELEMENT].static_text && main_ui.node[MAIN_INCREMENT + BUTTON_ELEMENT].text[0] == 0,
               "static caption stays in ROM");
    test_check(strcmp(main_ui.node[MAIN_STATUS + LABEL_TEXT].text, "Clicked 0 times, text: \"\"") == 0, "label formatted from parent format");
    test_check(main_ui.node[MAIN_CLEAR + BUTTON_ELEMENT].disabled == 1, "clear disabled while text is empty");

    app_frame();
    test_check(main_ui.command_length == 0, "idle frame emits nothing");

    cdom_event_push(&main_ui, CDOM_EVENT_CLICK, MAIN_INCREMENT + BUTTON_ELEMENT);
    cdom_event_push(&main_ui, CDOM_EVENT_CLICK, MAIN_INCREMENT + BUTTON_ELEMENT);
    app_frame();
    test_check(main_state.clicks == 2, "two clicks counted");
    test_check(test_commands(&main_ui, CDOM_COMMAND_TEXT) == 1, "one text update for the label");

    cdom_input_set(&main_ui, MAIN_NAME + INPUT_FIELD, "hello <world>", 13);
    app_frame();
    test_check(strcmp(main_ui.node[MAIN_STATUS + LABEL_TEXT].text, "Clicked 2 times, text: \"hello <world>\"") == 0,
               "label shows input text");
    test_check(strcmp(main_ui.node[MAIN_LENGTH].text, "13") == 0, "length node");
    test_check(main_ui.node[MAIN_CLEAR + BUTTON_ELEMENT].disabled == 0, "clear enabled when text is present");

    cdom_input_set(&main_ui, MAIN_NAME + INPUT_FIELD, "0123456789012345678901234567890123456789012345678901234567890123456789", 70);
    app_frame();
    test_check(cdom_text_length(main_ui.node[MAIN_NAME + INPUT_FIELD].text) == CDOM_TEXT_SIZE - 1, "input value truncated");

    cdom_event_push(&main_ui, CDOM_EVENT_CLICK, MAIN_CLEAR + BUTTON_ELEMENT);
    app_frame();
    test_check(main_ui.node[MAIN_NAME + INPUT_FIELD].text[0] == 0, "clear button empties the input");
    test_check(test_commands(&main_ui, CDOM_COMMAND_TEXT) >= 1, "input value sent back to the DOM");

    for (i = 0; i < 8; i++) {
        cdom_event_push(&main_ui, CDOM_EVENT_CLICK, MAIN_INCREMENT + BUTTON_ELEMENT);
    }
    test_check(main_ui.node[MAIN_MILESTONE].hidden == 1, "milestone hidden before ten clicks");
    app_frame();
    test_check(main_ui.node[MAIN_MILESTONE].hidden == 0 && test_commands(&main_ui, CDOM_COMMAND_HIDDEN) == 1,
               "milestone shown after ten clicks");

    strcpy(reference, test_render(&main_ui, 64));
    test_check(strcmp(reference, test_render(&main_ui, 1)) == 0, "SSR output identical for 1 and 64 byte chunks");
    test_check(strstr(reference, "<button data-cdom=\"7\" class=\"button\">Click me</button>") != 0, "SSR button");
    test_check(strstr(reference, " id=") == 0, "SSR drops template ids");
    test_check(strstr(reference, "Clicked 10 times") != 0, "SSR shows current state");
    printf("\n%s\n\n", reference);

    test_check(cdom_assert_count() == 0, "no assertion failed during normal use");
    test_check(cdom_event_push(&main_ui, CDOM_EVENT_CLICK, 200) == 0 && cdom_assert_count() == 1 && cdom_assert_line() != 0,
               "bad node index is caught by an assertion and rejected");
    cdom_node_format(&main_ui, 250, 1);
    test_check(cdom_assert_count() == 2, "out of range format is refused");

    printf("%s\n", test_failures ? "FAILED" : "all tests passed");
    return test_failures != 0;
}
