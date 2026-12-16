/*
 * cdom.h - a tiny frontend framework in ANSI C for embedded people.
 *
 * Single header, stb style. In exactly one translation unit:
 *
 *     #define CDOM_IMPLEMENTATION
 *     #include "cdom.h"
 *
 * Rules this file follows (and so should you):
 *   - ANSI C (C89). No //, no stdint.h, no bool, no inline.
 *   - No malloc, no libc. Only <stdarg.h>, which is freestanding.
 *   - No recursion. The tree is walked iteratively through
 *     parent / first_child / next_sibling indices.
 *   - No function pointers.
 *   - The user owns every byte: node pool, shadow pool, command buffer.
 *
 * Model:
 *   The DOM is an array of struct cdom_node. Write its fields directly
 *   (ui.node[i].hidden = 1, cdom_node_format(...)). cdom_sync() diffs the
 *   pool against a shadow copy and writes a binary command buffer that a
 *   small JavaScript shim (cdom.js) applies to the real DOM. Events are
 *   pushed by the shim into a queue and polled from C with
 *   cdom_event_poll(). The same pool can be rendered to HTML on a server
 *   or a microcontroller with cdom_render_chunk(), in chunks.
 *
 * Configuration (define before including):
 *   CDOM_TEXT_SIZE        bytes of text per node, including the NUL (<= 255)
 *   CDOM_EVENT_QUEUE      event queue length
 *   CDOM_MAX_COMPONENTS   runtime component registry size
 *   CDOM_MAX_INSTANCES    runtime component instance registry size
 *   CDOM_PARSE_DEPTH      runtime parser element nesting limit
 *   CDOM_COMPONENT_DEPTH  runtime parser component nesting limit
 *   CDOM_TINY             small defaults, no runtime parser (cdomc only)
 *   CDOM_ROM              qualifier for read-only data (AVR: PROGMEM)
 *   CDOM_ROM_BYTE(p)      read one byte of read-only data (AVR: pgm_read_byte)
 *   CDOM_ROM_TEMPLATE_READ(dst, src)  copy one template entry from ROM
 *   CDOM_WASM             add the exports used by cdom.js
 *   CDOM_ASSERT(c)        assertion; default records the line of the first
 *                         failure (see cdom_assert_line) and evaluates to 0,
 *                         so callers recover: if (!CDOM_ASSERT(x)) return;
 */
#ifndef CDOM_H
#define CDOM_H

#include <stdarg.h>

#ifdef CDOM_TINY
#ifndef CDOM_TEXT_SIZE
#define CDOM_TEXT_SIZE 8
#endif
#ifndef CDOM_EVENT_QUEUE
#define CDOM_EVENT_QUEUE 2
#endif
#endif

#ifndef CDOM_TEXT_SIZE
#define CDOM_TEXT_SIZE 32
#endif
#ifndef CDOM_EVENT_QUEUE
#define CDOM_EVENT_QUEUE 8
#endif
#ifndef CDOM_MAX_COMPONENTS
#define CDOM_MAX_COMPONENTS 8
#endif
#ifndef CDOM_MAX_INSTANCES
#define CDOM_MAX_INSTANCES 16
#endif
#ifndef CDOM_PARSE_DEPTH
#define CDOM_PARSE_DEPTH 16
#endif
#ifndef CDOM_COMPONENT_DEPTH
#define CDOM_COMPONENT_DEPTH 4
#endif
#ifndef CDOM_ROM
#define CDOM_ROM
#endif
#ifndef CDOM_ROM_BYTE
#define CDOM_ROM_BYTE(address) (*(const char *)(address))
#endif
#ifndef CDOM_ROM_TEMPLATE_READ
#define CDOM_ROM_TEMPLATE_READ(destination, source) (*(destination) = *(source))
#endif

#define CDOM_NONE 255

/* The one macro beyond configuration: an assertion that evaluates to 1 when
 * the condition holds. On failure it records the line and evaluates to 0;
 * every use is followed by an explicit recovery (NASA Power of 10, rule 5).
 * Override it before including to trap on your platform. */
#ifndef CDOM_ASSERT
#define CDOM_ASSERT(condition) ((condition) ? 1 : cdom_assert_failed(__LINE__))
#endif

enum cdom_tag {
    CDOM_TAG_FREE,
    CDOM_TAG_TEXT,
    CDOM_TAG_DIV,
    CDOM_TAG_SPAN,
    CDOM_TAG_P,
    CDOM_TAG_H1,
    CDOM_TAG_H2,
    CDOM_TAG_H3,
    CDOM_TAG_BUTTON,
    CDOM_TAG_INPUT,
    CDOM_TAG_LABEL,
    CDOM_TAG_SECTION,
    CDOM_TAG_HEADER,
    CDOM_TAG_FOOTER,
    CDOM_TAG_MAIN,
    CDOM_TAG_NAV,
    CDOM_TAG_UL,
    CDOM_TAG_OL,
    CDOM_TAG_LI,
    CDOM_TAG_A,
    CDOM_TAG_B,
    CDOM_TAG_I,
    CDOM_TAG_EM,
    CDOM_TAG_STRONG,
    CDOM_TAG_SMALL,
    CDOM_TAG_CODE,
    CDOM_TAG_PRE,
    CDOM_TAG_BR,
    CDOM_TAG_HR,
    CDOM_TAG_IMG,
    CDOM_TAG_COUNT
};

/* Event types double as the listen mask in cdom_node.events. */
enum cdom_event_type {
    CDOM_EVENT_NONE = 0,
    CDOM_EVENT_CLICK = 1,
    CDOM_EVENT_INPUT = 2
};

/*
 * Command buffer format, one byte per field, strings as length + bytes:
 *   CREATE   node events name_length name... attr_length attr...
 *   APPEND   parent child          (parent 255 = mount point)
 *   TEXT     node length bytes...  (input elements: the value)
 *   HIDDEN   node flag
 *   DISABLED node flag
 */
enum cdom_command {
    CDOM_COMMAND_END,
    CDOM_COMMAND_CREATE,
    CDOM_COMMAND_APPEND,
    CDOM_COMMAND_TEXT,
    CDOM_COMMAND_HIDDEN,
    CDOM_COMMAND_DISABLED
};

enum cdom_sync_flag {
    CDOM_SYNC_CREATED = 1,
    CDOM_SYNC_ATTACHED = 2
};

struct cdom_node {
    const char *attr;            /* static attributes, ROM, not NUL terminated */
    const char *format;          /* text format from the template, ROM */
    unsigned char attr_length;
    unsigned char format_length;
    unsigned char tag;           /* enum cdom_tag */
    unsigned char events;        /* mask of enum cdom_event_type */
    unsigned char parent;        /* CDOM_NONE for a root */
    unsigned char first_child;
    unsigned char next_sibling;
    unsigned char hidden;
    unsigned char disabled;
    unsigned char static_text;   /* 1: text is the format itself, read from ROM */
    char text[CDOM_TEXT_SIZE];   /* rendered text; for <input> the value */
};

struct cdom_shadow {
    unsigned char sync;          /* enum cdom_sync_flag */
    unsigned char hidden;
    unsigned char disabled;
    char text[CDOM_TEXT_SIZE];
};

/* One entry of a cdomc-generated table. Links are relative to the table. */
struct cdom_template_node {
    const char *attr;
    const char *format;
    unsigned char attr_length;
    unsigned char format_length;
    unsigned char tag;
    unsigned char events;
    unsigned char parent;
    unsigned char first_child;
    unsigned char next_sibling;
    unsigned char hidden;
    unsigned char disabled;
};

struct cdom_event {
    unsigned char type;
    unsigned char node;
};

struct cdom_attribute {
    const char *name;
    const char *value;
    unsigned int name_length;
    unsigned int value_length;
};

struct cdom_render {
    unsigned char node;
    unsigned char phase;
    unsigned int offset;
};

#ifndef CDOM_TINY
struct cdom_component {
    const char *name;
    const char *source;
};

struct cdom_instance {
    const char *name;            /* value of id='...' on the component tag */
    unsigned char name_length;
    unsigned char base;          /* first node of the instance */
    unsigned char count;         /* nodes in the instance */
    unsigned char depth;         /* 1 = used directly by the loaded template */
};
#endif

struct cdom_ui {
    struct cdom_node *node;
    struct cdom_shadow *shadow;
    unsigned char *command;
    unsigned int command_size;
    unsigned int command_length;
    unsigned char capacity;
    unsigned char count;
    unsigned char root;          /* first top level node, roots are siblings */
    unsigned char event_head;
    unsigned char event_count;
    struct cdom_event event[CDOM_EVENT_QUEUE];
#ifndef CDOM_TINY
    unsigned char component_count;
    unsigned char instance_count;
    struct cdom_component component[CDOM_MAX_COMPONENTS];
    struct cdom_instance instance[CDOM_MAX_INSTANCES];
    const char *error;           /* why cdom_load_string failed */
    unsigned int error_position;
#endif
};

int cdom_assert_failed(unsigned int line);
unsigned int cdom_assert_line(void);
unsigned int cdom_assert_count(void);
void cdom_init(struct cdom_ui *ui, struct cdom_node *nodes, struct cdom_shadow *shadows,
               unsigned int capacity, unsigned char *command, unsigned int command_size);
unsigned int cdom_node_add(struct cdom_ui *ui, unsigned int parent, unsigned int tag);
unsigned int cdom_load_template(struct cdom_ui *ui, const struct cdom_template_node *table,
                                unsigned int count);
void cdom_node_format(struct cdom_ui *ui, unsigned int node, ...);
void cdom_node_set_text(struct cdom_ui *ui, unsigned int node, const char *text);
unsigned int cdom_format(char *out, unsigned int size, const char *format, ...);
unsigned int cdom_text_length(const char *text);
int cdom_sync(struct cdom_ui *ui);
int cdom_event_push(struct cdom_ui *ui, unsigned int type, unsigned int node);
int cdom_event_poll(struct cdom_ui *ui, struct cdom_event *event);
void cdom_input_set(struct cdom_ui *ui, unsigned int node, const char *text, unsigned int length);
int cdom_attr_next(const char *attr, unsigned int length, unsigned int *position,
                   struct cdom_attribute *attribute);
const char *cdom_tag_name(unsigned int tag, unsigned int *length);
void cdom_render_begin(const struct cdom_ui *ui, struct cdom_render *state);
unsigned int cdom_render_chunk(const struct cdom_ui *ui, struct cdom_render *state, char *out,
                               unsigned int size);

#ifndef CDOM_TINY
int cdom_component_add(struct cdom_ui *ui, const char *name, const char *source);
unsigned int cdom_load_string(struct cdom_ui *ui, const char *source);
unsigned int cdom_node_find(const struct cdom_ui *ui, const char *id);
unsigned int cdom_instance_find(const struct cdom_ui *ui, const char *id);
#endif

#ifdef CDOM_WASM
void cdom_wasm_bind(struct cdom_ui *ui);
unsigned char *cdom_wasm_commands(void);
unsigned int cdom_wasm_command_length(void);
char *cdom_wasm_input_buffer(void);
unsigned int cdom_wasm_input_size(void);
char *cdom_wasm_node_text(unsigned int node);
void cdom_wasm_event(unsigned int type, unsigned int node);
void cdom_wasm_input(unsigned int node, unsigned int length);
#endif

#endif /* CDOM_H */

/* ======================================================================== */

#ifdef CDOM_IMPLEMENTATION
#ifndef CDOM_IMPLEMENTATION_DONE
#define CDOM_IMPLEMENTATION_DONE

/* Tag names, NUL separated, indexed by enum cdom_tag. */
static const char cdom_tag_names[] CDOM_ROM =
    "\0#text\0div\0span\0p\0h1\0h2\0h3\0button\0input\0label\0section\0header\0footer"
    "\0main\0nav\0ul\0ol\0li\0a\0b\0i\0em\0strong\0small\0code\0pre\0br\0hr\0img";

#ifdef CDOM_WASM
static struct cdom_ui *cdom_wasm_ui; /* set by cdom_init, the ui cdom.js talks to */
#endif

static unsigned int cdom_assert_first_line;
static unsigned int cdom_assert_failures;

/* Records the first failed assertion; always returns 0 so the caller recovers. */
int cdom_assert_failed(unsigned int line)
{
    if (cdom_assert_failures == 0) {
        cdom_assert_first_line = line;
    }
    if (cdom_assert_failures < 65535u) {
        cdom_assert_failures++;
    }
    return 0;
}

/* Line in cdom.h of the first failed assertion, 0 if none failed. */
unsigned int cdom_assert_line(void)
{
    return cdom_assert_first_line;
}

unsigned int cdom_assert_count(void)
{
    return cdom_assert_failures;
}

static int cdom_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int cdom_is_void(unsigned int tag)
{
    return tag == CDOM_TAG_INPUT || tag == CDOM_TAG_BR || tag == CDOM_TAG_HR || tag == CDOM_TAG_IMG;
}

/* Compare a ROM span with a NUL terminated RAM string. */
static int cdom_rom_equal(const char *rom, unsigned int length, const char *ram)
{
    unsigned int i;
    for (i = 0; i < length; i++) {
        if (ram[i] == 0 || CDOM_ROM_BYTE(rom + i) != ram[i]) {
            return 0;
        }
    }
    return ram[length] == 0;
}

/* Decode &amp; &lt; &gt; &quot; at format[i]. Returns bytes consumed (0 if none). */
static unsigned int cdom_entity(const char *format, unsigned int i, unsigned int length, char *out)
{
    static const char names[] CDOM_ROM = "&amp;\0&lt;\0&gt;\0&quot;\0";
    static const char values[] CDOM_ROM = "&<>\"";
    unsigned int entry = 0;
    unsigned int offset = 0;
    unsigned int n;
    while (entry < 4) {
        for (n = 0; CDOM_ROM_BYTE(names + offset + n); n++) {
            if (i + n >= length || CDOM_ROM_BYTE(format + i + n) != CDOM_ROM_BYTE(names + offset + n)) {
                break;
            }
        }
        if (CDOM_ROM_BYTE(names + offset + n) == 0) {
            *out = CDOM_ROM_BYTE(values + entry);
            return n;
        }
        while (CDOM_ROM_BYTE(names + offset)) {
            offset++;
        }
        offset++;
        entry++;
    }
    return 0;
}

/* A format without conversions is static: it stays in ROM and costs no RAM. */
static int cdom_format_is_static(const char *format, unsigned int length)
{
    unsigned int i;
    for (i = 0; i < length; i++) {
        if (CDOM_ROM_BYTE(format + i) == '%') {
            return 0;
        }
    }
    return length > 0;
}

/* format_in_rom: 1 for template formats (CDOM_ROM_BYTE), 0 for C strings. */
static unsigned int cdom_format_va(char *out, unsigned int size, const char *format,
                                   unsigned int format_length, int format_in_rom, va_list args)
{
    unsigned int i = 0;
    unsigned int n = 0;
    unsigned int skip;
    unsigned int digit_count;
    unsigned int base;
    unsigned long number;
    int is_long;
    int negative;
    const char *string;
    char digits[sizeof(unsigned long) * 3];
    char c;

    if (!CDOM_ASSERT(out != 0) || size == 0) {
        return 0;
    }
    if (format == 0) {
        format_length = 0;
    }
    while (i < format_length) {
        c = format_in_rom ? CDOM_ROM_BYTE(format + i) : format[i];
        i++;
        if (c == 0) {
            break;
        }
        if (c == '&' && format_in_rom) {
            skip = cdom_entity(format, i - 1, format_length, &c);
            i += skip ? skip - 1 : 0;
        }
        if (c != '%' || i >= format_length) {
            if (n + 1 < size) {
                out[n++] = c;
            }
            continue;
        }
        c = format_in_rom ? CDOM_ROM_BYTE(format + i) : format[i];
        i++;
        is_long = 0;
        if (c == 'l' && i < format_length) {
            is_long = 1;
            c = format_in_rom ? CDOM_ROM_BYTE(format + i) : format[i];
            i++;
        }
        if (c == 's') {
            string = va_arg(args, const char *);
            while (string && *string && n + 1 < size) {
                out[n++] = *string++;
            }
        } else if (c == 'c') {
            c = (char)va_arg(args, int);
            if (n + 1 < size) {
                out[n++] = c;
            }
        } else if (c == 'd' || c == 'u' || c == 'x') {
            negative = 0;
            base = (c == 'x') ? 16 : 10;
            if (c == 'd') {
                long value = is_long ? va_arg(args, long) : (long)va_arg(args, int);
                if (value < 0) {
                    negative = 1;
                    number = (unsigned long)(-(value + 1)) + 1;
                } else {
                    number = (unsigned long)value;
                }
            } else {
                number = is_long ? va_arg(args, unsigned long) : (unsigned long)va_arg(args, unsigned int);
            }
            digit_count = 0;
            do {
                c = (char)(number % base);
                digits[digit_count++] = (char)(c < 10 ? '0' + c : 'a' + c - 10);
                number /= base;
            } while (number);
            if (negative && n + 1 < size) {
                out[n++] = '-';
            }
            while (digit_count) {
                digit_count--;
                if (n + 1 < size) {
                    out[n++] = digits[digit_count];
                }
            }
        } else if (n + 1 < size) {
            out[n++] = c; /* %% and anything unknown */
        }
    }
    if (!CDOM_ASSERT(n < size)) {
        n = size - 1;
    }
    out[n] = 0;
    return n;
}

/* Next node in pre-order. Roots are chained as siblings. */
static unsigned int cdom_next(const struct cdom_ui *ui, unsigned int index)
{
    unsigned int steps;
    if (!CDOM_ASSERT(index < ui->count)) {
        return CDOM_NONE;
    }
    if (ui->node[index].first_child != CDOM_NONE) {
        return ui->node[index].first_child;
    }
    for (steps = 0; index != CDOM_NONE && CDOM_ASSERT(steps < ui->count && index < ui->count); steps++) {
        if (ui->node[index].next_sibling != CDOM_NONE) {
            return ui->node[index].next_sibling;
        }
        index = ui->node[index].parent;
    }
    return CDOM_NONE;
}

/* Last sibling in the chain starting at first, bounded by the pool. */
static unsigned int cdom_last_sibling(const struct cdom_ui *ui, unsigned int first)
{
    unsigned int steps;
    for (steps = 0; ui->node[first].next_sibling != CDOM_NONE; steps++) {
        if (!CDOM_ASSERT(steps < ui->count && ui->node[first].next_sibling < ui->count)) {
            break;
        }
        first = ui->node[first].next_sibling;
    }
    return first;
}

const char *cdom_tag_name(unsigned int tag, unsigned int *length)
{
    const char *name = cdom_tag_names;
    unsigned int n = 0;
    if (!CDOM_ASSERT(tag < CDOM_TAG_COUNT)) {
        tag = CDOM_TAG_FREE;
    }
    while (tag) {
        while (CDOM_ROM_BYTE(name)) {
            name++;
        }
        name++;
        tag--;
    }
    while (CDOM_ROM_BYTE(name + n)) {
        n++;
    }
    *length = n;
    return name;
}

unsigned int cdom_text_length(const char *text)
{
    unsigned int n = 0;
    while (text[n]) {
        n++;
    }
    return n;
}

void cdom_init(struct cdom_ui *ui, struct cdom_node *nodes, struct cdom_shadow *shadows,
               unsigned int capacity, unsigned char *command, unsigned int command_size)
{
    unsigned int i;
    if (!CDOM_ASSERT(nodes != 0) || !CDOM_ASSERT(command != 0 || command_size == 0)) {
        capacity = 0;
        command_size = 0;
    }
#ifdef CDOM_WASM
    cdom_wasm_ui = ui; /* the last initialized ui is the one cdom.js drives */
#endif
    ui->node = nodes;
    ui->shadow = shadows;
    ui->command = command;
    ui->command_size = command_size;
    ui->command_length = 0;
    ui->capacity = (unsigned char)(capacity > 254 ? 254 : capacity);
    ui->count = 0;
    ui->root = CDOM_NONE;
    ui->event_head = 0;
    ui->event_count = 0;
    for (i = 0; i < ui->capacity; i++) {
        nodes[i].tag = CDOM_TAG_FREE;
        if (shadows) {
            shadows[i].sync = 0;
        }
    }
#ifndef CDOM_TINY
    ui->component_count = 0;
    ui->instance_count = 0;
    ui->error = 0;
    ui->error_position = 0;
#endif
}

unsigned int cdom_node_add(struct cdom_ui *ui, unsigned int parent, unsigned int tag)
{
    unsigned int index;
    unsigned int last;
    struct cdom_node *node;

    if (!CDOM_ASSERT(parent == CDOM_NONE || parent < ui->count) || !CDOM_ASSERT(tag < CDOM_TAG_COUNT)) {
        return CDOM_NONE;
    }
    if (ui->count >= ui->capacity) {
        return CDOM_NONE;
    }
    index = ui->count++;
    node = &ui->node[index];
    node->attr = 0;
    node->format = 0;
    node->attr_length = 0;
    node->format_length = 0;
    node->tag = (unsigned char)tag;
    node->events = 0;
    if (tag == CDOM_TAG_BUTTON) {
        node->events = CDOM_EVENT_CLICK;
    }
    if (tag == CDOM_TAG_INPUT) {
        node->events = CDOM_EVENT_INPUT;
    }
    node->parent = (unsigned char)parent;
    node->first_child = CDOM_NONE;
    node->next_sibling = CDOM_NONE;
    node->hidden = 0;
    node->disabled = 0;
    node->static_text = 0;
    node->text[0] = 0;
    if (ui->shadow) {
        ui->shadow[index].sync = 0;
    }

    last = (parent == CDOM_NONE) ? ui->root : ui->node[parent].first_child;
    if (last == CDOM_NONE) {
        if (parent == CDOM_NONE) {
            ui->root = (unsigned char)index;
        } else {
            ui->node[parent].first_child = (unsigned char)index;
        }
        return index;
    }
    last = cdom_last_sibling(ui, last);
    ui->node[last].next_sibling = (unsigned char)index;
    return index;
}

unsigned int cdom_load_template(struct cdom_ui *ui, const struct cdom_template_node *table,
                                unsigned int count)
{
    struct cdom_template_node entry;
    struct cdom_node *node;
    unsigned int base = ui->count;
    unsigned int i;
    unsigned int last;

    if (!CDOM_ASSERT(table != 0) || count == 0 || count > (unsigned int)ui->capacity - base) {
        return CDOM_NONE;
    }
    for (i = 0; i < count; i++) {
        CDOM_ROM_TEMPLATE_READ(&entry, &table[i]);
        if (!CDOM_ASSERT(entry.tag < CDOM_TAG_COUNT) ||
            !CDOM_ASSERT((entry.parent == CDOM_NONE || entry.parent < count) &&
                         (entry.first_child == CDOM_NONE || entry.first_child < count) &&
                         (entry.next_sibling == CDOM_NONE || entry.next_sibling < count))) {
            return CDOM_NONE; /* a corrupt table; the pool is left untouched */
        }
        node = &ui->node[base + i];
        node->attr = entry.attr;
        node->format = entry.format;
        node->attr_length = entry.attr_length;
        node->format_length = entry.format_length;
        node->tag = entry.tag;
        node->events = entry.events;
        node->parent = (unsigned char)(entry.parent == CDOM_NONE ? CDOM_NONE : entry.parent + base);
        node->first_child = (unsigned char)(entry.first_child == CDOM_NONE ? CDOM_NONE : entry.first_child + base);
        node->next_sibling = (unsigned char)(entry.next_sibling == CDOM_NONE ? CDOM_NONE : entry.next_sibling + base);
        node->hidden = entry.hidden;
        node->disabled = entry.disabled;
        node->static_text = (unsigned char)cdom_format_is_static(entry.format, entry.format_length);
        node->text[0] = 0;
        if (ui->shadow) {
            ui->shadow[base + i].sync = 0;
        }
    }
    ui->count = (unsigned char)(base + count);

    /* Entry 0 is the first root of the template; its roots are already chained. */
    if (ui->root == CDOM_NONE) {
        ui->root = (unsigned char)base;
    } else {
        last = cdom_last_sibling(ui, ui->root);
        ui->node[last].next_sibling = (unsigned char)base;
    }
    return base;
}

void cdom_node_format(struct cdom_ui *ui, unsigned int index, ...)
{
    va_list args;
    struct cdom_node *node;
    if (!CDOM_ASSERT(index < ui->count)) {
        return;
    }
    node = &ui->node[index];
    if (!CDOM_ASSERT(node->tag != CDOM_TAG_FREE)) {
        return;
    }
    node->static_text = 0;
    va_start(args, index);
    cdom_format_va(node->text, CDOM_TEXT_SIZE, node->format, node->format_length, 1, args);
    va_end(args);
}

void cdom_node_set_text(struct cdom_ui *ui, unsigned int index, const char *text)
{
    unsigned int n = 0;
    if (!CDOM_ASSERT(index < ui->count) || !CDOM_ASSERT(text != 0)) {
        return;
    }
    ui->node[index].static_text = 0;
    while (text[n] && n + 1 < CDOM_TEXT_SIZE) {
        ui->node[index].text[n] = text[n];
        n++;
    }
    ui->node[index].text[n] = 0;
}

unsigned int cdom_format(char *out, unsigned int size, const char *format, ...)
{
    va_list args;
    unsigned int n;
    va_start(args, format);
    n = cdom_format_va(out, size, format, (unsigned int)-1, 0, args);
    va_end(args);
    return n;
}

int cdom_sync(struct cdom_ui *ui)
{
    struct cdom_node *node;
    struct cdom_shadow *shadow;
    unsigned char *out = ui->command;
    const char *name;
    unsigned int name_length;
    unsigned int length;
    unsigned int index;
    unsigned int skip;
    unsigned int i;
    unsigned int steps;
    char c;

    ui->command_length = 0;
    if (!CDOM_ASSERT(out != 0 || ui->command_size == 0) || !CDOM_ASSERT(ui->shadow != 0)) {
        return 0; /* no shadow pool: an SSR-only ui cannot sync */
    }

    /* 1. create every element the shim has not seen */
    for (index = 0; index < ui->count; index++) {
        node = &ui->node[index];
        shadow = &ui->shadow[index];
        if (node->tag == CDOM_TAG_FREE || (shadow->sync & CDOM_SYNC_CREATED)) {
            continue;
        }
        name = cdom_tag_name(node->tag, &name_length);
        length = node->static_text ? 3 + node->format_length : 0;
        if (ui->command_length + 5 + name_length + node->attr_length + length > ui->command_size) {
            return 1;
        }
        out[ui->command_length++] = CDOM_COMMAND_CREATE;
        out[ui->command_length++] = (unsigned char)index;
        out[ui->command_length++] = node->events;
        out[ui->command_length++] = (unsigned char)name_length;
        for (i = 0; i < name_length; i++) {
            out[ui->command_length++] = (unsigned char)CDOM_ROM_BYTE(name + i);
        }
        out[ui->command_length++] = node->attr_length;
        for (i = 0; i < node->attr_length; i++) {
            out[ui->command_length++] = (unsigned char)CDOM_ROM_BYTE(node->attr + i);
        }
        if (node->static_text) {
            /* TEXT node length, then the format with entities decoded */
            out[ui->command_length++] = CDOM_COMMAND_TEXT;
            out[ui->command_length++] = (unsigned char)index;
            length = ui->command_length++;
            for (i = 0; i < node->format_length; i++) {
                c = CDOM_ROM_BYTE(node->format + i);
                if (c == '&') {
                    skip = cdom_entity(node->format, i, node->format_length, &c);
                    i += skip ? skip - 1 : 0;
                }
                out[ui->command_length++] = (unsigned char)c;
            }
            out[length] = (unsigned char)(ui->command_length - length - 1);
        }
        shadow->sync = CDOM_SYNC_CREATED;
        shadow->hidden = 0;
        shadow->disabled = 0;
        shadow->text[0] = 0;
    }

    /* 2. attach in tree order, so siblings end up in order */
    index = ui->root;
    for (steps = 0; index != CDOM_NONE && CDOM_ASSERT(steps < ui->count); steps++) {
        shadow = &ui->shadow[index];
        if (!(shadow->sync & CDOM_SYNC_ATTACHED)) {
            if (ui->command_length + 3 > ui->command_size) {
                return 1;
            }
            out[ui->command_length++] = CDOM_COMMAND_APPEND;
            out[ui->command_length++] = ui->node[index].parent;
            out[ui->command_length++] = (unsigned char)index;
            shadow->sync |= CDOM_SYNC_ATTACHED;
        }
        index = cdom_next(ui, index);
    }

    /* 3. diff state */
    for (index = 0; index < ui->count; index++) {
        node = &ui->node[index];
        shadow = &ui->shadow[index];
        if (node->tag == CDOM_TAG_FREE) {
            continue;
        }
        if (node->hidden != shadow->hidden) {
            if (ui->command_length + 3 > ui->command_size) {
                return 1;
            }
            out[ui->command_length++] = CDOM_COMMAND_HIDDEN;
            out[ui->command_length++] = (unsigned char)index;
            out[ui->command_length++] = node->hidden;
            shadow->hidden = node->hidden;
        }
        if (node->disabled != shadow->disabled) {
            if (ui->command_length + 3 > ui->command_size) {
                return 1;
            }
            out[ui->command_length++] = CDOM_COMMAND_DISABLED;
            out[ui->command_length++] = (unsigned char)index;
            out[ui->command_length++] = node->disabled;
            shadow->disabled = node->disabled;
        }
        for (i = 0; node->text[i] && node->text[i] == shadow->text[i]; i++) {
        }
        if (node->text[i] != shadow->text[i]) {
            length = cdom_text_length(node->text);
            if (ui->command_length + 3 + length > ui->command_size) {
                return 1;
            }
            out[ui->command_length++] = CDOM_COMMAND_TEXT;
            out[ui->command_length++] = (unsigned char)index;
            out[ui->command_length++] = (unsigned char)length;
            for (i = 0; i <= length; i++) {
                if (i < length) {
                    out[ui->command_length++] = (unsigned char)node->text[i];
                }
                shadow->text[i] = node->text[i];
            }
        }
    }
    (void)CDOM_ASSERT(ui->command_length <= ui->command_size);
    return 0;
}

int cdom_event_push(struct cdom_ui *ui, unsigned int type, unsigned int node)
{
    unsigned int slot;
    if (!CDOM_ASSERT(node < ui->count) || !CDOM_ASSERT(ui->event_count <= CDOM_EVENT_QUEUE)) {
        return 0;
    }
    if (ui->event_count == CDOM_EVENT_QUEUE) {
        return 0; /* full: the event is dropped */
    }
    slot = (ui->event_head + ui->event_count) % CDOM_EVENT_QUEUE;
    ui->event[slot].type = (unsigned char)type;
    ui->event[slot].node = (unsigned char)node;
    ui->event_count++;
    return 1;
}

int cdom_event_poll(struct cdom_ui *ui, struct cdom_event *event)
{
    if (!CDOM_ASSERT(ui->event_count <= CDOM_EVENT_QUEUE && ui->event_head < CDOM_EVENT_QUEUE)) {
        ui->event_count = 0;
        ui->event_head = 0;
    }
    if (ui->event_count == 0) {
        event->type = CDOM_EVENT_NONE;
        event->node = CDOM_NONE;
        return 0;
    }
    *event = ui->event[ui->event_head];
    ui->event_head = (unsigned char)((ui->event_head + 1) % CDOM_EVENT_QUEUE);
    ui->event_count--;
    return 1;
}

/* The shim writes the value into the node and into the shadow, so the
 * next cdom_sync() does not echo it back. */
void cdom_input_set(struct cdom_ui *ui, unsigned int index, const char *text, unsigned int length)
{
    unsigned int i;
    if (!CDOM_ASSERT(index < ui->count) || !CDOM_ASSERT(text != 0 || length == 0)) {
        return;
    }
    if (length > CDOM_TEXT_SIZE - 1) {
        length = CDOM_TEXT_SIZE - 1;
    }
    for (i = 0; i < length; i++) {
        ui->node[index].text[i] = text[i];
    }
    ui->node[index].text[length] = 0;
    if (ui->shadow) {
        for (i = 0; i <= length; i++) {
            ui->shadow[index].text[i] = ui->node[index].text[i];
        }
    }
    cdom_event_push(ui, CDOM_EVENT_INPUT, index);
}

int cdom_attr_next(const char *attr, unsigned int length, unsigned int *position,
                   struct cdom_attribute *attribute)
{
    unsigned int p = *position;
    char c;
    char quote;

    if (attr == 0 || !CDOM_ASSERT(p <= length)) {
        return 0;
    }

    while (p < length && (cdom_is_space(CDOM_ROM_BYTE(attr + p)) || CDOM_ROM_BYTE(attr + p) == '/')) {
        p++;
    }
    if (p >= length) {
        *position = p;
        return 0;
    }
    attribute->name = attr + p;
    attribute->value = 0;
    attribute->value_length = 0;
    while (p < length) {
        c = CDOM_ROM_BYTE(attr + p);
        if (cdom_is_space(c) || c == '=' || c == '/' || c == '>') {
            break;
        }
        p++;
    }
    attribute->name_length = (unsigned int)(attr + p - attribute->name);
    while (p < length && cdom_is_space(CDOM_ROM_BYTE(attr + p))) {
        p++;
    }
    if (p < length && CDOM_ROM_BYTE(attr + p) == '=') {
        p++;
        while (p < length && cdom_is_space(CDOM_ROM_BYTE(attr + p))) {
            p++;
        }
        quote = (p < length) ? CDOM_ROM_BYTE(attr + p) : 0;
        if (quote == '"' || quote == '\'') {
            p++;
            attribute->value = attr + p;
            while (p < length && CDOM_ROM_BYTE(attr + p) != quote) {
                p++;
            }
            attribute->value_length = (unsigned int)(attr + p - attribute->value);
            if (p < length) {
                p++;
            }
        } else {
            attribute->value = attr + p;
            while (p < length && !cdom_is_space(CDOM_ROM_BYTE(attr + p))) {
                p++;
            }
            attribute->value_length = (unsigned int)(attr + p - attribute->value);
        }
    }
    *position = p;
    return attribute->name_length > 0;
}

/* ------------------------------------------------------------------------ */
/* Server side rendering: resumable, writes as much as fits into out.       */

enum cdom_render_phase {
    CDOM_RENDER_OPEN,
    CDOM_RENDER_NAME,
    CDOM_RENDER_ID,
    CDOM_RENDER_ATTR,
    CDOM_RENDER_HIDDEN,
    CDOM_RENDER_DISABLED,
    CDOM_RENDER_VALUE,
    CDOM_RENDER_VALUE_TEXT,
    CDOM_RENDER_VALUE_END,
    CDOM_RENDER_OPEN_END,
    CDOM_RENDER_TEXT,
    CDOM_RENDER_CHILDREN,
    CDOM_RENDER_CLOSE,
    CDOM_RENDER_CLOSE_NAME,
    CDOM_RENDER_CLOSE_END,
    CDOM_RENDER_NEXT
};

/* Markup pieces of the renderer, in ROM so they cost no RAM on AVR. */
static const char cdom_markup_open[] CDOM_ROM = "<";
static const char cdom_markup_close[] CDOM_ROM = "</";
static const char cdom_markup_end[] CDOM_ROM = ">";
static const char cdom_markup_quote[] CDOM_ROM = "\"";
static const char cdom_markup_hidden[] CDOM_ROM = " hidden";
static const char cdom_markup_disabled[] CDOM_ROM = " disabled";
static const char cdom_markup_value[] CDOM_ROM = " value=\"";
static const char cdom_markup_id[] CDOM_ROM = " data-cdom=\"";
static const char cdom_markup_entities[] CDOM_ROM = "&amp;&lt;&gt;&quot;";

enum cdom_piece_mode {
    CDOM_PIECE_RAM,
    CDOM_PIECE_ROM,
    CDOM_PIECE_ESCAPED
};

/* Emit source[0..length) from state->offset on. Returns 1 when the piece is
 * complete, 0 when out is full (state->offset remembers where to resume). */
static int cdom_render_piece(struct cdom_render *state, char *out, unsigned int size,
                             unsigned int *written, const char *source, unsigned int length,
                             unsigned int mode)
{
    unsigned int i;
    unsigned int j;
    unsigned int k = 0;
    unsigned int count;
    unsigned int entity;
    char c;

    if (!CDOM_ASSERT(*written <= size) || !CDOM_ASSERT(source != 0 || length == 0)) {
        return 1;
    }
    for (i = 0; i < length; i++) {
        c = (mode == CDOM_PIECE_ROM) ? CDOM_ROM_BYTE(source + i) : source[i];
        if (c == 0) {
            break;
        }
        entity = 0; /* offset + 1 into cdom_markup_entities, 0 = none */
        count = 1;
        if (mode == CDOM_PIECE_ESCAPED) {
            if (c == '&') {
                entity = 1;
                count = 5;
            }
            if (c == '<') {
                entity = 6;
                count = 4;
            }
            if (c == '>') {
                entity = 10;
                count = 4;
            }
            if (c == '"') {
                entity = 14;
                count = 6;
            }
        }
        for (j = 0; j < count; j++, k++) {
            if (k < state->offset) {
                continue;
            }
            if (*written >= size) {
                state->offset = k;
                return 0;
            }
            out[(*written)++] = entity ? CDOM_ROM_BYTE(cdom_markup_entities + entity - 1 + j) : c;
        }
    }
    state->offset = 0;
    return 1;
}

/* Static attributes minus the ones CDOM owns (id, hidden, disabled). */
static int cdom_render_attributes(struct cdom_render *state, char *out, unsigned int size,
                                  unsigned int *written, const struct cdom_node *node)
{
    struct cdom_attribute attribute;
    unsigned int position = 0;
    unsigned int k = 0;
    unsigned int i;
    unsigned int total;
    char c;

    while (cdom_attr_next(node->attr, node->attr_length, &position, &attribute)) {
        if (cdom_rom_equal(attribute.name, attribute.name_length, "id") ||
            cdom_rom_equal(attribute.name, attribute.name_length, "hidden") ||
            cdom_rom_equal(attribute.name, attribute.name_length, "disabled")) {
            continue;
        }
        /* " name" + optional "=\"value\"" */
        total = 1 + attribute.name_length + (attribute.value ? attribute.value_length + 3 : 0);
        for (i = 0; i < total; i++, k++) {
            if (k < state->offset) {
                continue;
            }
            if (i == 0) {
                c = ' ';
            } else if (i <= attribute.name_length) {
                c = CDOM_ROM_BYTE(attribute.name + i - 1);
            } else if (i == attribute.name_length + 1) {
                c = '=';
            } else if (i == attribute.name_length + 2 || i == total - 1) {
                c = '"';
            } else {
                c = CDOM_ROM_BYTE(attribute.value + i - attribute.name_length - 3);
                if (c == '"') {
                    c = '\'';
                }
            }
            if (*written >= size) {
                state->offset = k;
                return 0;
            }
            out[(*written)++] = c;
        }
    }
    state->offset = 0;
    return 1;
}

void cdom_render_begin(const struct cdom_ui *ui, struct cdom_render *state)
{
    state->node = ui->root;
    state->phase = CDOM_RENDER_OPEN;
    state->offset = 0;
}

unsigned int cdom_render_chunk(const struct cdom_ui *ui, struct cdom_render *state, char *out,
                               unsigned int size)
{
    const struct cdom_node *node;
    const char *name;
    unsigned int name_length;
    unsigned int written = 0;
    unsigned int number_length;
    int done;
    int is_text;
    int is_input;
    int is_void;
    char number[20];

    if (!CDOM_ASSERT(out != 0 || size == 0)) {
        return 0;
    }
    while (state->node != CDOM_NONE) {
        if (!CDOM_ASSERT(state->node < ui->count && state->phase <= CDOM_RENDER_NEXT)) {
            state->node = CDOM_NONE;
            break;
        }
        node = &ui->node[state->node];
        is_text = node->tag == CDOM_TAG_TEXT;
        is_input = node->tag == CDOM_TAG_INPUT;
        is_void = is_text || cdom_is_void(node->tag);
        done = 1;
        switch (state->phase) {
        case CDOM_RENDER_OPEN:
            if (!is_text) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_open, 1, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_NAME:
        case CDOM_RENDER_CLOSE_NAME:
            if (!is_text && (state->phase == CDOM_RENDER_NAME || !is_void)) {
                name = cdom_tag_name(node->tag, &name_length);
                done = cdom_render_piece(state, out, size, &written, name, name_length, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_ID:
            if (!is_text) {
                for (number_length = 0; number_length < 12; number_length++) {
                    number[number_length] = CDOM_ROM_BYTE(cdom_markup_id + number_length);
                }
                /* node index, at most 3 digits; no formatter call to keep the stack flat */
                if (state->node >= 100) {
                    number[number_length++] = (char)('0' + state->node / 100);
                }
                if (state->node >= 10) {
                    number[number_length++] = (char)('0' + state->node / 10 % 10);
                }
                number[number_length++] = (char)('0' + state->node % 10);
                number[number_length++] = '"';
                done = cdom_render_piece(state, out, size, &written, number, number_length, CDOM_PIECE_RAM);
            }
            break;
        case CDOM_RENDER_ATTR:
            if (!is_text && node->attr_length) {
                done = cdom_render_attributes(state, out, size, &written, node);
            }
            break;
        case CDOM_RENDER_HIDDEN:
            if (!is_text && node->hidden) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_hidden, 7, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_DISABLED:
            if (!is_text && node->disabled) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_disabled, 9, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_VALUE:
            if (is_input) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_value, 8, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_VALUE_TEXT:
            if (is_input) {
                done = cdom_render_piece(state, out, size, &written, node->text, CDOM_TEXT_SIZE, CDOM_PIECE_ESCAPED);
            }
            break;
        case CDOM_RENDER_VALUE_END:
            if (is_input) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_quote, 1, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_OPEN_END:
            if (!is_text) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_end, 1, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_TEXT:
            if (!is_input && node->static_text) {
                done = cdom_render_piece(state, out, size, &written, node->format, node->format_length, CDOM_PIECE_ROM);
            } else if (!is_input) {
                done = cdom_render_piece(state, out, size, &written, node->text, CDOM_TEXT_SIZE, CDOM_PIECE_ESCAPED);
            }
            break;
        case CDOM_RENDER_CHILDREN:
            if (!is_void && node->first_child != CDOM_NONE) {
                state->node = node->first_child;
                state->phase = CDOM_RENDER_OPEN;
                continue;
            }
            break;
        case CDOM_RENDER_CLOSE:
            if (!is_void) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_close, 2, CDOM_PIECE_ROM);
            }
            break;
        case CDOM_RENDER_CLOSE_END:
            if (!is_void) {
                done = cdom_render_piece(state, out, size, &written, cdom_markup_end, 1, CDOM_PIECE_ROM);
            }
            break;
        default: /* CDOM_RENDER_NEXT */
            if (node->next_sibling != CDOM_NONE) {
                state->node = node->next_sibling;
                state->phase = CDOM_RENDER_OPEN;
            } else {
                state->node = node->parent; /* CDOM_NONE after the last root */
                state->phase = CDOM_RENDER_CLOSE;
            }
            continue;
        }
        if (!done) {
            return written;
        }
        state->phase++;
    }
    (void)CDOM_ASSERT(written <= size);
    return written;
}

/* ------------------------------------------------------------------------ */
/* Runtime template parser.                                                 */

#ifndef CDOM_TINY

struct cdom_parse_frame {
    const char *source;
    unsigned int position;
    const char *bind;            /* attributes of the component tag */
    unsigned int bind_length;
    unsigned int bind_position;  /* next attribute to bind to a lone %s */
    unsigned char instance;
};

int cdom_component_add(struct cdom_ui *ui, const char *name, const char *source)
{
    if (!CDOM_ASSERT(name != 0 && source != 0) || ui->component_count >= CDOM_MAX_COMPONENTS) {
        return 0;
    }
    ui->component[ui->component_count].name = name;
    ui->component[ui->component_count].source = source;
    ui->component_count++;
    return 1;
}

static unsigned int cdom_parse_fail(struct cdom_ui *ui, const char *error, unsigned int position)
{
    ui->error = error;
    ui->error_position = position;
    return CDOM_NONE;
}

/*
 * Parse an HTML-ish template into the pool. Rules:
 *   - known tags only (see enum cdom_tag), <!-- comments -->
 *   - <c-name ...> expands the component registered as "name" in place,
 *     its id='x' is recorded as an instance, its other attributes are bound
 *     in order to the component's nodes whose whole text is "%s"
 *   - an element containing only text owns that text (its format);
 *     mixed content becomes #text nodes; whitespace-only text is dropped
 * Returns the index of the first node, or CDOM_NONE (see ui->error).
 */
unsigned int cdom_load_string(struct cdom_ui *ui, const char *source)
{
    struct cdom_parse_frame frame[CDOM_COMPONENT_DEPTH];
    struct cdom_parse_frame *f;
    struct cdom_attribute attribute;
    unsigned char stack[CDOM_PARSE_DEPTH];
    unsigned int depth = 0;
    unsigned int frames = 1;
    unsigned int base = ui->count;
    unsigned int p;
    unsigned int start;
    unsigned int end;
    unsigned int name_length;
    unsigned int attr_start;
    unsigned int attr_end;
    unsigned int position;
    unsigned int parent;
    unsigned int index;
    unsigned int tag;
    unsigned int i;
    int self_close;
    const char *s;
    const char *name;
    const char *format;
    unsigned int format_length;
    unsigned int steps;
    char c;
    char quote;

    ui->error = 0;
    if (!CDOM_ASSERT(source != 0)) {
        return cdom_parse_fail(ui, "no source", 0);
    }
    frame[0].source = source;
    frame[0].position = 0;
    frame[0].bind = 0;
    frame[0].bind_length = 0;
    frame[0].bind_position = 0;
    frame[0].instance = CDOM_NONE;

    /* Every step consumes input or closes a frame; 65535 steps is the limit. */
    for (steps = 0; frames; steps++) {
        if (!CDOM_ASSERT(steps < 65535u)) {
            return cdom_parse_fail(ui, "template too long", 0);
        }
        f = &frame[frames - 1];
        s = f->source;
        p = f->position;
        c = CDOM_ROM_BYTE(s + p);

        if (c == 0) {
            if (f->instance != CDOM_NONE) {
                ui->instance[f->instance].count = (unsigned char)(ui->count - ui->instance[f->instance].base);
            }
            frames--;
            continue;
        }

        if (c == '<' && CDOM_ROM_BYTE(s + p + 1) == '!') {
            p += 2;
            while (CDOM_ROM_BYTE(s + p) && !(CDOM_ROM_BYTE(s + p) == '-' && CDOM_ROM_BYTE(s + p + 1) == '-' &&
                                             CDOM_ROM_BYTE(s + p + 2) == '>')) {
                p++;
            }
            f->position = CDOM_ROM_BYTE(s + p) ? p + 3 : p;
            continue;
        }

        if (c == '<' && CDOM_ROM_BYTE(s + p + 1) == '/') {
            p += 2;
            name = s + p;
            while (CDOM_ROM_BYTE(s + p) && CDOM_ROM_BYTE(s + p) != '>') {
                p++;
            }
            if (CDOM_ROM_BYTE(s + p) != '>') {
                return cdom_parse_fail(ui, "unterminated closing tag", p);
            }
            f->position = p + 1;
            if (CDOM_ROM_BYTE(name) == 'c' && CDOM_ROM_BYTE(name + 1) == '-') {
                continue; /* the component was expanded at its opening tag */
            }
            if (depth == 0) {
                return cdom_parse_fail(ui, "closing tag without opening tag", p);
            }
            (void)CDOM_ASSERT(depth <= CDOM_PARSE_DEPTH);
            depth--;
            continue;
        }

        if (c == '<') {
            p++;
            name = s + p;
            while (CDOM_ROM_BYTE(s + p) && !cdom_is_space(CDOM_ROM_BYTE(s + p)) && CDOM_ROM_BYTE(s + p) != '>' &&
                   CDOM_ROM_BYTE(s + p) != '/') {
                p++;
            }
            name_length = (unsigned int)(s + p - name);
            while (cdom_is_space(CDOM_ROM_BYTE(s + p))) {
                p++;
            }
            attr_start = p;
            quote = 0;
            while (CDOM_ROM_BYTE(s + p) && (quote || CDOM_ROM_BYTE(s + p) != '>')) {
                if (quote && CDOM_ROM_BYTE(s + p) == quote) {
                    quote = 0;
                } else if (!quote && (CDOM_ROM_BYTE(s + p) == '"' || CDOM_ROM_BYTE(s + p) == '\'')) {
                    quote = CDOM_ROM_BYTE(s + p);
                }
                p++;
            }
            if (CDOM_ROM_BYTE(s + p) != '>') {
                return cdom_parse_fail(ui, "unterminated tag", p);
            }
            attr_end = p;
            f->position = p + 1;
            while (attr_end > attr_start && (cdom_is_space(CDOM_ROM_BYTE(s + attr_end - 1)) ||
                                             CDOM_ROM_BYTE(s + attr_end - 1) == '/')) {
                attr_end--;
            }
            self_close = CDOM_ROM_BYTE(s + p - 1) == '/';

            if (name_length > 2 && CDOM_ROM_BYTE(name) == 'c' && CDOM_ROM_BYTE(name + 1) == '-') {
                for (i = 0; i < ui->component_count; i++) {
                    if (cdom_rom_equal(name + 2, name_length - 2, ui->component[i].name)) {
                        break;
                    }
                }
                if (i == ui->component_count) {
                    return cdom_parse_fail(ui, "unknown component", attr_start);
                }
                if (frames >= CDOM_COMPONENT_DEPTH) {
                    return cdom_parse_fail(ui, "components nested too deep", attr_start);
                }
                f = &frame[frames];
                f->source = ui->component[i].source;
                f->position = 0;
                f->bind = s + attr_start;
                f->bind_length = attr_end - attr_start;
                f->bind_position = 0;
                f->instance = CDOM_NONE;
                position = 0;
                while (cdom_attr_next(f->bind, f->bind_length, &position, &attribute)) {
                    if (cdom_rom_equal(attribute.name, attribute.name_length, "id") &&
                        ui->instance_count < CDOM_MAX_INSTANCES) {
                        f->instance = ui->instance_count++;
                        ui->instance[f->instance].name = attribute.value;
                        ui->instance[f->instance].name_length = (unsigned char)attribute.value_length;
                        ui->instance[f->instance].base = ui->count;
                        ui->instance[f->instance].count = 0;
                        ui->instance[f->instance].depth = (unsigned char)frames;
                    }
                }
                frames++;
                continue;
            }

            for (tag = CDOM_TAG_DIV; tag < CDOM_TAG_COUNT; tag++) {
                format = cdom_tag_name(tag, &format_length);
                if (format_length == name_length) {
                    for (i = 0; i < name_length && CDOM_ROM_BYTE(format + i) == CDOM_ROM_BYTE(name + i); i++) {
                    }
                    if (i == name_length) {
                        break;
                    }
                }
            }
            if (tag == CDOM_TAG_COUNT) {
                return cdom_parse_fail(ui, "unknown tag", attr_start);
            }
            if (attr_end - attr_start > 255) {
                return cdom_parse_fail(ui, "attributes longer than 255 bytes", attr_start);
            }
            index = cdom_node_add(ui, depth ? stack[depth - 1] : CDOM_NONE, tag);
            if (index == CDOM_NONE) {
                return cdom_parse_fail(ui, "node pool is full", attr_start);
            }
            ui->node[index].attr = (attr_end > attr_start) ? s + attr_start : 0;
            ui->node[index].attr_length = (unsigned char)(attr_end - attr_start);
            position = 0;
            while (cdom_attr_next(ui->node[index].attr, ui->node[index].attr_length, &position, &attribute)) {
                if (cdom_rom_equal(attribute.name, attribute.name_length, "hidden")) {
                    ui->node[index].hidden = 1;
                }
                if (cdom_rom_equal(attribute.name, attribute.name_length, "disabled")) {
                    ui->node[index].disabled = 1;
                }
            }
            if (!cdom_is_void(tag) && !self_close) {
                if (depth >= CDOM_PARSE_DEPTH) {
                    return cdom_parse_fail(ui, "elements nested too deep", attr_start);
                }
                stack[depth++] = (unsigned char)index;
            }
            continue;
        }

        /* text up to the next tag */
        start = p;
        while (CDOM_ROM_BYTE(s + p) && CDOM_ROM_BYTE(s + p) != '<') {
            p++;
        }
        end = p;
        f->position = p;
        attr_start = start; /* raw span, kept for #text nodes */
        attr_end = end;
        while (start < end && cdom_is_space(CDOM_ROM_BYTE(s + start))) {
            start++;
        }
        while (end > start && cdom_is_space(CDOM_ROM_BYTE(s + end - 1))) {
            end--;
        }
        if (start == end) {
            continue;
        }
        parent = depth ? stack[depth - 1] : CDOM_NONE;
        /* an element whose only content is this text owns it */
        self_close = parent != CDOM_NONE && ui->node[parent].first_child == CDOM_NONE &&
                     CDOM_ROM_BYTE(s + p) == '<' && CDOM_ROM_BYTE(s + p + 1) == '/';
        if (self_close) {
            format = s + start;
            format_length = end - start;
        } else {
            format = s + attr_start;
            format_length = attr_end - attr_start;
        }
        if (end - start == 2 && CDOM_ROM_BYTE(s + start) == '%' && CDOM_ROM_BYTE(s + start + 1) == 's' && f->bind) {
            while (cdom_attr_next(f->bind, f->bind_length, &f->bind_position, &attribute)) {
                if (!cdom_rom_equal(attribute.name, attribute.name_length, "id") && attribute.value) {
                    format = attribute.value;
                    format_length = attribute.value_length;
                    break;
                }
            }
        }
        if (format_length > 255) {
            format_length = 255;
        }
        index = parent;
        if (!self_close) {
            index = cdom_node_add(ui, parent, CDOM_TAG_TEXT);
            if (index == CDOM_NONE) {
                return cdom_parse_fail(ui, "node pool is full", start);
            }
        }
        ui->node[index].format = format;
        ui->node[index].format_length = (unsigned char)format_length;
        ui->node[index].static_text = (unsigned char)cdom_format_is_static(format, format_length);
    }
    if (depth != 0) {
        return cdom_parse_fail(ui, "unclosed element", 0);
    }
    return base;
}

unsigned int cdom_node_find(const struct cdom_ui *ui, const char *id)
{
    struct cdom_attribute attribute;
    unsigned int position;
    unsigned int index;
    if (!CDOM_ASSERT(id != 0)) {
        return CDOM_NONE;
    }
    for (index = 0; index < ui->count; index++) {
        position = 0;
        while (cdom_attr_next(ui->node[index].attr, ui->node[index].attr_length, &position, &attribute)) {
            if (cdom_rom_equal(attribute.name, attribute.name_length, "id") &&
                cdom_rom_equal(attribute.value, attribute.value_length, id)) {
                return index;
            }
        }
    }
    return CDOM_NONE;
}

unsigned int cdom_instance_find(const struct cdom_ui *ui, const char *id)
{
    unsigned int i;
    if (!CDOM_ASSERT(id != 0)) {
        return CDOM_NONE;
    }
    for (i = 0; i < ui->instance_count; i++) {
        if (cdom_rom_equal(ui->instance[i].name, ui->instance[i].name_length, id)) {
            return ui->instance[i].base;
        }
    }
    return CDOM_NONE;
}

#endif /* CDOM_TINY */

/* ------------------------------------------------------------------------ */
/* WebAssembly glue for cdom.js. Export these with -Wl,--export=...         */

#ifdef CDOM_WASM
static char cdom_wasm_scratch[CDOM_TEXT_SIZE * 4];

void cdom_wasm_bind(struct cdom_ui *ui)
{
    cdom_wasm_ui = ui;
}

unsigned char *cdom_wasm_commands(void)
{
    return cdom_wasm_ui->command;
}

unsigned int cdom_wasm_command_length(void)
{
    return cdom_wasm_ui->command_length;
}

char *cdom_wasm_input_buffer(void)
{
    return cdom_wasm_scratch;
}

unsigned int cdom_wasm_input_size(void)
{
    return sizeof cdom_wasm_scratch;
}

char *cdom_wasm_node_text(unsigned int node)
{
    if (!CDOM_ASSERT(node < cdom_wasm_ui->count)) {
        node = 0;
    }
    return cdom_wasm_ui->node[node].text;
}

void cdom_wasm_event(unsigned int type, unsigned int node)
{
    cdom_event_push(cdom_wasm_ui, type, node);
}

void cdom_wasm_input(unsigned int node, unsigned int length)
{
    cdom_input_set(cdom_wasm_ui, node, cdom_wasm_scratch, length);
}
#endif

#endif /* CDOM_IMPLEMENTATION_DONE */
#endif /* CDOM_IMPLEMENTATION */
