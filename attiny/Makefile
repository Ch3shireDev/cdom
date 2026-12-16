# CDOM on an ATtiny85.
#
#   make          build build/status.hex with avr-gcc and print flash/RAM use
#   make host     run the same code on your PC; the page goes to stdout
#   make flash    program the chip with avrdude (USBasp by default)
#   make clean
#
# Needs avr-gcc, avr-libc and binutils-avr (Debian/Ubuntu/WSL:
# sudo apt install gcc-avr avr-libc binutils-avr avrdude).

CDOM       ?= ..
CC         ?= cc
AVR_CC     ?= avr-gcc
AVR_OBJCOPY ?= avr-objcopy
AVR_SIZE   ?= avr-size
MCU        ?= attiny85
F_CPU      ?= 8000000
PROGRAMMER ?= usbasp

WARN := -std=c89 -pedantic -Wall -Wextra -Werror
AVR_FLAGS := $(WARN) -Os -mmcu=$(MCU) -DF_CPU=$(F_CPU)UL -ffunction-sections -fdata-sections -Wl,--gc-sections

.PHONY: all host flash clean

# Static RAM budget: 512 bytes minus room for the stack (about 150 bytes at
# the deepest point, cdom_render_chunk; measured with -fstack-usage).
RAM_BUDGET ?= 360

all: build/status.hex
	$(AVR_SIZE) build/status.elf
	@$(AVR_SIZE) build/status.elf | awk 'NR == 2 { flash = $$1 + $$2; ram = $$2 + $$3; \
	  printf "flash %d / 8192 bytes, static RAM %d / 512 bytes (budget $(RAM_BUDGET))\n", flash, ram; \
	  if (flash > 8192 || ram > $(RAM_BUDGET)) { print "does not fit an ATtiny85"; exit 1 } }'

build/cdomc: $(CDOM)/tools/cdomc.c $(CDOM)/cdom.h
	@mkdir -p build
	$(CC) $(WARN) -O2 -o $@ $(CDOM)/tools/cdomc.c

build/status.gen.h: status.html build/cdomc
	build/cdomc status.html $@

build/status.elf: status.c build/status.gen.h $(CDOM)/cdom.h
	$(AVR_CC) $(AVR_FLAGS) -I$(abspath $(CDOM)) -I$(CURDIR)/build -o $(CURDIR)/$@ $(CURDIR)/status.c

build/status.hex: build/status.elf
	$(AVR_OBJCOPY) -O ihex -R .eeprom $< $@

build/status_host: status.c build/status.gen.h $(CDOM)/cdom.h
	$(CC) $(WARN) -O2 -I$(CDOM) -Ibuild -o $@ status.c

host: build/status_host
	build/status_host

flash: build/status.hex
	avrdude -c $(PROGRAMMER) -p t85 -U lfuse:w:0xe2:m -U flash:w:build/status.hex:i

clean:
	rm -rf build
