# Strictly private, isolated one-arm lab. No target invokes a URL.
TX_SRC := tests/isolated/provenance
TX_OUT := build/isolated/provenance
TX_FLAGS := $(TTFLAGS) -DLILT_PRIVATE_SINGLE_ARM -DLILT_SEALED_STILL
.PHONY: private-provenance
private-provenance: private-fields $(TX_OUT)/unit $(TX_OUT)/raw $(TX_OUT)/review $(TX_OUT)/start
$(TX_OUT):
	mkdir -p $@
$(TX_OUT)/unit.o: $(TX_SRC)/unit.c $(TX_SRC)/build.mk | $(TX_OUT)
	$(CC) $(FC) -DLILT_PRIVATE_BOOT_ASSET -c $< -o $@
$(TX_OUT)/unit: $(TX_OUT)/unit.o $(OBSERVER)/src/identity.o
	$(CC) $(FL) $^ $(shell pkg-config --libs libsoup-3.0) -Wl,--no-export-dynamic -lm -o $@
$(TX_OUT)/record.o: $(TX_SRC)/record.c $(TX_SRC)/build.mk | $(TX_OUT)
	$(CC) $(FC) -c $< -o $@
$(TX_OUT)/review.o: $(TX_SRC)/guest.c $(TX_SRC)/build.mk | $(TX_OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TX_FLAGS) -DLILT_NO_PROGRAM -c $< -o $@
$(TX_OUT)/review: $(TX_OUT)/review.o $(TX_OUT)/record.o $(TTBOX)/policy.o $(OBS_LINK)
	$(CC) $(FL) $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -lm -o $@
$(TX_OUT)/start.o: $(TX_SRC)/guest.c $(TX_SRC)/build.mk | $(TX_OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TX_FLAGS) -DLILT_BOOTSTRAP_SESSION -c $< -o $@
$(TX_OUT)/realm.o: $(TX_SRC)/realm.c $(TX_SRC)/build.mk build/deps/qjs-policy.o | $(TX_OUT)
	$(CC) $(JS_CFLAGS) $(TTFLAGS) -DLILT_ISOLATED_ENTRY -DLILT_BOOTSTRAP_SESSION -c $< -o $@
$(TX_OUT)/start: $(TX_OUT)/start.o $(TX_OUT)/realm.o $(TX_OUT)/record.o $(BOOT)/paint.o $(TTBOX)/policy.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(FL) $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -l:libsodium.so.23 -o $@
-include $(TX_OUT)/unit.d $(TX_OUT)/review.d $(TX_OUT)/record.d $(TX_OUT)/start.d $(TX_OUT)/realm.d
$(TX_OUT)/raw.o: $(TX_SRC)/raw.c $(TX_SRC)/build.mk | $(TX_OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TX_FLAGS) -c $< -o $@
$(TX_OUT)/raw: $(TX_OUT)/raw.o $(TX_OUT)/record.o $(TTBOX)/policy.o
	$(CC) $(FL) $^ $(shell pkg-config --libs gio-2.0) -Wl,--no-export-dynamic -lm -o $@
-include $(TX_OUT)/raw.d
