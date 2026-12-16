/* The same demo built with CDOM_TINY (8 byte texts, no runtime parser) to
 * keep the small-target configuration compiling, and to print what the
 * pool costs in RAM. On AVR pointers are 2 bytes, so the real numbers are
 * smaller than the ones printed by a 64-bit host. */
#define CDOM_TINY
#define CDOM_TEXT_SIZE 8
#include <stdio.h>
#include "main.c"

int main(void)
{
    struct cdom_render render;
    char chunk[8];
    unsigned int length;

    app_init();
    cdom_event_push(&main_ui, CDOM_EVENT_CLICK, MAIN_INCREMENT + BUTTON_ELEMENT);
    app_frame();
    printf("CDOM_TINY: %u nodes, node %u B, shadow %u B, ui %u B, pool total %u B (host pointers)\n",
           (unsigned int)MAIN_NODE_COUNT, (unsigned int)sizeof(struct cdom_node),
           (unsigned int)sizeof(struct cdom_shadow), (unsigned int)sizeof(struct cdom_ui),
           (unsigned int)(sizeof main_nodes + sizeof main_shadows + sizeof main_ui));
    cdom_render_begin(&main_ui, &render);
    while ((length = cdom_render_chunk(&main_ui, &render, chunk, sizeof chunk)) != 0) {
        fwrite(chunk, 1, length, stdout);
    }
    printf("\n%s\n", main_state.clicks == 1 && cdom_assert_count() == 0 ? "tiny build ok" : "tiny build FAILED");
    return main_state.clicks != 1 || cdom_assert_count() != 0;
}
