# Optional synthetic V8 observer; never linked into the browser or network
# loader. Include Makefile, tests/observer/build.mk and tests/isolated/build.mk
# first. Keep all Lilt code C; use the same already-pinned V8 archives.
V8ISO := $(ISO)/v8
V8ISO_COMMON := -DLILT_V8 -DLILT_V8_OBSERVER -DLILT_ENTRY_FRAME -DLILT_ISOLATED_ENTRY -ffunction-sections -fdata-sections -MMD -MP
V8ISO_LINK := -Wl,--gc-sections,-z,now,-z,noexecstack -s $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -lstdc++ -lm -ldl -pthread
.PHONY: isolated-v8 isolated-v8-controls
isolated-v8: isolated-scan $(V8ISO)/lilt-page $(V8ISO)/lilt-bundle
isolated-v8-controls: isolated-v8
	/usr/bin/python3 -B -O tests/isolated/v8_controls.py
$(V8ISO):
	mkdir -p $@
$(V8ISO)/bundle-main.o $(V8ISO)/bundle-realm.o: private V8ISO_EXTRA = -DLILT_BUNDLE_FRAME
$(V8ISO)/main.o $(V8ISO)/bundle-main.o: tests/observer/main.c tests/isolated/build-v8.mk | $(V8ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(V8ISO_COMMON) $(V8ISO_EXTRA) -c $< -o $@
$(V8ISO)/realm.o $(V8ISO)/bundle-realm.o: tests/isolated/realm.c tests/isolated/build-v8.mk | $(V8ISO)
	$(CC) -I. $(JS_CFLAGS) $(V8ISO_COMMON) $(V8ISO_EXTRA) -c $< -o $@
$(V8ISO)/lilt-page: $(V8ISO)/main.o $(ISO)/page.o $(V8ISO)/realm.o $(OBS_LINK) $(V8_LIBS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(V8ISO_LINK) -o $@.new
	mv -f $@.new $@
$(V8ISO)/lilt-bundle: $(V8ISO)/bundle-main.o $(ISO)/bundle.o $(V8ISO)/bundle-realm.o $(OBS_LINK) $(V8_LIBS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(V8ISO_LINK) -o $@.new
	mv -f $@.new $@
-include $(V8ISO)/main.d $(V8ISO)/realm.d $(V8ISO)/bundle-main.d $(V8ISO)/bundle-realm.d
