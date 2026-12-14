# Synthetic-only comparison: identical QuickJS core and closed bundle.
.PHONY: isolated-lineage
isolated-lineage: isolated-bundle $(ISO)/lilt-lineage
$(ISO)/lineage-realm.o: tests/isolated/realm.c tests/isolated/lineage.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_LINEAGE_TEST -c $< -o $@
$(ISO)/lilt-lineage: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/lineage-realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/lineage-realm.d
