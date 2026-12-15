# Only compiled on explicit request for disconnected, known input.
TTSRC := tests/isolated/typed
TTBOX := build/isolated/typed
TTFLAGS := -I. -I$(TTBOX) -DLILT_TYPED_FIXTURE -DLILT_ENTRY_FRAME -DLILT_OFFLINE_SURFACE -ffunction-sections -fdata-sections -MMD -MP
.PHONY: typed-controls
typed-controls: $(TTBOX)/check $(ISO)/clean
$(TTBOX):
	mkdir -p $@
$(TTBOX)/samples.h: $(TTSRC)/samples.py | $(TTBOX)
	/usr/bin/python3 -B -O $<
$(TTBOX)/host.o: $(TTSRC)/host.c $(TTSRC)/build.mk $(TTBOX)/samples.h | $(TTBOX)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TTFLAGS) -DLILT_SEALED_STILL -c $< -o $@
$(TTBOX)/policy.o: src/typed_policy.c src/typed_policy.h $(TTSRC)/build.mk | $(TTBOX)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TTFLAGS) -c $< -o $@
$(TTBOX)/realm.o: tests/isolated/realm.c $(TTSRC)/build.mk build/deps/qjs-policy.o | $(TTBOX)
	$(CC) $(JS_CFLAGS) $(TTFLAGS) -DLILT_ISOLATED_ENTRY -c $< -o $@
$(TTBOX)/check: $(TTBOX)/host.o $(TTBOX)/policy.o $(TTBOX)/realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(TTBOX)/host.d $(TTBOX)/policy.d $(TTBOX)/realm.d
