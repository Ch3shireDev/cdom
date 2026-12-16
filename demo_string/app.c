/* The other template mode: templates as C string literals, parsed at
 * runtime by cdom_load_string(). No build step, no generated header;
 * node indices are looked up by id instead. Costs RAM for the component
 * and instance registries, so this mode is not available with CDOM_TINY. */
#define CDOM_IMPLEMENTATION
#include "cdom.h"

void app_init(void);
void app_frame(void);

static const char counter_button[] CDOM_ROM = "<button class=\"button\">%s</button>";

static const char counter_template[] CDOM_ROM =
    "<section class=\"card\">"
    "<h2>String template, parsed at runtime</h2>"
    "<p class=\"hint\">One C string literal, cdom_load_string(), ids looked up at init.</p>"
    "<p id=\"count\" class=\"label\">Counter: %d</p>"
    "<div class=\"row\">"
    "<c-counter-button id=\"minus\" caption=\"-1\"></c-counter-button>"
    "<c-counter-button id=\"plus\" caption=\"+1\"></c-counter-button>"
    "</div>"
    "</section>";

static struct cdom_node app_nodes[16];
static struct cdom_shadow app_shadows[16];
static unsigned char app_commands[512];
static struct cdom_ui app_ui;
static int app_count;
static unsigned int app_count_node;
static unsigned int app_plus;
static unsigned int app_minus;

void app_init(void)
{
    cdom_init(&app_ui, app_nodes, app_shadows, 16, app_commands, sizeof app_commands);
#ifdef CDOM_WASM
    cdom_wasm_bind(&app_ui);
#endif
    cdom_component_add(&app_ui, "counter-button", counter_button);
    if (cdom_load_string(&app_ui, counter_template) == CDOM_NONE) {
        return; /* app_ui.error says why */
    }
    app_count_node = cdom_node_find(&app_ui, "count");
    app_plus = cdom_instance_find(&app_ui, "plus");
    app_minus = cdom_instance_find(&app_ui, "minus");
    cdom_node_format(&app_ui, app_count_node, app_count);
    cdom_sync(&app_ui);
}

void app_frame(void)
{
    struct cdom_event event;
    while (cdom_event_poll(&app_ui, &event)) {
        if (event.type == CDOM_EVENT_CLICK && event.node == app_plus) {
            app_count++;
        }
        if (event.type == CDOM_EVENT_CLICK && event.node == app_minus) {
            app_count--;
        }
    }
    cdom_node_format(&app_ui, app_count_node, app_count);
    cdom_sync(&app_ui);
}
