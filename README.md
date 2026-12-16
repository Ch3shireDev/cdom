# CDOM

A frontend framework in ANSI C, for embedded people.

You write your UI as plain C89 that edits a fixed array of nodes. CDOM diffs that
array against a shadow copy and emits a small binary command buffer; a ~100 line
JavaScript shim applies it to the real DOM. The same node array can also be
rendered to HTML on a server or a microcontroller, streamed in chunks as small
as one byte.

No malloc. No libc. No recursion. No function pointers. No Emscripten.

Live demo (once Pages is enabled): https://ch3shiredev.github.io/cdom/

> Status: working prototype. Everything described here builds and runs, see
> [What works and what doesn't](#what-works-and-what-doesnt).

## Getting started

```bash
git clone https://github.com/Ch3shireDev/cdom.git
cd cdom
make new NAME=hello      # copies starter/ to apps/hello
cd apps/hello
make serve               # http://localhost:8000
```

Needs `make`, a C compiler and `clang` + `lld` (`sudo apt install clang lld`;
on macOS `brew install llvm lld` and pass `WASM_CC=$(brew --prefix llvm)/bin/clang`).
The step-by-step version with live examples is the
[tutorial](https://ch3shiredev.github.io/cdom/tutorial.html)
(source: [web/tutorial.html](web/tutorial.html)).

## The idea in 30 seconds

```c
/* button.c */
#include "cdom.h"
#include "button.gen.h"          /* generated from button.html by cdomc */

struct button_input  { unsigned char disabled; };
struct button_output { unsigned char clicked; };   /* an interrupt flag */

static void button_update(struct cdom_ui *ui, unsigned int base, const struct button_input *input,
                          struct button_output *output, const struct cdom_event *event)
{
    struct cdom_node *element = &ui->node[base + BUTTON_ELEMENT];
    element->disabled = input->disabled;
    output->clicked = event->type == CDOM_EVENT_CLICK && event->node == base + BUTTON_ELEMENT;
}
```

```html
<!-- button.html -->
<button id="element" class="button">%s</button>
```

```html
<!-- main.html uses it -->
<c-button id="increment" caption="Click me"></c-button>
<c-label id="status" format='Clicked %u times, text: "%s"'></c-label>
```

The template holds the markup and the format strings. The C code holds the state
and passes values. That's the whole split.

## Rules

CDOM is written for people who count bytes. These rules are the point, not
style preferences:

- **ANSI C (C89).** No `//`, no `stdint.h`, no `bool`, no `inline`,
  declarations at the start of a block. Everything builds with
  `-std=c89 -pedantic -Wall -Wextra -Werror`.
- **Header only**, stb style: `cdom.h`, implementation behind
  `#define CDOM_IMPLEMENTATION`.
- **No malloc, no libc.** Only `<stdarg.h>`, which is freestanding. You
  provide the node pool, the shadow pool and the command buffer.
- **No recursion.** Trees are walked iteratively through `parent`,
  `first_child` and `next_sibling` (`unsigned char` indices, 255 = none).
- **No function pointers.** Events are polled, not dispatched.
- **Primitive and explicit.** Long `cdom_`-prefixed names, shallow call depth,
  structs you write to directly (`ui.node[i].hidden = 1`).
- **Macros only where unavoidable**: the implementation guard, sizes,
  `CDOM_TINY`, ROM access (`CDOM_ROM`, `CDOM_ROM_BYTE`) for things like
  AVR `PROGMEM`, and `CDOM_ASSERT`.
- **Assertions that recover.** `if (!CDOM_ASSERT(index < ui->count)) return;`
  The default records the first failing line (`cdom_assert_line()`, which
  `cdom.js` reports in the console) instead of aborting; define your own
  `CDOM_ASSERT` to trap. NASA Power of 10, JPL, MISRA and Tiger Style rules
  are in [CLAUDE.md](CLAUDE.md).
- **16-bit `int` safe.** Nothing assumes `int` is 32 bits; the target to aim
  for is an ATtiny85 (512 B RAM, strings in flash).

## How it works

### The pool

```c
struct cdom_node {
    const char *attr;            /* static attributes, in ROM */
    const char *format;          /* text format from the template, in ROM */
    unsigned char attr_length, format_length;
    unsigned char tag, events;
    unsigned char parent, first_child, next_sibling;
    unsigned char hidden, disabled;
    unsigned char static_text;   /* text is the format itself, no RAM used */
    char text[CDOM_TEXT_SIZE];   /* rendered text; for <input> the value */
};
```

You change nodes directly or through `cdom_node_format(ui, node, ...)`, a
printf-style mini formatter (`%s %d %u %x %c %%`, `l` modifier, no floats)
that reads the format string from the template. Text without conversions
stays in ROM and costs no RAM.

### Browser backend

`cdom_sync(ui)` compares every node with its shadow and writes commands:

| command  | bytes                                                      |
|----------|------------------------------------------------------------|
| CREATE   | node, events, name length, name, attr length, attr         |
| APPEND   | parent (255 = mount point), child                          |
| TEXT     | node, length, bytes (for `<input>`: the value)             |
| HIDDEN   | node, flag                                                 |
| DISABLED | node, flag                                                 |

If the buffer is too small, `cdom_sync` returns 1 and continues where it
stopped on the next call. [`web/cdom.js`](web/cdom.js) reads the buffer from
wasm memory, applies it, and pushes clicks and input into the C event queue.
Input values are written by the shim straight into the node and its shadow,
so they don't echo back.

The wasm module is built with plain `clang --target=wasm32 -nostdlib
-Wl,--no-entry`. It imports nothing and exports `app_init`, `app_frame` and a
handful of `cdom_wasm_*` accessors. The shim calls `app_frame()` on every
animation frame, which is exactly what `for (;;) app_frame();` does on a
device.

### Server side rendering

```c
struct cdom_render render;
char chunk[16];
unsigned int length;
cdom_render_begin(&ui, &render);
while ((length = cdom_render_chunk(&ui, &render, chunk, sizeof chunk)) != 0) {
    uart_write(chunk, length);
}
```

No callbacks, no full-page buffer. The output is identical for any chunk
size (the tests check 1 and 64 bytes). Elements get `data-cdom="N"` so a
future hydration step can find them.

### Components

Every component is two files with the same name: `name.c` and `name.html`.

- A component is used as a tag: `<c-name id="x" attr="..."></c-name>`.
  It expands **flat**: the child's nodes become a contiguous block in the
  parent's pool, starting at `base`. There is no wrapper element.
- Static attributes on the tag (other than `id`) are bound, in order, to the
  child's nodes whose whole text is `%s`. So `caption="Click me"` becomes the
  button's text, and `format='Clicked %u times'` becomes the label's format
  string. Formats live in templates, values come from C.
- Communication is `struct name_input` (const, from the parent),
  `struct name_output` (filled by the child; flags like `clicked` and
  `changed` act as interrupt flags) and
  `name_update(ui, base, input, output, event)`. A component without
  outputs drops the output parameter (see `label.c`).
- The parent owns all state. Siblings never talk to each other, only
  through the parent.
- `id` attributes are names for C; they are never emitted to the DOM.
  `hidden` and `disabled` in a template set the initial node state.

### Two template modes

1. **Build time** (`tools/cdomc.c`): `cdomc main.html main.gen.h` reads the
   template, expands `<c-child>` from `child.html` next to it, and generates
   an enum of node indices (`MAIN_LENGTH`, `MAIN_INCREMENT`,
   `MAIN_NODE_COUNT`, ...) plus a const table for `cdom_load_template()`.
   Strings are emitted as `CDOM_ROM` arrays, so on AVR they can live in
   flash. This is the mode for small targets.
2. **Runtime** (`cdom_load_string`): the template is a C string literal,
   parsed by an iterative parser with explicit depth limits.
   `cdom_component_add(ui, "name", source)` registers children;
   `cdom_node_find(ui, "id")` and `cdom_instance_find(ui, "id")` look up
   indices. Not available with `CDOM_TINY`.

cdomc uses the runtime parser internally, so both modes produce the same tree
by construction.

## Build

Requirements: a C compiler for the host (gcc or clang), and for the wasm
demos a clang with the `wasm32` target plus `wasm-ld` (Debian/Ubuntu:
`apt install clang lld`). Python 3 only for `make serve`.

```bash
make test      # native tests, C89 pedantic, also the CDOM_TINY build
make           # cdomc, generated headers, dist/demo.wasm, dist/string.wasm, dist/ssr.html
make serve     # http://localhost:8000
```

No local clang? Any clang works, for example the one inside the
`emscripten/emsdk` image (only its clang and wasm-ld are used, not emcc):

```bash
make WASM_CC="docker run --rm -u $(id -u):$(id -g) -v $PWD:$PWD -w $PWD emscripten/emsdk /emsdk/upstream/bin/clang"
```

### GitHub Pages

[`.github/workflows/pages.yml`](.github/workflows/pages.yml) runs the tests,
builds `dist/` and deploys it on every push to `master`. Enable it once in
the repository: **Settings → Pages → Source: GitHub Actions**.

## Demo

- **`demo/`**: the component demo, compiled with cdomc. `main` holds a text
  `input`, two `button`s (a click counter and a clear button that is disabled
  while the text is empty) and a `label` showing both. A paragraph appears
  after ten clicks.
- **`demo_string/`**: a counter built from a runtime string template, with a
  component registered by name.
- **`demo/ssr.c`**: the component demo rendered to static HTML in 16 byte
  chunks (`dist/ssr.html`).

## Layout

```
cdom.h                  the library (single header)
tools/cdomc.c           template compiler
web/cdom.js             browser shim
web/index.html, style.css
web/tutorial.html       getting-started tutorial (shows the real starter/ and demo/ files)
starter/                the app `make new NAME=...` copies: app.c, app.html, Makefile, public/
attiny/                 the ATtiny85 example: status.c, status.html, Makefile (avr-gcc)
web/attiny.html         ATtiny85 tutorial
demo/                   main, button, input, label (.c + .html), ssr.c
demo_string/app.c       runtime template example
tests/test_native.c     drives the demo without a browser, checks commands and SSR
tests/test_tiny.c       same demo with CDOM_TINY and 8 byte texts
Makefile
.github/workflows/pages.yml
```

## What works and what doesn't

Works and is tested (`make test`, plus a manual run in Chrome):

- node pool, diffing sync, resumable command buffer, the JS shim
- click and input events, input write-back and truncation to `CDOM_TEXT_SIZE`
- hidden / disabled state, static text kept in ROM
- the formatter, entities `&amp; &lt; &gt; &quot;` in template text
- both template modes, component expansion, `%s` attribute binding
- chunked SSR, identical output for any chunk size
- `CDOM_TINY` build, wasm build with zero imports (about 7 KB)

Not there yet:

- **Not run on a real AVR yet.** `attiny/` builds with avr-gcc for an
  ATtiny85 (5586 / 8192 B flash, 236 / 512 B static RAM, SSR only, no
  shadow pool) and its output is checked on the host, but it has not been
  flashed onto a chip. See the [ATtiny tutorial](web/attiny.html).
- **Structure is append-only.** Nodes can be added (`cdom_node_add`) but
  not removed or reordered; use `hidden` for things that come and go, like
  you would with a fixed pool on a device anyway.
- **No list rendering** (`for` over an array), no content projection into
  components, no `value` attribute in templates (set it from C).
- **No hydration.** The shim rebuilds the DOM instead of adopting SSR
  output, although SSR already emits `data-cdom` indices for it.
- **The event queue drops events when full** (`CDOM_EVENT_QUEUE`, default
  8). Humans can't click that fast; scripts can.
- Attribute values are passed through as written; entities in attribute
  values are not decoded by the shim.
- Up to 254 nodes per pool, 255 bytes per text, attribute string and format.
