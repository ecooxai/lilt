# A separate test image. Uses the original disconnected interpreter marks,
# never links an acquisition broker, surface, network, V8 or device helper.
CHECK := $(LAB)/check
SAMPLE := $(PBOX)/check
CFLAGS_CHECK := -I. -I$(SAMPLE) -DLILT_OFFLINE_PAIR -DLILT_ENTRY_FRAME -DLILT_OFFLINE_SURFACE -DLILT_PAIR_ADMISSION -ffunction-sections -fdata-sections -MMD -MP
.PHONY: checked-pair
checked-pair: $(SAMPLE)/guest $(SAMPLE)/judge $(ISO)/clean
$(SAMPLE):
	mkdir -p $@
$(SAMPLE)/pair_verifier.h $(SAMPLE)/proof.json $(SAMPLE)/admit_policy.h &: $(LAB)/keys.py $(LAB)/corpus.py $(CHECK)/cohort.py $(CHECK)/prepare.py tests/isolated/page.c tests/isolated/static.h tests/isolated/path.h tests/isolated/flow_copy.py tests/isolated/flow_marks.h | $(SAMPLE)
	/usr/bin/python3 -B -O $(CHECK)/prepare.py
$(SAMPLE)/entry.o: $(LAB)/entry.c $(LAB)/wire.h $(SAMPLE)/pair_verifier.h $(SAMPLE)/proof.json $(CHECK)/build.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CFLAGS_CHECK) -c $< -o $@
$(SAMPLE)/plan.o: $(LAB)/plan.c $(LAB)/wire.h $(CHECK)/admit.h $(SAMPLE)/admit_policy.h $(CHECK)/build.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CFLAGS_CHECK) -c $< -o $@
$(SAMPLE)/realm.o: $(LAB)/realm.c $(LAB)/wire.h $(CHECK)/build.mk build/deps/qjs-policy.o | $(SAMPLE)
	$(CC) $(JS_CFLAGS) $(CFLAGS_CHECK) -DLILT_ISOLATED_ENTRY -c $< -o $@
$(SAMPLE)/judge: $(LAB)/judge.c $(LAB)/wire.h $(CHECK)/build.mk | $(SAMPLE)
	$(CC) $(CFLAGS) $(CFLAGS_CHECK) $< -o $@
$(SAMPLE)/guest: $(SAMPLE)/entry.o $(SAMPLE)/plan.o $(SAMPLE)/realm.o $(OBS_LINK) $(ISO)/qjs-flow.o build/deps/libqjs-core.a
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -l:libsodium.so.23 -o $@
-include $(SAMPLE)/entry.d $(SAMPLE)/plan.d $(SAMPLE)/realm.d $(SAMPLE)/judge.d
