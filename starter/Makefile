# A CDOM app. Everything you need:
#
#   make          build dist/ (app.wasm + index.html + cdom.js)
#   make serve    build, then serve it on http://localhost:8000
#   make check    compile the C natively with -std=c89 -pedantic (no clang needed)
#   make clean
#
# app.c + app.html is the root component. Any other name.c + name.html pair
# in this folder is a component you can use as <c-name ...>; include its .c
# file from app.c. Everything in public/ is copied into dist/ as it is.

# Where the CDOM checkout is: found automatically one to three levels up.
CDOM    ?= $(patsubst %/cdom.h,%,$(firstword $(wildcard ../cdom.h ../../cdom.h ../../../cdom.h)))
CC      ?= cc
WASM_CC ?= clang
PORT    ?= 8000

WARN := -std=c89 -pedantic -Wall -Wextra -Werror
HTML := $(wildcard *.html)
GEN  := $(HTML:%.html=build/%.gen.h)
SRC  := $(wildcard *.c)

EXPORTS := app_init app_frame cdom_wasm_commands cdom_wasm_command_length \
           cdom_wasm_input_buffer cdom_wasm_input_size cdom_wasm_node_text \
           cdom_wasm_event cdom_wasm_input cdom_assert_line
WASM_FLAGS := --target=wasm32 $(WARN) -O2 -ffreestanding -nostdlib -mbulk-memory -DCDOM_WASM \
              -Wl,--no-entry -Wl,--strip-all $(EXPORTS:%=-Wl,--export=%)

.PHONY: all serve check clean toolchain

all: dist/app.wasm dist/cdom.js $(patsubst public/%,dist/%,$(wildcard public/*))

build/cdomc: $(CDOM)/tools/cdomc.c $(CDOM)/cdom.h
	@mkdir -p build
	$(CC) $(WARN) -O2 -o $@ $(CDOM)/tools/cdomc.c

build/%.gen.h: %.html $(HTML) build/cdomc
	build/cdomc $< $@

dist/app.wasm: $(SRC) $(GEN) $(CDOM)/cdom.h | toolchain
	@mkdir -p dist
	$(WASM_CC) $(WASM_FLAGS) -I$(abspath $(CDOM)) -I$(CURDIR)/build -o $(CURDIR)/$@ $(CURDIR)/app.c

dist/cdom.js: $(CDOM)/web/cdom.js
	@mkdir -p dist
	cp $< $@

dist/%: public/%
	@mkdir -p dist
	cp $< $@

toolchain:
	@$(WASM_CC) --version >/dev/null 2>&1 || { \
	  echo "error: '$(WASM_CC)' not found. Install clang and lld:"; \
	  echo "  Ubuntu/Debian/WSL: sudo apt install clang lld"; \
	  echo "  macOS:             brew install llvm lld, then: make WASM_CC=\$$(brew --prefix llvm)/bin/clang"; \
	  exit 1; }

check: $(GEN)
	$(CC) $(WARN) -fsyntax-only -I$(CDOM) -Ibuild app.c
	@echo "app.c is valid C89"

serve: all
	@echo "Open http://localhost:$(PORT)  (Ctrl+C to stop)"
	cd dist && python3 -m http.server $(PORT)

clean:
	rm -rf build dist
