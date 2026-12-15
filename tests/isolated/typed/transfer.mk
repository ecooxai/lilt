# Standalone one-use teaching document, never part of the browser target.
.PHONY: typed-transfer
typed-transfer: $(TTBOX)/transfer $(ISO)/clean
$(TTBOX)/lesson_key.h: $(TTSRC)/seal.py $(TTSRC)/lesson.py | $(TTBOX)
	/usr/bin/python3 -B -O $<
$(TTBOX)/transfer.o: $(TTSRC)/transfer.c $(TTSRC)/transfer.mk $(TTBOX)/lesson_key.h | $(TTBOX)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TTFLAGS) -DLILT_SEALED_STILL -c $< -o $@
$(TTBOX)/transfer: $(TTBOX)/transfer.o $(TTBOX)/policy.o $(TTBOX)/realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -l:libsodium.so.23 -Wl,--no-export-dynamic -o $@
-include $(TTBOX)/transfer.d
