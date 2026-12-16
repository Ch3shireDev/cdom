# CDOM build. Targets:
#   make          native tools, generated headers, wasm, static site in dist/
#   make test     native tests (gcc/clang, -std=c89 -pedantic)
#   make serve    serve dist/ on http://localhost:8000
#   make new NAME=myapp   copy starter/ to apps/myapp, your own app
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
              -Wl,--export=cdom_wasm_input -Wl,--export=cdom_assert_line

TUTORIAL_SRC := starter/app.c starter/app.html starter/Makefile demo/main.html demo/button.c demo/button.html \
                attiny/status.c attiny/status.html attiny/Makefile

.PHONY: all test serve clean new

all: dist/index.html dist/tutorial.html dist/attiny.html dist/src/attiny/serial.txt dist/cdom.js dist/style.css dist/demo.wasm dist/string.wasm \
     dist/starter.wasm dist/ssr.html $(TUTORIAL_SRC:%=dist/src/%)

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

dist/starter.wasm: starter/app.c starter/app.html cdom.h tools/cdomc.c
	@mkdir -p dist
	$(MAKE) -C starter dist/app.wasm
	cp starter/dist/app.wasm $@

# What the ATtiny sends over serial, produced by the same code built for the host.
dist/src/attiny/serial.txt: attiny/status.c attiny/status.html cdom.h tools/cdomc.c
	@mkdir -p $(dir $@)
	$(MAKE) -C attiny build/status_host
	attiny/build/status_host > $@

# Sources shown on the tutorial page are the real files, copied at build time.
dist/src/%: %
	@mkdir -p $(dir $@)
	cp $< $@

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

new:
	@test -n "$(NAME)" || { echo "usage: make new NAME=myapp"; exit 1; }
	@test ! -e apps/$(NAME) || { echo "apps/$(NAME) already exists"; exit 1; }
	@mkdir -p apps/$(NAME)
	cp -R starter/app.c starter/app.html starter/Makefile starter/public apps/$(NAME)/
	@echo
	@echo "Created apps/$(NAME). Now run:"
	@echo "  cd apps/$(NAME) && make serve"

serve: all
	cd dist && python3 -m http.server 8000

clean:
	$(MAKE) -C starter clean
	$(MAKE) -C attiny clean
	rm -rf build dist
