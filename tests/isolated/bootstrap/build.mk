# Disconnected, finite private startup. Never linked into Lilt desktop or a site runner.
BOOT_SRC := tests/isolated/bootstrap
BOOT := build/isolated/bootstrap
BOOTFLAGS := $(TTFLAGS) -I$(BOOT) -DLILT_BOOTSTRAP_SESSION
.PHONY: bootstrap-private
bootstrap-private: private-fields $(BOOT)/asset $(BOOT)/player
$(BOOT):
	mkdir -p $@
$(BOOT)/asset.o: $(FI)/collect.c $(BOOT_SRC)/build.mk | $(BOOT)
	$(CC) $(FC) -DLILT_PRIVATE_BOOT_ASSET -c $< -o $@
$(BOOT)/asset: $(BOOT)/asset.o $(OBSERVER)/src/identity.o
	$(CC) $(FL) $^ $(shell pkg-config --libs libsoup-3.0) -Wl,--no-export-dynamic -lm -o $@
$(BOOT)/fixture.h: $(BOOT_SRC)/fixtures.py $(BOOT_SRC)/controller.js | $(BOOT)
	/usr/bin/python3 -B -O $<
$(BOOT)/receipt.o: $(BOOT_SRC)/receipt.c $(BOOT_SRC)/build.mk $(BOOT)/fixture.h | $(BOOT)
	$(CC) $(FC) -I$(BOOT) -c $< -o $@
$(BOOT)/entry.o: $(BOOT_SRC)/entry.c $(BOOT_SRC)/build.mk | $(BOOT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOOTFLAGS) -DLILT_SEALED_STILL -c $< -o $@
$(BOOT)/realm.o: tests/isolated/realm.c $(BOOT_SRC)/build.mk build/deps/qjs-policy.o | $(BOOT)
	$(CC) $(JS_CFLAGS) $(BOOTFLAGS) -DLILT_ISOLATED_ENTRY -c $< -o $@
$(BOOT)/paint.o: src/render.c $(BOOT_SRC)/build.mk | $(BOOT)
	$(CC) $(FBASE) -DLILT_GRID_TEXT -c $< -o $@
$(BOOT)/player: $(BOOT)/entry.o $(BOOT)/realm.o $(BOOT)/receipt.o $(BOOT)/paint.o $(TTBOX)/policy.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(FL) $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
-include $(BOOT)/asset.d $(BOOT)/entry.d $(BOOT)/receipt.d $(BOOT)/realm.d $(BOOT)/paint.d
