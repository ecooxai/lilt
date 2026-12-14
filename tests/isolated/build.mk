# Deliberately separate from packaged browser and persistent preview.
ISO := build/isolated
.PHONY: isolated-page isolated-loader
isolated-loader: $(ISO)/loader $(ISO)/clean
isolated-page: isolated-loader $(ISO)/lilt-page
$(ISO):
	mkdir -p $@
$(ISO)/clean: tests/isolated/clean.c | $(ISO)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 $< -o $@
$(ISO)/loader: tests/isolated/loader.c tests/isolated/path.h tests/isolated/targets.h tests/observer/observe.h src/identity.c src/identity.h tests/isolated/build.mk | $(ISO)
	$(CC) -I. -DLILT_ENTRY_FRAME $(CFLAGS) $(shell pkg-config --cflags libsoup-3.0) $< src/identity.c $(shell pkg-config --libs libsoup-3.0) -o $@
$(ISO)/page.o: tests/isolated/page.c tests/isolated/build.mk | $(ISO)
	$(CC) -DLILT_ENTRY_FRAME $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(ISO)/main.o: tests/observer/main.c tests/isolated/build.mk | $(ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_ENTRY_FRAME -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(ISO)/realm.o: tests/isolated/realm.c tests/isolated/build.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) -DLILT_ISOLATED_ENTRY -DLILT_ENTRY_FRAME -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(ISO)/lilt-page: $(ISO)/main.o $(ISO)/page.o $(ISO)/realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/main.d $(ISO)/page.d $(ISO)/realm.d
.PHONY: isolated-scan
isolated-scan: isolated-loader $(ISO)/lilt-scan
$(ISO)/scan.o: tests/isolated/page.c tests/isolated/build.mk | $(ISO)
	$(CC) -DLILT_ENTRY_FRAME -DLILT_SCAN_FRAME $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(ISO)/scan-main.o: tests/observer/main.c tests/isolated/build.mk | $(ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_ENTRY_FRAME -DLILT_SCAN_FRAME -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(ISO)/lilt-scan: $(ISO)/scan-main.o $(ISO)/scan.o $(OBS_LINK)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -lm -Wl,--no-export-dynamic -o $@
-include $(ISO)/scan-main.d $(ISO)/scan.d
.PHONY: isolated-bundle
isolated-bundle: isolated-scan $(ISO)/lilt-bundle
BUNDLE_OPTS := -DLILT_ENTRY_FRAME -DLILT_BUNDLE_FRAME -ffunction-sections -fdata-sections -MMD -MP
$(ISO)/bundle.o: tests/isolated/page.c tests/isolated/build.mk | $(ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -c $< -o $@
$(ISO)/bundle-main.o: tests/observer/main.c tests/isolated/build.mk | $(ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -c $< -o $@
$(ISO)/bundle-realm.o: tests/isolated/realm.c tests/isolated/build.mk build/deps/qjs-policy.o | $(ISO)
	$(CC) -I. $(JS_CFLAGS) $(BUNDLE_OPTS) -DLILT_ISOLATED_ENTRY -c $< -o $@
$(ISO)/lilt-bundle: $(ISO)/bundle-main.o $(ISO)/bundle.o $(ISO)/bundle-realm.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(ISO)/bundle-main.d $(ISO)/bundle.d $(ISO)/bundle-realm.d
