# Separate test-only consumer of the v5 native loader format. No network
# object or online command. Read after lab.mk; shares only its launcher.
OFFLINE_SRC := $(SCREEN_SRC)/offline
OFFLINE_OUT := build/isolated/presenter
OFFLINE_FLAGS := $(BUNDLE_OPTS) -DLILT_OFFLINE_SURFACE
OFFLINE_INPUTS := build/lilt-screen-viewer $(SURFACE)/lilt-composed $(ISO)/clean
$(SURFACE)/composed-guest.o: $(OFFLINE_SRC)/guest.c $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) -c $< -o $@
$(SURFACE)/composed-page.o: tests/isolated/page.c $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) -c $< -o $@
$(SURFACE)/composed-render.o: src/render.c src/grid_text.h $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_GRID_TEXT -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(SURFACE)/lilt-composed: $(SURFACE)/composed-guest.o $(SURFACE)/composed-page.o $(ISO)/bundle-realm.o $(SURFACE)/composed-render.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
$(SURFACE)/presenter.h: $(OFFLINE_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py --offline $(OFFLINE_INPUTS)
$(OFFLINE_OUT)/lilt-present: $(OFFLINE_SRC)/main.c $(OFFLINE_SRC)/offline.mk $(LAB_SRC)/launch.h $(SURFACE)/presenter.h
	$(CC) -I. $(LAB_FLAGS) $(OFFLINE_FLAGS) -MF $(SURFACE)/presenter-main.d $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
	chmod 0500 $@
.PHONY: lilt-present
lilt-present: $(OFFLINE_OUT)/lilt-present $(ISO)/lilt-scan
-include $(SURFACE)/composed-guest.d $(SURFACE)/composed-page.d $(SURFACE)/composed-render.d $(SURFACE)/presenter-main.d
