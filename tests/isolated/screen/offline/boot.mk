# Deliberately separate from the ordinary JS workers and live diagnostics.
# The executable only accepts hashes of synthetic scripts generated here.
.PHONY: synthetic-order synthetic-order-realm
synthetic-order-realm: $(SURFACE)/boot-realm.o
synthetic-order: $(ISO)/lilt-synthetic-order $(ISO)/lilt-sealed-control $(ISO)/lilt-scan $(ISO)/clean
$(ISO)/qjs-boot.o: tests/isolated/flow_copy.py tests/isolated/flow_marks.h tests/isolated/boot_marks.h tests/isolated/operand_kinds.h tests/isolated/interfaces.inc build/deps/qjs-policy.o | $(ISO)
	/usr/bin/python3 -B -O tests/isolated/flow_copy.py --boot-object
	$(CC) -Ibuild/deps/quickjs-2026-06-04 -Itests/isolated -DLILT_TEST_FLOW_COPY -DLILT_BOOT_ORDER -D_GNU_SOURCE -DCONFIG_VERSION='"2026-06-04"' -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c $(ISO)/quickjs-boot.c -o $@
$(SURFACE)/boot-realm.o: $(OFFLINE_SRC)/boot_realm.c $(OFFLINE_SRC)/boot.mk build/deps/qjs-policy.o
	mkdir -p $(@D)
	$(CC) -I. $(JS_CFLAGS) $(OFFLINE_FLAGS) -DLILT_ISOLATED_ENTRY -DLILT_FLOW_TEST -DLILT_BOOT_ORDER -c $< -o $@
$(SURFACE)/boot_pins.h: $(OFFLINE_SRC)/boot_cases.py $(OFFLINE_SRC)/bound.py $(OFFLINE_SRC)/partial.py $(OFFLINE_SRC)/verify.py tests/isolated/bundle.py
	mkdir -p $(@D)
	/usr/bin/python3 -B -O $< --pins > $@.tmp
	mv $@.tmp $@
$(SURFACE)/boot-sink.o: $(OFFLINE_SRC)/flow_sink.c $(OFFLINE_SRC)/boot.mk $(SURFACE)/boot_pins.h
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOUND_FLAGS) -I$(SURFACE) -DLILT_SEALED_HEALTH -DLILT_BOOT_ORDER -c $< -o $@
$(ISO)/lilt-synthetic-order: $(SURFACE)/boot-sink.o $(SURFACE)/bound-page.o $(SURFACE)/boot-realm.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK)) $(ISO)/qjs-boot.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
-include $(SURFACE)/boot-sink.d $(SURFACE)/boot-realm.d
