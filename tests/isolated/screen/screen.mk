# Explicit, integration-only. Never included by the application.
SCREEN_SRC := tests/isolated/screen
build/lilt-screen-viewer: $(SCREEN_SRC)/viewer.c $(SCREEN_SRC)/wire.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror $< -o $@ $(LDLIBS)
build/lilt-screen-clip: $(SCREEN_SRC)/clip.c $(SCREEN_SRC)/wire.h media/inline_video.c media/inline_video.h media/decoder/launch.h build/lilt-media
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -DLILT_MEDIA_ISOLATED $< media/inline_video.c -o $@ $(LDLIBS)
.PHONY: screen-check-build
screen-check-build: build/lilt-screen-viewer build/lilt-screen-clip
# Synthetic HTTPS, separately linked roles. Invoke after tests/{observer,
# isolated}/build.mk and tests/isolated/paint.mk.
SURFACE := build/isolated/screen
$(SURFACE)/catalog.h: $(SCREEN_SRC)/fixture.py $(SCREEN_SRC)/catalog.py $(SCREEN_SRC)/catalog-view.js $(SCREEN_SRC)/catalog-model.js $(SCREEN_SRC)/actions.js $(SCREEN_SRC)/film.js $(SCREEN_SRC)/film.py tests/isolated/paint.html
	mkdir -p $(@D)
	/usr/bin/python3 -B $(SCREEN_SRC)/fixture.py $@
$(SURFACE)/bridge.o: $(SCREEN_SRC)/bridge.c $(SURFACE)/catalog.h $(SCREEN_SRC)/screen.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(SURFACE)/lilt-bridge: $(SURFACE)/bridge.o $(OBSERVER)/src/identity.o $(OBSERVER)/src/origin.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(shell pkg-config --libs libsoup-3.0) -lm -Wl,--no-export-dynamic -o $@
-include $(SURFACE)/bridge.d
# "TEST_NETWORK" here enables the existing synthetic Fetch task object
# only. There is neither a network implementation nor a direct js pipe.
$(SURFACE)/realm.o: $(SCREEN_SRC)/realm.c $(SCREEN_SRC)/screen.mk build/deps/qjs-policy.o
	mkdir -p $(@D)
	$(CC) -I. $(JS_CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -DLILT_TEST_NETWORK -DLILT_ISOLATED_ENTRY -c $< -o $@
$(SURFACE)/guest.o: $(SCREEN_SRC)/guest.c $(SURFACE)/catalog.h $(SCREEN_SRC)/screen.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -DLILT_ISOLATED_ENTRY -c $< -o $@
$(SURFACE)/render.o: src/render.c src/grid_text.h $(SCREEN_SRC)/screen.mk $(SURFACE)/catalog.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_GRID_TEXT -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
-include $(SURFACE)/render.d
$(SURFACE)/lilt-guest: $(SURFACE)/guest.o $(SURFACE)/realm.o $(SURFACE)/render.o $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo) -Wl,--no-export-dynamic -o $@
.PHONY: screen-https
screen-https: build/lilt-screen-viewer $(ISO)/clean $(SURFACE)/lilt-bridge $(SURFACE)/lilt-guest
-include $(SURFACE)/realm.d $(SURFACE)/guest.d

build/lilt-screen-player: $(SCREEN_SRC)/player.c $(SCREEN_SRC)/film.h $(SCREEN_SRC)/wire.h media/inline_video.c media/inline_video.h media/decoder/launch.h build/lilt-media
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -DLILT_MEDIA_ISOLATED $< media/inline_video.c -o $@ $(LDLIBS)
.PHONY: screen-movie
screen-movie: screen-https build/lilt-screen-player

build/lilt-screen-clock: $(SCREEN_SRC)/clock.c $(SCREEN_SRC)/film.h $(SCREEN_SRC)/wire.h media/incremental/progress.c media/incremental/progress.h media/incremental/wire.h media/incremental/track_internal.h media/mse/mse.c media/mse/mse.h media/mse/types.h build/lilt-progress
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror $< media/incremental/progress.c media/mse/mse.c -o $@ $(LDLIBS)
.PHONY: screen-stream
screen-stream: screen-movie build/lilt-screen-clock
