# Separate comparison executable; never shipped or used by the preview.
.PHONY: lookup
lookup: isolated-bundle $(ISO)/lilt-lookup
$(ISO)/qjs-lookup.o: tests/isolated/lookup.sh build/deps/qjs-policy.o | $(ISO)
	CC="$(CC)" sh tests/isolated/lookup.sh
$(ISO)/lookup-realm.o: tests/isolated/realm.c tests/isolated/lookup.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_LOOKUP -c $< -o $@
$(ISO)/lilt-lookup: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/lookup-realm.o $(OBS_LINK) $(ISO)/qjs-lookup.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/lookup-realm.d
