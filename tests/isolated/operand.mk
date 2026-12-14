# Separate comparison executable; never shipped or used by the preview.
.PHONY: operand
operand: isolated-bundle $(ISO)/lilt-operand
$(ISO)/qjs-operand.o: tests/isolated/operand.sh tests/isolated/operand_kinds.h build/deps/qjs-policy.o | $(ISO)
	CC="$(CC)" sh tests/isolated/operand.sh
$(ISO)/operand-realm.o: tests/isolated/realm.c tests/isolated/operand.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_OPERAND_TEST -c $< -o $@
$(ISO)/lilt-operand: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/operand-realm.o $(OBS_LINK) $(ISO)/qjs-operand.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/operand-realm.d
