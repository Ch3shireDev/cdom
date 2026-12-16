# CDOM build. Targets:
#   make          native tools, generated headers, wasm, static site in dist/
#   make test     native tests (gcc/clang, -std=c89 -pedantic)
#   make serve    serve dist/ on http://localhost:8000
#   make clean
#
# The wasm build needs a clang with the wasm32 target and wasm-ld (lld).
# Override WASM_CC to point at another clang, e.g. one from a container.

CC       ?= cc
WASM_CC  ?= clang
CFLAGS   ?= -O2
WARN     := -std=c89 -pedantic -Wall -Wextra -Werror
INCLUDE  := -I. -Ibuild/gen -Idemo

COMPONENTS := main button input label
GENERATED  := $(COMPONENTS:%=build/gen/%.gen.h)
DEMO_SRC   := $(COMPONENTS:%=demo/%.c) $(COMPONENTS:%=demo/%.html)

WASM_FLAGS := --target=wasm32 $(WARN) -O2 -ffreestanding -nostdlib -mbulk-memory \
              -DCDOM_WASM -Wl,--no-entry -Wl,--strip-all \
              -Wl,--export=app_init -Wl,--export=app_frame \
              -Wl,--export=cdom_wasm_commands -Wl,--export=cdom_wasm_command_length \
              -Wl,--export=cdom_wasm_input_buffer -Wl,--export=cdom_wasm_input_size \
              -Wl,--export=cdom_wasm_node_text -Wl,--export=cdom_wasm_event \
              -Wl,--export=cdom_wasm_input

.PHONY: all test serve clean

all: dist/index.html dist/cdom.js dist/style.css dist/demo.wasm dist/string.wasm dist/ssr.html

build/cdomc: tools/cdomc.c cdom.h
	@mkdir -p build
	$(CC) $(WARN) $(CFLAGS) -o $@ tools/cdomc.c

build/gen/%.gen.h: demo/%.html $(COMPONENTS:%=demo/%.html) build/cdomc
	@mkdir -p build/gen
	build/cdomc $< $@

dist/demo.wasm: $(DEMO_SRC) $(GENERATED) cdom.h
	@mkdir -p dist
	$(WASM_CC) $(WASM_FLAGS) $(INCLUDE) -o $@ demo/main.c

dist/string.wasm: demo_string/app.c cdom.h
	@mkdir -p dist
	$(WASM_CC) $(WASM_FLAGS) $(INCLUDE) -o $@ demo_string/app.c

build/ssr: demo/ssr.c $(DEMO_SRC) $(GENERATED) cdom.h
	$(CC) $(WARN) $(CFLAGS) $(INCLUDE) -o $@ demo/ssr.c

dist/ssr.html: build/ssr
	@mkdir -p dist
	build/ssr > $@

dist/%: web/%
	@mkdir -p dist
	cp $< $@

build/test_native: tests/test_native.c $(DEMO_SRC) $(GENERATED) cdom.h
	$(CC) $(WARN) $(CFLAGS) $(INCLUDE) -o $@ tests/test_native.c

build/test_tiny: tests/test_tiny.c $(DEMO_SRC) $(GENERATED) cdom.h
	$(CC) $(WARN) $(CFLAGS) $(INCLUDE) -o $@ tests/test_tiny.c

test: build/test_native build/test_tiny
	build/test_native
	build/test_tiny

serve: all
	cd dist && python3 -m http.server 8000

clean:
	rm -rf build dist
