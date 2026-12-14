# Standalone static channel; independent of lilt-present and metadata.
# No loader, external assets, interpreter, IPC script API or media.
STILL_OUT := build/isolated/still
STILL_FLAGS := $(OFFLINE_FLAGS) -DLILT_SEALED_STILL -DLILT_EMBEDDED_TEXT
STILL_INPUTS := build/lilt-screen-viewer $(SURFACE)/lilt-still-guest $(ISO)/clean
$(SURFACE)/still-guest.o: $(OFFLINE_SRC)/guest.c $(OFFLINE_SRC)/still.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STILL_FLAGS) -c $< -o $@
$(SURFACE)/still-page.o: tests/isolated/page.c $(OFFLINE_SRC)/still.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STILL_FLAGS) -c $< -o $@
$(SURFACE)/still-policy.o: $(OFFLINE_SRC)/still_policy.c $(OFFLINE_SRC)/still.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STILL_FLAGS) -c $< -o $@
# Reuse the checked embedded-face rasterizer with explicit glyph-fault reporting.
$(SURFACE)/lilt-still-guest: $(SURFACE)/still-guest.o $(SURFACE)/still-page.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK))
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
$(SURFACE)/still.h: $(STILL_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py --still $(STILL_INPUTS)
$(STILL_OUT)/lilt-still: $(OFFLINE_SRC)/main.c $(OFFLINE_SRC)/still.mk $(LAB_SRC)/launch.h $(SURFACE)/still.h
	$(CC) -I. $(LAB_FLAGS) $(STILL_FLAGS) -MF $(SURFACE)/still-main.d $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
	chmod 0500 $@
.PHONY: lilt-still
lilt-still: $(STILL_OUT)/lilt-still
	printf '%s\n' '63d3ba759d12804c5b31a9d5940d855c1820d1f5999e6b0872eb1c7ff045fbc9  $(FACE_COPYRIGHT)' | sha256sum -c -
	install -m0444 $(FACE_COPYRIGHT) $(STILL_OUT)/LICENSE-DejaVu
-include $(SURFACE)/still-policy.d $(SURFACE)/still-guest.d $(SURFACE)/still-page.d $(SURFACE)/still-main.d
