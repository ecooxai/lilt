# Bound fixed-identity offline records, isolated scanner, no live loader.
# The VM and viewer still get no network or media authority.
BOUND_OUT := build/isolated/bound
BOUND_FLAGS := $(PARTIAL_FLAGS) -DLILT_BOUND_SURFACE
BOUND_INPUTS := build/lilt-screen-viewer $(SURFACE)/lilt-bound-guest $(ISO)/clean
$(SURFACE)/bound-guest.o: $(OFFLINE_SRC)/guest.c $(OFFLINE_SRC)/bound.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOUND_FLAGS) -c $< -o $@
$(SURFACE)/bound-page.o: tests/isolated/page.c $(OFFLINE_SRC)/bound.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOUND_FLAGS) -c $< -o $@
$(SURFACE)/lilt-bound-guest: $(SURFACE)/bound-guest.o $(SURFACE)/bound-page.o $(SURFACE)/composed-realm.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK)) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
$(SURFACE)/bound.h: $(BOUND_INPUTS) $(LAB_SRC)/package.py
	/usr/bin/python3 -B $(LAB_SRC)/package.py --bound $(BOUND_INPUTS)
$(BOUND_OUT)/lilt-bound: $(OFFLINE_SRC)/main.c $(OFFLINE_SRC)/bound.mk $(LAB_SRC)/launch.h $(SURFACE)/bound.h
	$(CC) -I. $(LAB_FLAGS) $(BOUND_FLAGS) -MF $(SURFACE)/bound-main.d $< $(shell pkg-config --cflags --libs glib-2.0) -o $@
	chmod 0500 $@
.PHONY: lilt-bound
lilt-bound: $(BOUND_OUT)/lilt-bound $(ISO)/lilt-scan
	printf '%s\n' '63d3ba759d12804c5b31a9d5940d855c1820d1f5999e6b0872eb1c7ff045fbc9  $(FACE_COPYRIGHT)' | sha256sum -c -
	install -m0444 $(FACE_COPYRIGHT) $(BOUND_OUT)/LICENSE-DejaVu
-include $(SURFACE)/bound-guest.d $(SURFACE)/bound-page.d $(SURFACE)/bound-main.d
