# Separate test-only consumer of the v5 native loader format. No network
# object or online command. Read after lab.mk; shares only its launcher.
OFFLINE_SRC := $(SCREEN_SRC)/offline
OFFLINE_OUT := build/isolated/presenter
OFFLINE_FLAGS := $(BUNDLE_OPTS) -DLILT_OFFLINE_SURFACE
OFFLINE_INPUTS := build/lilt-screen-viewer $(SURFACE)/lilt-composed $(ISO)/clean
$(SURFACE)/composed-guest.o: $(OFFLINE_SRC)/guest.c $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) -c $< -o $@
$(SURFACE)/composed-page.o: tests/isolated/page.c $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) -c $< -o $@
$(SURFACE)/composed-realm.o: tests/isolated/realm.c $(OFFLINE_SRC)/offline.mk build/deps/qjs-policy.o
	mkdir -p $(@D)
	$(CC) -I. $(JS_CFLAGS) $(OFFLINE_FLAGS) -DLILT_ISOLATED_ENTRY -c $< -o $@
# Pin redistributable system data at build time. Neither the guest nor the
# transport reads a font path. This target already requires x86-64 Linux.
FACE_SRC := /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
FACE_COPYRIGHT := /usr/share/doc/fonts-dejavu-core/copyright
FACE_PKGS := cairo-ft freetype2 harfbuzz fribidi
$(SURFACE)/composed-face.o: $(FACE_SRC) $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	install -m0444 $(FACE_SRC) $(@D)/dejavu.ttf
	cd $(@D) && printf '%s\n' '690243adfefe0ce154b547db6205794bd30ac4277275179517a90994f4980648  dejavu.ttf' | sha256sum -c -
	cd $(@D) && objcopy -I binary -O elf64-x86-64 -B i386:x86-64 --rename-section .data=.rodata,alloc,load,readonly,data,contents --add-section .note.GNU-stack=/dev/null dejavu.ttf $(@F)
$(SURFACE)/composed-style.o: src/style.c $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) -DLILT_EMBEDDED_TEXT -c $< -o $@
$(SURFACE)/composed-render.o: src/render.c src/embedded_text.h $(OFFLINE_SRC)/offline.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(OFFLINE_FLAGS) $(shell pkg-config --cflags $(FACE_PKGS)) -DLILT_GRID_TEXT -DLILT_EMBEDDED_TEXT -c $< -o $@
$(SURFACE)/lilt-composed: $(SURFACE)/composed-guest.o $(SURFACE)/composed-page.o $(SURFACE)/composed-realm.o $(SURFACE)/composed-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o,$(OBS_LINK)) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -Wl,--no-export-dynamic -o $@
$(SURFACE)/presenter.h: $(OFFLINE_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py --offline $(OFFLINE_INPUTS)
$(OFFLINE_OUT)/lilt-present: $(OFFLINE_SRC)/main.c $(OFFLINE_SRC)/offline.mk $(LAB_SRC)/launch.h $(SURFACE)/presenter.h
	$(CC) -I. $(LAB_FLAGS) $(OFFLINE_FLAGS) -MF $(SURFACE)/presenter-main.d $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
	chmod 0500 $@
.PHONY: lilt-present
lilt-present: $(OFFLINE_OUT)/lilt-present $(ISO)/lilt-scan
	printf '%s\n' '63d3ba759d12804c5b31a9d5940d855c1820d1f5999e6b0872eb1c7ff045fbc9  $(FACE_COPYRIGHT)' | sha256sum -c -
	install -m0444 $(FACE_COPYRIGHT) $(OFFLINE_OUT)/LICENSE-DejaVu
-include $(SURFACE)/composed-style.d $(SURFACE)/composed-realm.d $(SURFACE)/composed-guest.d $(SURFACE)/composed-page.d $(SURFACE)/composed-render.d $(SURFACE)/presenter-main.d
