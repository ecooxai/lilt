# Separate comparison executable; never shipped or used by the preview.
.PHONY: flow
flow: isolated-bundle $(ISO)/lilt-flow
$(ISO)/qjs-flow.o: tests/isolated/flow_copy.py tests/isolated/flow_marks.h tests/isolated/operand_kinds.h tests/isolated/interfaces.inc build/deps/qjs-policy.o | $(ISO)
	/usr/bin/python3 -B -O tests/isolated/flow_copy.py
	$(CC) -Ibuild/deps/quickjs-2026-06-04 -Itests/isolated -DLILT_TEST_FLOW_COPY -D_GNU_SOURCE -DCONFIG_VERSION='"2026-06-04"' -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c $(ISO)/quickjs-flow.c -o $@
$(ISO)/flow-realm.o: tests/isolated/realm.c tests/isolated/flow.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -DLILT_FLOW_TEST -c $< -o $@
$(ISO)/lilt-flow: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/flow-realm.o $(OBS_LINK) $(ISO)/qjs-flow.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/flow-realm.d
