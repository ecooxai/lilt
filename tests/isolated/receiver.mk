# Synthetic-only comparison: identical QuickJS core and closed bundle.
.PHONY: isolated-receiver
isolated-receiver: isolated-bundle $(ISO)/lilt-receiver
$(ISO)/receiver-realm.o: tests/isolated/realm.c tests/isolated/receiver.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_RECEIVER_TEST -c $< -o $@
$(ISO)/lilt-receiver: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/receiver-realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/receiver-realm.d
