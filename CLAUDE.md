# CLAUDE.md

Standing rules for work on CDOM. They come from the author's design and are
not up for negotiation in passing; if a change seems to need breaking one,
stop and ask.

## Language

- Everything in the repository is English: code, comments, templates, page
  content, docs, commit messages.

## C rules

- ANSI C, C89. No `//` comments, no `stdint.h`, no `bool`, no `inline`, no
  designated initializers, no mixed declarations and code, no trailing comma
  in enums, no variadic macros. String literals under 509 characters.
- Must build cleanly with `-std=c89 -pedantic -Wall -Wextra -Werror` on gcc
  and on clang (`--target=wasm32`). `make test` must pass.
- No malloc, no libc in `cdom.h` and in components. `<stdarg.h>` is the only
  allowed header (it is freestanding). Hosted tools (`tools/`, `tests/`,
  `demo/ssr.c`) may use stdio.
- The user owns memory: node pool, shadow pool, command buffer are passed in.
- No recursion anywhere, including the parser. Walk trees iteratively through
  `parent` / `first_child` / `next_sibling`. Nesting limits are explicit
  (`CDOM_PARSE_DEPTH`, `CDOM_COMPONENT_DEPTH`).
- No function pointers. Events are polled (`cdom_event_poll`).
- Steenberg style: primitive, explicit code, long `cdom_`-prefixed names,
  structs the user writes directly, call depth about 2.
- Macros only where unavoidable: the implementation guard, size
  configuration, `CDOM_TINY`, ROM access (`CDOM_ROM`, `CDOM_ROM_BYTE`,
  `CDOM_ROM_TEMPLATE_READ`), `CDOM_WASM`. Nothing else.
- Keep it ATtiny85-compatible in spirit: 16-bit `int`, node indices are
  `unsigned char` (255 = `CDOM_NONE`), read-only data goes through
  `CDOM_ROM_BYTE` so it can live in flash. Never read a template, format or
  attribute string with a plain dereference.
- `cdom.h` stays a single stb-style header.

## Architecture rules

- The DOM is an editable pool of `struct cdom_node`. `cdom_sync()` diffs it
  against `struct cdom_shadow` and emits the binary command buffer documented
  in `cdom.h` (`enum cdom_command`). Changing the format means changing
  `web/cdom.js` in the same change.
- `web/cdom.js` stays tiny (about 100 lines) and dumb: it applies commands
  and forwards events. Logic belongs in C.
- Two backends over the same pool: browser (sync + shim) and SSR
  (`cdom_render_chunk`, resumable, no callbacks). Both must keep working.
- Text is printf-style (`%s %d %u %x %c %%`, `l`), no floats. Format strings
  live in the templates; C passes values (`cdom_node_format`).
- View and logic are separate: each component is `name.c` + `name.html`.
  Components are used as `<c-name id='x' attr='...'></c-name>`, expanded
  flat into contiguous node blocks. Static attributes bind, in order, to the
  child's nodes whose whole text is `%s`.
- Component interface: `struct name_input` (const, from parent),
  `struct name_output` (filled by child, flags act as interrupt flags),
  `name_update(ui, base, input, output, event)`. The parent owns all state;
  siblings talk only through the parent.
- Two template modes, both supported: build-time `cdomc` (generated enums and
  const tables) and runtime `cdom_load_string` (with `cdom_component_add`).
  cdomc reuses the runtime parser so the modes cannot drift apart.
- WebAssembly is built with plain `clang --target=wasm32 -nostdlib
  -Wl,--no-entry`, exporting `app_init` / `app_frame`. No Emscripten, no
  WASI. The module must have zero imports. Native and AVR builds call
  `app_init()` then `for (;;) app_frame();`.

## Workflow

- `make test` before calling anything done; for anything touching the
  browser path also `make` and try the page (`make serve`).
- Generated files (`build/`, `dist/`) are never committed.
- Update README.md ("What works and what doesn't") when the answer changes.
