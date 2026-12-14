# Fixture only; this path grants no new capabilities to any live observer.
SESSION := $(ISO)/session
.PHONY: isolated-session
isolated-session: $(ISO)/clean $(SESSION)/lilt-bundle
$(SESSION)/page.o: tests/isolated/page.c tests/isolated/session.h tests/isolated/session.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -DLILT_PINNED_SESSION -c $< -o $@
$(SESSION)/realm.o: tests/isolated/realm.c tests/observer/realm.c tests/isolated/session.mk build/deps/qjs-policy.o
	mkdir -p $(@D)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_PINNED_SESSION -c $< -o $@
$(SESSION)/lilt-bundle: $(ISO)/bundle-main.o $(SESSION)/page.o $(SESSION)/realm.o $(PAINT)/render.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
-include $(SESSION)/page.d $(SESSION)/realm.d
