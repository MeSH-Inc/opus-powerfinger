# SPDX-License-Identifier: MIT
# Needs Clang, Node and a WebAssembly linker. LLVM's wasm-ld or the one that
# comes with Rust will do.
CLANG = clang
WASM_LD = $(shell command -v wasm-ld || echo "$$(rustc --print sysroot)/lib/rustlib/$$(rustc -vV | sed -n 's/^host: //p')/bin/rust-lld -flavor wasm")
WARN = -std=c11 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror

OUT = ../build/laptop
PAGE = ../build/laptop-test.html
SOURCES = bridge.c ../core/powerfinger.c
SCRIPTS = page.html page.js device.js tasks.js bundle.mjs

$(PAGE): $(OUT)/core.wasm $(SCRIPTS)
	node bundle.mjs $(OUT)/core.wasm $@
	@echo "Open build/laptop-test.html in Chrome or Edge"

$(OUT)/core.wasm: $(SOURCES) ../core/powerfinger.h include/math.h Makefile
	mkdir -p $(OUT)
	$(CLANG) --target=wasm32 -nostdlibinc -fno-builtin -Iinclude -I../core $(WARN) -c bridge.c -o $(OUT)/bridge.o
	$(CLANG) --target=wasm32 -nostdlibinc -fno-builtin -Iinclude -I../core $(WARN) -c ../core/powerfinger.c -o $(OUT)/powerfinger.o
	$(WASM_LD) --no-entry --strip-all --allow-undefined --export=reset --export=step \
		$(OUT)/bridge.o $(OUT)/powerfinger.o -o $@

$(OUT)/native: test/native.c $(SOURCES) ../core/powerfinger.h Makefile
	mkdir -p $(OUT)
	$(CLANG) -I../core $(WARN) -fno-builtin -ffp-contract=off -o $@ test/native.c $(SOURCES) -lm

test: $(PAGE) $(OUT)/native
	node --test --test-timeout=60000 "test/*.test.mjs"

# Takes the computer's real cursor for a second or two. Ask whoever is using it.
real-mouse: $(PAGE)
	REAL_MOUSE=1 node --test --test-timeout=60000 test/page.test.mjs

# Copies the tested page to where GitHub Pages looks. Committing and pushing that
# puts it online.
docs: test
	mkdir -p ../docs
	cp $(PAGE) ../docs/index.html

.PHONY: test real-mouse docs
.DEFAULT_GOAL := $(PAGE)
