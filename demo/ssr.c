/* Server side rendering of the same demo: app_init() builds the pool, then
 * cdom_render_chunk() streams HTML through a deliberately tiny buffer, the
 * way a microcontroller would push it into a socket or a UART. */
#include <stdio.h>
#include "main.c"

int main(void)
{
    struct cdom_render render;
    char chunk[16];
    unsigned int length;
    unsigned int chunks = 0;

    app_init();
    fputs("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
          "<title>CDOM - server side render</title>\n<link rel=\"stylesheet\" href=\"style.css\">\n"
          "</head>\n<body>\n<main>\n<h1>CDOM <small>server side render</small></h1>\n"
          "<p class=\"hint\">Static HTML produced by demo/ssr.c with cdom_render_chunk() and a 16 byte buffer. "
          "No JavaScript on this page. <a href=\"index.html\">Back to the live demo</a>.</p>\n", stdout);
    cdom_render_begin(&main_ui, &render);
    while ((length = cdom_render_chunk(&main_ui, &render, chunk, sizeof chunk)) != 0) {
        fwrite(chunk, 1, length, stdout);
        chunks++;
    }
    printf("\n<p class=\"hint\">Rendered in %u chunks.</p>\n</main>\n</body>\n</html>\n", chunks);
    return 0;
}
