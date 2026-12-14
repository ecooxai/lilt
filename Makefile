CC ?= cc
PKGS = gtk+-3.0 libsoup-3.0
CPPFLAGS += -I. $(shell pkg-config --cflags $(PKGS))
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic
LDLIBS += $(shell pkg-config --libs $(PKGS)) -lm
ENGINE = src/dom.c src/net.c src/style.c src/render.c src/home.c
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

