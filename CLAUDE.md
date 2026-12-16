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
  `CDOM_ROM_TEMPLATE_READ`), `CDOM_WASM`, and `CDOM_ASSERT` (the one
  deliberate exception, approved by the author for NASA rule 5). Nothing else.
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

## Purist rules

Rules borrowed from people who write code that must not fail, adapted to
CDOM. They apply to `cdom.h` and to components. Hosted tools (`tools/`,
`tests/`, `demo/ssr.c`) follow them where it is cheap. When two rules
disagree, the CDOM rules above win, then the list below in order of
appearance. Known deviations in the current code are listed at the end, so
nobody "fixes" them by accident or pretends they are not there.

### NASA/JPL "Power of 10" (Holzmann, 2006)

1. Simple control flow only: no `goto`, no `setjmp`/`longjmp`, no direct or
   indirect recursion.
2. Every loop has a fixed upper bound that a reviewer (or a tool) can see.
   Walks over links are bounded by the pool capacity, string scans by a
   length or buffer size, never only by "until we find a NUL".
3. No dynamic allocation after initialization. In CDOM: none at all; the
   user passes every buffer in.
4. A function fits on one printed page: at most 60 lines of code.
5. At least two assertions per function on average, checking things that
   can never happen. Assertions have no side effects and the failure path
   is explicit, not an abort. In CDOM that is `CDOM_ASSERT(condition)`: it
   evaluates to 1 when the condition holds; on failure it records the line
   (`cdom_assert_line()`, `cdom_assert_count()`) and evaluates to 0, and the
   caller recovers right there:
   `if (!CDOM_ASSERT(index < ui->count)) { return; }`.
   A bare `(void)CDOM_ASSERT(...)` is only for postconditions where there is
   nothing left to recover. Platforms override the macro to trap.
6. Data is declared at the smallest possible scope (in C89: at the top of
   the innermost block that uses it).
7. Every non-void return value is checked by the caller or explicitly cast
   to `(void)`. Every function validates its parameters (node index below
   `ui->count`, sizes non-zero, pointers that may be null).
8. The preprocessor is used for includes and simple macros only: no token
   pasting, no variadic macros, no recursive macros, `#if` kept to the
   configuration switches listed in the C rules.
9. Pointers: at most one level of dereference per expression, no hidden
   dereferences in macros or typedefs, no function pointers.
10. All warnings on from day one, zero warnings, built with at least two
    compilers (gcc and clang), checked with a static analyzer
    (`-fanalyzer`, `clang --analyze` or cppcheck) before a release.

### JPL Institutional Coding Standard for C (2009), beyond the ten

- One statement per line, one declaration per line.
- Braces on every `if`, `else`, `for`, `while`, `do`, even for one line.
- Every `switch` has a `default`; no fall-through except empty case labels
  stacked on one body.
- No side effects in conditions of `&&`, `||` and `?:` right-hand sides.
- Fixed limits are named (`CDOM_PARSE_DEPTH`, `CDOM_EVENT_QUEUE`), never
  magic numbers in the code.

### Eskil Steenberg ("How I program C")

- C89, because it compiles everywhere and forever.
- Long, explicit names, module first, then object, then action:
  `cdom_node_format`, `cdom_event_poll`, `cdom_render_chunk`. A name says
  what the code does; abbreviations only when universal (`ui`).
- Code is written to be read top to bottom. A long function that reads
  linearly beats a tree of tiny helpers you must jump through. Keep call
  depth shallow (about 2).
- No hidden work: no macros that hide control flow, no allocation behind
  the user's back, no clever tricks. Explicit beats short.
- Arrays and indices over pointer-linked structures; the pool is one array.
- Crash early in debug builds; make wrong use loud, not silent.

### MISRA C (highlights)

- No implicit narrowing: casts to `unsigned char` are written out, as in
  `(unsigned char)index`.
- No `union`, no bit-fields, no octal constants (escape sequences such as
  `"\0"` are fine), no `,` operator outside `for`.
- Signed and unsigned are not mixed in comparisons or arithmetic without an
  explicit cast.
- Identifiers do not shadow each other and are unique within 31 characters.
- No dynamic memory, no `<stdio.h>` in the library (already a CDOM rule).

### TigerBeetle "Tiger Style"

- Put a limit on everything: queues, depths, sizes, loop counts. If there
  is no limit, there is a bug waiting.
- Static allocation only; sizes known at compile time.
- Assert pre- and postconditions and invariants, both the positive space
  (what must be true) and the negative space (what must not).
- Hard limit of 70 lines per function (the stricter NASA 60 applies here).
- Put units and qualifiers last in names, so related names line up:
  `command_length`, `command_size`, `text_length`.
- Simplicity is the hardest part and the point; take the time to find it.

### suckless

- Less code is better code. Every feature must justify its bytes.
- No dependencies. A C compiler, `make` and a browser are the toolchain.
- Configuration is done with `#define` before the include, not with runtime
  options or config files.

### Known deviations (December 2026)

These exist in the code today. Fix them deliberately, one at a time, with
tests, or leave them; do not add new ones.

- **Function length (NASA 4, Tiger Style):** `cdom_load_string` (~240
  lines), `cdom_sync` (~120), `cdom_render_chunk` (~115), `cdom_format_va`
  (~85) and `main` in `tools/cdomc.c` (~145) are over 60 lines. This is
  where NASA and Steenberg disagree; splitting must not add call depth
  beyond about 2.
- **Assertion density (NASA 5):** `cdom.h` has about 35 assertions, on
  every public entry point, every link walk and the key postconditions,
  but small static helpers (`cdom_is_space`, `cdom_rom_equal`, ...) have
  none, so some functions are below two.
- **Loop bounds (NASA 2):** link walks and the parser main loop are
  counted and asserted (pool size, 65535 parser steps). Scans inside one
  template, attribute or text still stop at NUL or a stored length rather
  than a separate counter.
- **Single exit (MISRA 15.5, advisory):** functions use early `return` for
  errors. Kept on purpose: it reads better and MISRA only advises it.
- **C89 external identifiers:** C89 only guarantees 6 significant
  characters for external names; CDOM relies on 31, as every C89 compiler
  in use provides.

## Workflow

- `make test` before calling anything done; for anything touching the
  browser path also `make` and try the page (`make serve`).
- Generated files (`build/`, `dist/`) are never committed.
- Update README.md ("What works and what doesn't") when the answer changes.
