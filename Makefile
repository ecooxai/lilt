CC ?= cc
PKGS = gtk+-3.0 libsoup-3.0 epoxy
CPPFLAGS += -I. $(shell pkg-config --cflags $(PKGS))
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic
LDLIBS += $(shell pkg-config --libs $(PKGS)) -lm
ENGINE = src/controls.c src/identity.c src/compositor.c src/scripts.c src/dom.c src/net.c src/style.c src/render.c src/home.c
MEDIA = $(wildcard media/*.c)
ifneq ($(MEDIA),)
CPPFLAGS += -DLILT_MEDIA
endif
SOURCES = $(ENGINE) src/main.c src/browser.c $(MEDIA)
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES))
.PHONY: all check
all: build/lilt
build/lilt: $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@
build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
-include $(OBJECTS:.o=.d)
build/check: tests/check.c $(ENGINE) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(ENGINE) $(LDLIBS) -o $@
check: build/check
	./build/check

build/gui-test: tests/gui.c src/browser.c $(ENGINE) $(MEDIA) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(ENGINE) $(MEDIA) $(LDLIBS) -o $@
.PHONY: gui-check
gui-check: build/gui-test
	./build/gui-test


# Opt-in local JavaScript worker. No JavaScriptCore, Blink, or browser embedding.
.PHONY: scripts
scripts: build/lilt-js
build/deps/libqjs-core.a: tools/quickjs.sh
	sh tools/quickjs.sh
build/lilt-js: src/js_worker.c src/script_wire.h build/deps/libqjs-core.a
	$(CC) -O2 -Wall -std=c11 -isystem build/deps src/js_worker.c build/deps/libqjs-core.a -lm -lpthread -o $@

build/gl-test: tests/gl.c $(ENGINE) src/lilt.h src/compositor.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(ENGINE) $(LDLIBS) -o $@
.PHONY: gl-check
gl-check: build/gl-test
	./build/gl-test

build/ua-test: tests/ua.c src/browser.c $(ENGINE) $(MEDIA) src/lilt.h src/identity.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(ENGINE) $(MEDIA) $(LDLIBS) -o $@
.PHONY: ua-check
ua-check: build/ua-test all scripts
	@mkdir -p tmp
	/usr/bin/python3 tests/check_ua.py

APP_SUPPORT = $(filter-out build/src/main.o build/src/browser.o,$(OBJECTS))
build/controls: tests/controls.c $(APP_SUPPORT) src/lilt.h src/controls.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(APP_SUPPORT) $(LDLIBS) -o $@
build/controls-gui: tests/controls_gui.c src/browser.c $(APP_SUPPORT) src/lilt.h src/controls.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: controls-check
controls-check: build/controls build/controls-gui
	./build/controls
	/usr/bin/python3 tests/controls_loopback.py
