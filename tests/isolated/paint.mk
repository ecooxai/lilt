# Synthetic only. No UI, profile, player, loader, network or GPU broker.
PAINT := $(ISO)/paint
.PHONY: isolated-paint
isolated-paint: $(ISO)/clean $(ISO)/lilt-page $(PAINT)/lilt-page
$(PAINT)/page.o: tests/isolated/page.c tests/isolated/paint.h tests/isolated/paint.mk
	mkdir -p $(@D)
	$(CC) -DLILT_ENTRY_FRAME -DLILT_PINNED_PAINT $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(PAINT)/render.o: src/render.c tests/isolated/paint.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(PAINT)/lilt-page: $(ISO)/main.o $(PAINT)/page.o $(ISO)/realm.o $(PAINT)/render.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
-include $(PAINT)/page.d $(PAINT)/render.d
