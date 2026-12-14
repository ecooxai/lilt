# Separate, single-document geometry preflight: no JS, no asset lane,
# no browser session, no Cairo pixel or window code. No fetch target.
MEASURE_FLAGS := $(ADMIT_FLAGS) -DLILT_LAYOUT_PROOF -DLILT_WATCH_METADATA
$(SURFACE)/measure-page.o: tests/isolated/page.c $(OFFLINE_SRC)/measure.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(MEASURE_FLAGS) -c $< -o $@
$(SURFACE)/measure-text.o: src/render.c src/embedded_text.h $(OFFLINE_SRC)/measure.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(MEASURE_FLAGS) $(shell pkg-config --cflags $(FACE_PKGS)) -DLILT_GRID_TEXT -DLILT_EMBEDDED_TEXT -c $< -o $@
$(SURFACE)/lilt-watch-admission: $(SURFACE)/admission-input.o $(SURFACE)/measure-page.o $(SURFACE)/measure-text.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o,$(OBS_LINK))
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(shell pkg-config --libs gdk-3.0 gio-2.0 pango freetype2 harfbuzz fribidi) -lm -Wl,--no-export-dynamic -o $@
.PHONY: lilt-watch-admission
lilt-watch-admission: $(SURFACE)/lilt-watch-admission $(ISO)/clean $(ISO)/loader
-include $(SURFACE)/measure-page.d $(SURFACE)/measure-text.d
