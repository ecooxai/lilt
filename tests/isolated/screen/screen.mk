# Explicit, integration-only. Never included by the application.
SCREEN_SRC := tests/isolated/screen
build/lilt-screen-viewer: $(SCREEN_SRC)/viewer.c $(SCREEN_SRC)/wire.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror $< -o $@ $(LDLIBS)
build/lilt-screen-clip: $(SCREEN_SRC)/clip.c $(SCREEN_SRC)/wire.h media/inline_video.c media/inline_video.h media/decoder/launch.h build/lilt-media
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -DLILT_MEDIA_ISOLATED $< media/inline_video.c -o $@ $(LDLIBS)
.PHONY: screen-check-build
screen-check-build: build/lilt-screen-viewer build/lilt-screen-clip
