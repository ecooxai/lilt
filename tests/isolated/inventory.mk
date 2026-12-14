# C source-only compatibility check. No JS engine or JS runtime is linked.
.PHONY: isolated-inventory
isolated-inventory: isolated-scan $(ISO)/lilt-inventory
$(ISO)/inventory.o: tests/isolated/page.c tests/isolated/inventory.mk | $(ISO)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BUNDLE_OPTS) -DLILT_SOURCE_ONLY_FRAME -c $< -o $@
$(ISO)/lilt-inventory: $(ISO)/bundle-main.o $(ISO)/inventory.o $(OBS_LINK)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -lm -Wl,--no-export-dynamic -o $@
-include $(ISO)/inventory.d
