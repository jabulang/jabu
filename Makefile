VERSION := 1.15.1

CC      ?= cc
CFLAGS  := -std=c11 -Wall -Wextra -pedantic -DJABU_VERSION=\"$(VERSION)\"
SOURCES := $(wildcard src/*.c)
HEADERS := $(wildcard src/*.h)
PREFIX  ?= /usr/local
DIST    := jabu-$(VERSION)-linux-x86_64
WIN_CC  ?= x86_64-w64-mingw32-gcc
WIN_DIST := jabu-$(VERSION)-windows-x86_64
TCC_URL := https://download.savannah.gnu.org/releases/tinycc/tcc-0.9.27-win64-bin.zip

.PHONY: dist-arm64 dist-macos all debug runtime test install uninstall dist dist-windows clean

all: build/jabu

EMBEDDED := src/runtime_embedded.h src/std_embedded.h
EMBED_FROM := $(wildcard src/runtime/*.c src/runtime/std/*.c src/runtime/std/vendor/*.h src/std/*.jabu) tools/embed_runtime.py

# The runtime and the std are written into the compiler, so it works with no extra files.
$(EMBEDDED) &: $(EMBED_FROM)
	python3 tools/embed_runtime.py

build/jabu: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build
	$(CC) $(CFLAGS) -O2 $(SOURCES) -o $@

debug: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined $(SOURCES) -o build/jabu

runtime:
	python3 tools/embed_runtime.py

test: build/jabu
	@failed=0; \
	for file in tests/*.jabu; do \
		expected="$${file%.jabu}.out"; \
		if ./build/jabu run "$$file" 2>&1 | diff -q - "$$expected" > /dev/null; then \
			echo "  ok    $$file"; \
		else \
			echo "  FAIL  $$file"; \
			failed=1; \
		fi; \
	done; \
	cp tests/fmt/input.jabu build/fmt-test.jabu; \
	./build/jabu fmt build/fmt-test.jabu > /dev/null; \
	if diff -q build/fmt-test.jabu tests/fmt/expected.jabu > /dev/null && ./build/jabu fmt --check tests/fmt/expected.jabu > /dev/null; then \
		echo "  ok    tests/fmt"; \
	else \
		echo "  FAIL  tests/fmt"; \
		failed=1; \
	fi; \
	rm -f build/fmt-test.jabu; \
	for file in tests/runner/*_test.jabu; do \
		expected="$${file%.jabu}.out"; \
		if ./build/jabu test "$$file" 2>&1 | sed -E 's/ \([0-9.]+ m?s\)$$//' | diff -q - "$$expected" > /dev/null; then \
			echo "  ok    $$file"; \
		else \
			echo "  FAIL  $$file"; \
			failed=1; \
		fi; \
	done; \
	exit $$failed

install: build/jabu
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 build/jabu $(DESTDIR)$(PREFIX)/bin/jabu

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/jabu

dist: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build/$(DIST)
	$(CC) $(CFLAGS) -O2 -static $(SOURCES) -o build/$(DIST)/jabu
	cp README.md LICENSE CHANGELOG.md build/$(DIST)/
	cp -r examples docs build/$(DIST)/
	tar -C build -czf build/$(DIST).tar.gz $(DIST)
	@echo "created build/$(DIST).tar.gz"

# ARM64 Linux, for Raspberry Pi, ARM servers and Termux on Android.
# A static binary with musl, made with zig: pip install ziglang
ARM_DIST := jabu-$(VERSION)-linux-arm64
ARM_CC ?= python3 -m ziglang cc -target aarch64-linux-musl

dist-arm64: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build/$(ARM_DIST)
	$(ARM_CC) $(CFLAGS) -O2 -static $(SOURCES) -o build/$(ARM_DIST)/jabu
	cp README.md LICENSE CHANGELOG.md build/$(ARM_DIST)/
	cp -r examples docs build/$(ARM_DIST)/
	tar -C build -czf build/$(ARM_DIST).tar.gz $(ARM_DIST)
	@echo "created build/$(ARM_DIST).tar.gz"

# macOS, for Intel (x86_64) and Apple Silicon (arm64). Made with zig too.
# macOS has no static binaries: these link to the system's libSystem, which every Mac has.
MAC_CC ?= python3 -m ziglang cc
MAC_X64_DIST := jabu-$(VERSION)-macos-x86_64
MAC_ARM_DIST := jabu-$(VERSION)-macos-arm64

dist-macos: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build/$(MAC_X64_DIST) build/$(MAC_ARM_DIST)
	$(MAC_CC) -target x86_64-macos.11.0 $(CFLAGS) -O2 $(SOURCES) -o build/$(MAC_X64_DIST)/jabu
	$(MAC_CC) -target aarch64-macos.11.0 $(CFLAGS) -O2 $(SOURCES) -o build/$(MAC_ARM_DIST)/jabu
	for dist in $(MAC_X64_DIST) $(MAC_ARM_DIST); do \
		cp README.md LICENSE CHANGELOG.md build/$$dist/ && \
		cp -r examples docs build/$$dist/ && \
		tar -C build -czf build/$$dist.tar.gz $$dist && \
		echo "created build/$$dist.tar.gz" || exit 1; \
	done

dist-windows: $(SOURCES) $(HEADERS) $(EMBEDDED)
	@mkdir -p build/$(WIN_DIST)
	$(WIN_CC) $(CFLAGS) -O2 -static $(SOURCES) -o build/$(WIN_DIST)/jabu.exe
	cp README.md LICENSE CHANGELOG.md build/$(WIN_DIST)/
	cp -r examples docs licenses build/$(WIN_DIST)/
	@test -f build/tcc-win64.zip || curl -fL -o build/tcc-win64.zip $(TCC_URL)
	rm -rf build/tcc-extract build/$(WIN_DIST)/tcc
	mkdir -p build/tcc-extract
	unzip -q build/tcc-win64.zip -d build/tcc-extract
	cp -r "$$(dirname "$$(find build/tcc-extract -name tcc.exe | head -1)")" build/$(WIN_DIST)/tcc
	@test -f build/$(WIN_DIST)/tcc/tcc.exe || (echo "error: tcc.exe was not found in the TinyCC download" && exit 1)
	cd build && rm -f $(WIN_DIST).zip && zip -qr $(WIN_DIST).zip $(WIN_DIST)
	@echo "created build/$(WIN_DIST).zip"

clean:
	rm -rf build
