/*
 * cdomc - CDOM template compiler (build time, hosted C89).
 *
 *     cdomc path/to/name.html path/to/name.gen.h
 *
 * Reads name.html, expands every <c-child> tag with path/to/child.html
 * (flat, child nodes become a contiguous block), and writes a header with:
 *
 *   enum name_nodes {
 *       NAME_<ID> = index,      for id='...' on elements of name.html
 *                               and on component tags (the instance base)
 *       NAME_NODE_COUNT = n
 *   };
 *
 * and, when NAME_TEMPLATE_IMPLEMENTATION is defined before including it,
 * the ROM table `name_template` for cdom_load_template().
 *
 * It uses the runtime parser of cdom.h, so both template modes behave the
 * same by construction.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CDOM_IMPLEMENTATION
#define CDOM_TEXT_SIZE 2
#define CDOM_MAX_COMPONENTS 64
#define CDOM_MAX_INSTANCES 254
#define CDOM_PARSE_DEPTH 64
#define CDOM_COMPONENT_DEPTH 16
#include "../cdom.h"

#define CDOMC_ARENA_SIZE (1024L * 1024L)
#define CDOMC_NAME_SIZE 64
#define CDOMC_PATH_SIZE 1024

static char cdomc_arena[CDOMC_ARENA_SIZE];
static long cdomc_arena_used;
static char cdomc_names[CDOM_MAX_COMPONENTS][CDOMC_NAME_SIZE];
static const char *cdomc_sources[CDOM_MAX_COMPONENTS];
static unsigned int cdomc_source_count;
static struct cdom_node cdomc_nodes[254];
static struct cdom_shadow cdomc_shadows[254];
static unsigned char cdomc_command[1];
static struct cdom_ui cdomc_ui;

static const char *cdomc_load(const char *path)
{
    FILE *file = fopen(path, "rb");
    char *start = cdomc_arena + cdomc_arena_used;
    size_t n;
    if (!file) {
        fprintf(stderr, "cdomc: cannot open %s\n", path);
        exit(1);
    }
    n = fread(start, 1, (size_t)(CDOMC_ARENA_SIZE - cdomc_arena_used - 1), file);
    fclose(file);
    start[n] = 0;
    cdomc_arena_used += (long)n + 1;
    return start;
}

/* Queue every <c-name that is not known yet. */
static void cdomc_scan(const char *source)
{
    const char *p = source;
    unsigned int length;
    unsigned int i;
    while ((p = strstr(p, "<c-")) != 0) {
        p += 3;
        for (length = 0; p[length] && p[length] != '>' && p[length] != '/' && p[length] != ' ' &&
                         p[length] != '\t' && p[length] != '\n' && p[length] != '\r';
             length++) {
        }
        if (length == 0 || length >= CDOMC_NAME_SIZE) {
            continue;
        }
        for (i = 0; i < cdomc_source_count; i++) {
            if (strlen(cdomc_names[i]) == length && strncmp(cdomc_names[i], p, length) == 0) {
                break;
            }
        }
        if (i == cdomc_source_count) {
            if (cdomc_source_count >= CDOM_MAX_COMPONENTS) {
                fprintf(stderr, "cdomc: too many components\n");
                exit(1);
            }
            memcpy(cdomc_names[cdomc_source_count], p, length);
            cdomc_names[cdomc_source_count][length] = 0;
            cdomc_sources[cdomc_source_count] = 0;
            cdomc_source_count++;
        }
    }
}

static void cdomc_upper(char *out, const char *in, unsigned int length)
{
    unsigned int i;
    for (i = 0; i < length && i + 1 < CDOMC_NAME_SIZE; i++) {
        out[i] = in[i];
        if (out[i] >= 'a' && out[i] <= 'z') {
            out[i] = (char)(out[i] - 'a' + 'A');
        }
        if (!((out[i] >= 'A' && out[i] <= 'Z') || (out[i] >= '0' && out[i] <= '9'))) {
            out[i] = '_';
        }
    }
    out[i] = 0;
}

static void cdomc_string(FILE *out, const char *text, unsigned int length)
{
    unsigned int i;
    unsigned char c;
    fputc('"', out);
    for (i = 0; i < length; i++) {
        c = (unsigned char)text[i];
        if (c == '"' || c == '\\') {
            fprintf(out, "\\%c", c);
        } else if (c == '\n') {
            fputs("\\n", out);
        } else if (c < 32 || c >= 127) {
            fprintf(out, "\\%03o", c);
        } else {
            fputc(c, out);
        }
    }
    fputc('"', out);
}

static void cdomc_link(FILE *out, unsigned int index)
{
    if (index == CDOM_NONE) {
        fputs("CDOM_NONE", out);
    } else {
        fprintf(out, "%u", index);
    }
}

int main(int argc, char **argv)
{
    char directory[CDOMC_PATH_SIZE];
    char path[CDOMC_PATH_SIZE];
    char name[CDOMC_NAME_SIZE];
    char upper[CDOMC_NAME_SIZE];
    char id[CDOMC_NAME_SIZE];
    const char *slash;
    const char *base;
    const char *dot;
    const char *source;
    struct cdom_attribute attribute;
    struct cdom_node *node;
    unsigned int position;
    unsigned int i;
    unsigned int j;
    unsigned int inside;
    FILE *out;

    if (argc != 3) {
        fprintf(stderr, "usage: cdomc input.html output.h\n");
        return 2;
    }

    slash = strrchr(argv[1], '/');
    base = slash ? slash + 1 : argv[1];
    dot = strrchr(base, '.');
    if (!dot || (unsigned int)(dot - base) >= CDOMC_NAME_SIZE || (unsigned int)(base - argv[1]) >= CDOMC_PATH_SIZE) {
        fprintf(stderr, "cdomc: expected name.html, got %s\n", argv[1]);
        return 2;
    }
    memcpy(directory, argv[1], (size_t)(base - argv[1]));
    directory[base - argv[1]] = 0;
    memcpy(name, base, (size_t)(dot - base));
    name[dot - base] = 0;
    cdomc_upper(upper, name, (unsigned int)strlen(name));

    cdom_init(&cdomc_ui, cdomc_nodes, cdomc_shadows, 254, cdomc_command, sizeof cdomc_command);

    source = cdomc_load(argv[1]);
    cdomc_scan(source);
    for (i = 0; i < cdomc_source_count; i++) {
        sprintf(path, "%.900s%.60s.html", directory, cdomc_names[i]);
        cdomc_sources[i] = cdomc_load(path);
        cdomc_scan(cdomc_sources[i]);
        cdom_component_add(&cdomc_ui, cdomc_names[i], cdomc_sources[i]);
    }

    if (cdom_load_string(&cdomc_ui, source) == CDOM_NONE) {
        fprintf(stderr, "cdomc: %s: %s (near byte %u)\n", argv[1], cdomc_ui.error, cdomc_ui.error_position);
        return 1;
    }

    if (cdom_assert_count() != 0) {
        fprintf(stderr, "cdomc: internal assertion failed at cdom.h:%u\n", cdom_assert_line());
        return 1;
    }

    out = fopen(argv[2], "wb");
    if (!out) {
        fprintf(stderr, "cdomc: cannot write %s\n", argv[2]);
        return 1;
    }

    fprintf(out, "/* Generated by cdomc from %s. Do not edit. */\n", base);
    fprintf(out, "#ifndef %s_GEN_H\n#define %s_GEN_H\n\n", upper, upper);
    fprintf(out, "enum %s_nodes {\n", name);
    for (i = 0; i < cdomc_ui.count; i++) {
        inside = 0;
        for (j = 0; j < cdomc_ui.instance_count; j++) {
            if (i >= cdomc_ui.instance[j].base && i < (unsigned int)cdomc_ui.instance[j].base + cdomc_ui.instance[j].count) {
                inside = 1;
            }
        }
        for (j = 0; j < cdomc_ui.instance_count; j++) {
            if (cdomc_ui.instance[j].depth == 1 && cdomc_ui.instance[j].base == i) {
                cdomc_upper(id, cdomc_ui.instance[j].name, cdomc_ui.instance[j].name_length);
                fprintf(out, "    %s_%s = %u, /* <c-...> instance */\n", upper, id, i);
            }
        }
        if (inside) {
            continue;
        }
        node = &cdomc_ui.node[i];
        position = 0;
        while (cdom_attr_next(node->attr, node->attr_length, &position, &attribute)) {
            if (attribute.name_length == 2 && memcmp(attribute.name, "id", 2) == 0) {
                cdomc_upper(id, attribute.value, attribute.value_length);
                fprintf(out, "    %s_%s = %u,\n", upper, id, i);
            }
        }
    }
    fprintf(out, "    %s_NODE_COUNT = %u\n};\n\n#endif\n\n", upper, cdomc_ui.count);

    fprintf(out, "#if defined(%s_TEMPLATE_IMPLEMENTATION) && !defined(%s_TEMPLATE_DEFINED)\n", upper, upper);
    fprintf(out, "#define %s_TEMPLATE_DEFINED\n\n", upper);
    for (i = 0; i < cdomc_ui.count; i++) {
        node = &cdomc_ui.node[i];
        if (node->attr_length) {
            fprintf(out, "static const char %s_attr_%u[] CDOM_ROM = ", name, i);
            cdomc_string(out, node->attr, node->attr_length);
            fputs(";\n", out);
        }
        if (node->format_length) {
            fprintf(out, "static const char %s_format_%u[] CDOM_ROM = ", name, i);
            cdomc_string(out, node->format, node->format_length);
            fputs(";\n", out);
        }
    }
    fprintf(out, "\n/* attr, format, attr_length, format_length, tag, events, parent, first_child,\n"
                 "   next_sibling, hidden, disabled */\n");
    fprintf(out, "static const struct cdom_template_node %s_template[%s_NODE_COUNT] CDOM_ROM = {\n", name, upper);
    for (i = 0; i < cdomc_ui.count; i++) {
        node = &cdomc_ui.node[i];
        fputs("    { ", out);
        if (node->attr_length) {
            fprintf(out, "%s_attr_%u, ", name, i);
        } else {
            fputs("0, ", out);
        }
        if (node->format_length) {
            fprintf(out, "%s_format_%u, ", name, i);
        } else {
            fputs("0, ", out);
        }
        {
            unsigned int length;
            const char *tag_name = cdom_tag_name(node->tag, &length);
            if (node->tag == CDOM_TAG_TEXT) {
                strcpy(id, "TEXT");
            } else {
                cdomc_upper(id, tag_name, length);
            }
        }
        fprintf(out, "%u, %u, CDOM_TAG_%s, %u, ", node->attr_length, node->format_length, id, node->events);
        cdomc_link(out, node->parent);
        fputs(", ", out);
        cdomc_link(out, node->first_child);
        fputs(", ", out);
        cdomc_link(out, node->next_sibling);
        fprintf(out, ", %u, %u }, /* ", node->hidden, node->disabled);
        {
            unsigned int length;
            const char *tag_name = cdom_tag_name(node->tag, &length);
            fprintf(out, "%u <%.*s> */\n", i, (int)length, tag_name);
        }
    }
    fputs("};\n\n#endif\n", out);
    fclose(out);
    return 0;
}
