# Standalone, fixture-specific C browser lab. Not a production launcher.
LAB_SRC := $(SCREEN_SRC)/lab
LAB_OUT := build/isolated/capsule
LAB_FLAGS := -std=c11 -O2 -Werror -Wall -Wextra -Wpedantic -fstack-protector-strong -fPIE -pie -Wl,-z,noexecstack,-z,relro,-z,now
LAB_UI := $(SURFACE)/lilt-lab-view
LAB_ORIGINS := $(SURFACE)/lilt-origins
LAB_INPUTS := $(LAB_UI) $(LAB_ORIGINS) $(SURFACE)/lilt-guest $(SURFACE)/lilt-bridge $(ISO)/clean \
              build/lilt-screen-clock build/lilt-screen-player build/lilt-progress build/lilt-media
$(SURFACE)/lab-data.h: $(LAB_SRC)/payloads.py $(SCREEN_SRC)/film.py $(SCREEN_SRC)/fixture.py $(SURFACE)/catalog.h tmp/movie86/fragmented.mp4 tmp/live87/clock.mp4
	/usr/bin/python3 -B $(LAB_SRC)/payloads.py
$(LAB_ORIGINS): $(LAB_SRC)/origins.c $(LAB_SRC)/contract.h $(LAB_SRC)/lifecycle.h $(SCREEN_SRC)/film.h $(SCREEN_SRC)/plan.h $(SCREEN_SRC)/wire.h $(SURFACE)/catalog.h $(SURFACE)/lab-data.h
	$(CC) -I. $(LAB_FLAGS) $< $(shell pkg-config --cflags --libs glib-2.0 openssl) -o $@
$(LAB_UI): $(SCREEN_SRC)/viewer.c $(SCREEN_SRC)/wire.h $(LAB_SRC)/watch.h $(LAB_SRC)/lifecycle.h
	$(CC) -I. $(LAB_FLAGS) -DLILT_LAB_WATCH $< $(shell pkg-config --cflags --libs gtk+-3.0) -o $@
$(SURFACE)/package.h: $(LAB_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py $(LAB_INPUTS)
$(LAB_OUT)/lilt-lab: $(LAB_SRC)/controller.c $(LAB_SRC)/launch.h $(LAB_SRC)/contract.h $(LAB_SRC)/lifecycle.h $(LAB_SRC)/route.h $(LAB_SRC)/navigate.h $(SURFACE)/package.h $(SURFACE)/catalog.h $(SCREEN_SRC)/film.h $(SCREEN_SRC)/plan.h $(SCREEN_SRC)/wire.h
	$(CC) -I. $(LAB_FLAGS) $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
.PHONY: lab-prepare lilt-lab
lab-prepare: $(SURFACE)/package.h
lilt-lab: $(LAB_OUT)/lilt-lab
	install -m 0500 $(LAB_SRC)/demo.sh $(LAB_OUT)/demo.sh
	chmod 0500 $(LAB_OUT)/lilt-lab
