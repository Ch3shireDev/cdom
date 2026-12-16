/* app: your first CDOM component. The view is app.html, this is the logic.
 * `make` turns app.html into build/app.gen.h, which gives you APP_COUNT,
 * APP_INCREMENT (one name per id="...") and the node table app_template. */
#define CDOM_IMPLEMENTATION
#include "cdom.h"
#define APP_TEMPLATE_IMPLEMENTATION
#include "app.gen.h"

void app_init(void);
void app_frame(void);

static struct cdom_node app_nodes[APP_NODE_COUNT];     /* the DOM, as an array */
static struct cdom_shadow app_shadows[APP_NODE_COUNT]; /* what the browser has */
static unsigned char app_commands[512];                 /* changes for cdom.js */
static struct cdom_ui app_ui;
static unsigned int app_clicks;

/* Runs once, when the page loads (or when the device boots). */
void app_init(void)
{
    cdom_init(&app_ui, app_nodes, app_shadows, APP_NODE_COUNT, app_commands, sizeof app_commands);
    cdom_load_template(&app_ui, app_template, APP_NODE_COUNT);
    cdom_node_format(&app_ui, APP_COUNT, app_clicks); /* fills the %u in app.html */
    cdom_sync(&app_ui);
}

/* Runs every frame: handle events, update nodes, send the difference. */
void app_frame(void)
{
    struct cdom_event event;
    while (cdom_event_poll(&app_ui, &event)) {
        if (event.type == CDOM_EVENT_CLICK && event.node == APP_INCREMENT) {
            app_clicks++;
        }
    }
    cdom_node_format(&app_ui, APP_COUNT, app_clicks);
    cdom_sync(&app_ui);
}
