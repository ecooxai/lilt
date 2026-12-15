# Synthetic barrier, never installed, never linked to any HTTP or viewer
# target. Generates a finite signed fixture set, not a general script host.
LAB := tests/isolated/pair
PBOX := build/isolated/pair
PAIRFLAGS := -I. -I$(PBOX) -DLILT_OFFLINE_PAIR -DLILT_ENTRY_FRAME -ffunction-sections -fdata-sections -MMD -MP
.PHONY: offline-pair
offline-pair: $(PBOX)/guest $(PBOX)/judge $(ISO)/clean
$(PBOX):
	mkdir -p $@
$(PBOX)/pair_verifier.h $(PBOX)/proof.json &: $(LAB)/corpus.py $(LAB)/keys.py | $(PBOX)
	/usr/bin/python3 -B -O $(LAB)/keys.py
$(PBOX)/judge: $(LAB)/judge.c $(LAB)/wire.h | $(PBOX)
	$(CC) $(CFLAGS) $< -o $@
$(PBOX)/entry.o: $(LAB)/entry.c $(LAB)/wire.h $(PBOX)/pair_verifier.h $(PBOX)/proof.json $(LAB)/build.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PAIRFLAGS) -c $< -o $@
$(PBOX)/plan.o: $(LAB)/plan.c $(LAB)/wire.h $(LAB)/build.mk | $(PBOX)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PAIRFLAGS) -c $< -o $@
$(PBOX)/realm.o: $(LAB)/realm.c $(LAB)/wire.h $(LAB)/build.mk build/deps/qjs-policy.o | $(PBOX)
	$(CC) $(JS_CFLAGS) $(PAIRFLAGS) -DLILT_ISOLATED_ENTRY -c $< -o $@
$(PBOX)/guest: $(PBOX)/entry.o $(PBOX)/plan.o $(PBOX)/realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -l:libsodium.so.23 -o $@
-include $(PBOX)/entry.d $(PBOX)/plan.d $(PBOX)/realm.d
