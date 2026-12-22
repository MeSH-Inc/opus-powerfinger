# SPDX-License-Identifier: MIT
#
# make         builds ../build/firmware/zephyr/zephyr.uf2, to copy onto the Pico
# make test    builds it, then runs it in an emulated Pico (downloaded once)
#
# The real path, because Zephyr's build fails through a symbolic link.
SDK := $(realpath $(or $(SDK),$(HOME)/.powerfinger-sdk/zephyr-4.4.3))
OUT = ../build/firmware

export ZEPHYR_BASE = $(SDK)/zephyr
export ZEPHYR_SDK_INSTALL_DIR = $(SDK)/zephyr-sdk-1.0.1
export ZEPHYR_TOOLCHAIN_VARIANT = zephyr

firmware: $(OUT)/build.ninja
	cmake --build $(OUT)

$(OUT)/build.ninja: CMakeLists.txt
	cmake -GNinja -S . -B $(OUT) -DBOARD=rpi_pico \
	  -DPython3_EXECUTABLE=$(SDK)/venv/bin/python \
	  "-DZEPHYR_MODULES=$(SDK)/modules/hal/cmsis_6;$(SDK)/modules/hal/rpi_pico"

EMULATOR = ../build/emulator/rp2040js
EMULATOR_URL = https://registry.npmjs.org/rp2040js/-/rp2040js-1.4.2.tgz
EMULATOR_SHA512 = f44c51d5c8269d4e9bc74e81cf42edcb4387ff2fa544dfacd2d24a03f7e7cfa949b7b0a971c8bf017990cb40b9144df2e49d1ff9fe9fd906e7affceb5f42703b

$(EMULATOR)/package.json:
	mkdir -p $(EMULATOR)
	curl -sSfo $(EMULATOR).tgz $(EMULATOR_URL)
	echo "$(EMULATOR_SHA512)  $(EMULATOR).tgz" | shasum -a 512 -c
	tar xzf $(EMULATOR).tgz -C $(EMULATOR) --strip-components 1

../build/test_reports: test/test_reports.c src/reports.c src/reports.h Makefile
	cc -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
	  -fsanitize=address,undefined -fno-sanitize-recover=all \
	  -o $@ test/test_reports.c src/reports.c

test: firmware ../build/test_reports $(EMULATOR)/package.json
	../build/test_reports
	node --test test/*.test.mjs

.PHONY: firmware test
.DEFAULT_GOAL := firmware
