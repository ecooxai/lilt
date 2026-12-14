# Independent synthetic .invalid profile only. No new origin, request
# path, interpreter or permissions; reuse the exact offline QuickJS core.
PARTIAL_OUT := build/isolated/partial
PARTIAL_FLAGS := $(OFFLINE_FLAGS) -DLILT_PARTIAL_SURFACE
PARTIAL_INPUTS := build/lilt-screen-viewer $(SURFACE)/lilt-partial-guest $(ISO)/clean
$(SURFACE)/partial-guest.o: $(OFFLINE_SRC)/guest.c $(OFFLINE_SRC)/partial.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PARTIAL_FLAGS) -c $< -o $@
$(SURFACE)/partial-page.o: tests/isolated/page.c $(OFFLINE_SRC)/partial.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PARTIAL_FLAGS) -c $< -o $@
$(SURFACE)/lilt-partial-guest: $(SURFACE)/partial-guest.o $(SURFACE)/partial-page.o $(SURFACE)/composed-realm.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK)) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
$(SURFACE)/partial.h: $(PARTIAL_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py --partial $(PARTIAL_INPUTS)
$(PARTIAL_OUT)/lilt-partial: $(OFFLINE_SRC)/main.c $(OFFLINE_SRC)/partial.mk $(LAB_SRC)/launch.h $(SURFACE)/partial.h
	$(CC) -I. $(LAB_FLAGS) $(PARTIAL_FLAGS) -MF $(SURFACE)/partial-main.d $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
	chmod 0500 $@
.PHONY: lilt-partial
lilt-partial: $(PARTIAL_OUT)/lilt-partial $(ISO)/lilt-scan
	printf '%s\n' '63d3ba759d12804c5b31a9d5940d855c1820d1f5999e6b0872eb1c7ff045fbc9  $(FACE_COPYRIGHT)' | sha256sum -c -
	install -m0444 $(FACE_COPYRIGHT) $(PARTIAL_OUT)/LICENSE-DejaVu
-include $(SURFACE)/partial-guest.d $(SURFACE)/partial-page.d $(SURFACE)/partial-main.d
