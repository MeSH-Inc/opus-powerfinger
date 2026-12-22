# SPDX-License-Identifier: MIT
# Needs the same tools as ../laptop.
shaky-line.svg: shaky-line.mjs ../laptop/device.js $(wildcard ../core/powerfinger.*)
	$(MAKE) -C ../laptop ../build/laptop/core.wasm
	node shaky-line.mjs
