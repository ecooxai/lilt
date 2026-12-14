# Two dedicated private test binaries; nothing here is a packaged renderer.
VIEW := $(ISO)/visible
.PHONY: isolated-view
isolated-view: $(ISO)/clean $(VIEW)/lilt-screen $(VIEW)/lilt-view
$(VIEW)/main.o: tests/isolated/view_guest.c tests/isolated/view.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -DLILT_PINNED_SESSION -DLILT_PINNED_VIEW -c $< -o $@
$(VIEW)/page.o: tests/isolated/page.c tests/isolated/session.h tests/isolated/view.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -DLILT_PINNED_SESSION -DLILT_PINNED_VIEW -c $< -o $@
$(VIEW)/lilt-screen: $(VIEW)/main.o $(VIEW)/page.o $(SESSION)/realm.o $(PAINT)/render.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
$(VIEW)/lilt-view: tests/isolated/view_gtk.c tests/isolated/view_wire.h tests/isolated/surface_pins.h tests/isolated/view.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,-z,now $< $(shell pkg-config --cflags --libs gtk+-3.0) -o $@
-include $(VIEW)/page.d $(VIEW)/main.d
