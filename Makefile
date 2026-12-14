CC ?= cc
PKGS = gtk+-3.0 libsoup-3.0 epoxy
SYS_CFLAGS := $(shell pkg-config --cflags $(PKGS))
SYS_LIBS := $(shell pkg-config --libs $(PKGS))
CPPFLAGS += -I. $(SYS_CFLAGS)
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic
LDLIBS += $(SYS_LIBS) -lm -pthread
ENGINE = src/origin.c src/policy.c src/stream.c src/record.c src/controls.c src/identity.c src/js_choice.c src/compositor.c src/scripts.c src/dom.c src/net.c src/navigation.c src/find.c src/color.c src/style.c src/render.c src/home.c
MEDIA = $(wildcard media/*.c) media/mse/mse.c media/dual/dual.c
ISOLATION_READY := $(shell test -r media/decoder/build.sh && sh media/decoder/build.sh --available && echo yes)
ifeq ($(ISOLATION_READY),yes)
MEDIA += media/incremental/progress.c media/incremental/presenter.c media/splitprogress/split.c media/replay/replay.c
endif
ifneq ($(MEDIA),)
CPPFLAGS += -DLILT_MEDIA
endif
SOURCES = $(ENGINE) src/main.c src/browser.c $(MEDIA)
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES))
APP_SUPPORT := $(filter-out build/src/main.o build/src/browser.o,$(OBJECTS))
.PHONY: all check
all: build/lilt
build/lilt: $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@
build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
-include $(OBJECTS:.o=.d)
build/check: tests/check.c $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
check: build/check
	./build/check

build/gui-test: tests/gui.c src/browser.c $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
build/view-test: tests/viewport_gui.c src/browser.c $(APP_SUPPORT) src/lilt.h
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: gui-check
-include build/view-test.d build/geometry-test.d
build/geometry-test: tests/geometry_gui.c src/browser.c $(APP_SUPPORT) src/lilt.h
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: geometry-check
geometry-check: browser build/geometry-test
	/usr/bin/python3 tests/geometry.py
	/usr/bin/python3 tests/resolved.py
	for vm in quickjs v8; do timeout 30 xvfb-run -a -n 159 -s '-screen 0 1280x900x24' ./build/geometry-test $$vm || exit 1; done
.PHONY: viewport-check
viewport-check: browser build/view-test
	/usr/bin/python3 tests/viewport.py
	for vm in quickjs v8; do timeout 25 xvfb-run -a -n 155 -s '-screen 0 1280x900x24' ./build/view-test $$vm || exit 1; done

gui-check: build/gui-test
	./build/gui-test


# Opt-in local JavaScript worker. No JavaScriptCore, Blink, or browser embedding.
.PHONY: scripts
scripts: build/lilt-js
build/deps/libqjs-core.a: tools/quickjs.sh
	sh tools/quickjs.sh
URL_CORE = src/web_module.h src/web_tee.h src/web_abort.h src/web_request.h src/web_xhr.h src/web_stream.h src/web_response.h src/web_headers.h src/web_payload.h src/data/big5.h src/dom_mse.h src/dom_ranges.h media/timeline/timeline.h media/timeline/timeline.c media/mse/mse.c media/mse/mse.h media/mse/types.h src/encoding.h src/url_api.h src/url_params.h src/url_core.h src/origin.h src/origin.c
JS_CFLAGS = -O2 -Wall -std=c11 -isystem build/deps $(shell pkg-config --cflags gio-2.0)
JS_LIBS = build/deps/libqjs-core.a $(shell pkg-config --libs gio-2.0) -lm -lpthread
build/lilt-js: src/js_worker.c src/dom_rect.h src/dom_observe.h src/dom_view.h src/media_query.h src/worker_runtime.h src/capture_constants.h src/dom_permissions.h $(URL_CORE) src/dom_input.h src/dom_timer.h src/dom_session.h src/dom_tree.h src/dom_walk.h src/script_element.h src/dom_timing.h src/dom_template.h src/shadow.h src/dom_shadow.h src/markup_scan.h src/markup_wire.h src/dom_selector.h src/dom_attrs.h src/dom_attr_nodes.h src/dom_edit.h src/dom_mutation.h src/custom_name.h src/custom.h src/dom_custom.h src/dom_events.h src/dom_console.h src/dom_error.h src/dom_tokens.h src/cssom.h src/dom_resolved.h src/dom_declarations.h src/dom_live_style.h src/dom_named.h src/script_wire.h src/script_action.h build/deps/libqjs-core.a
	$(CC) $(JS_CFLAGS) src/js_worker.c src/origin.c media/mse/mse.c media/timeline/timeline.c $(JS_LIBS) -o $@

build/gl-test: tests/gl.c $(APP_SUPPORT) src/lilt.h src/compositor.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: gl-check
gl-check: build/gl-test
	./build/gl-test

build/ua-test: tests/ua.c src/browser.c $(APP_SUPPORT) src/lilt.h src/identity.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: ua-check
ua-check: build/ua-test all scripts
	@mkdir -p tmp
	/usr/bin/python3 tests/check_ua.py

build/controls: tests/controls.c $(APP_SUPPORT) src/lilt.h src/controls.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
build/controls-gui: tests/controls_gui.c src/browser.c $(APP_SUPPORT) src/lilt.h src/controls.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: controls-check
controls-check: build/controls build/controls-gui
	./build/controls
	/usr/bin/python3 tests/controls_loopback.py
build/record-gui: tests/record_gui.c src/browser.c $(APP_SUPPORT) src/record.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
.PHONY: record-check
record-check: build/record-gui
	@mkdir -p tmp
	/usr/bin/python3 tests/record_page.py

build/mse-gui: tests/mse_gui.c src/browser.c $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@

build/live-test: tests/live.c tests/live_grant.h src/browser.c src/tab_input.h $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
# Test-only C executable and loader. No general URL command or opt-in
# switch can add this executable path to the browser.
TRIAL_SUPPORT := $(filter-out build/src/net.o build/src/scripts.o,$(APP_SUPPORT))
build/trial-scripts.o: src/scripts.c src/script_wire.h src/custom_name.h src/lilt.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_TEST_NETWORK -MMD -MP -c $< -o $@
build/deps/qjs-policy.o: tools/quickjs_policy.sh build/deps/libqjs-core.a
	CC="$(CC)" sh tools/quickjs_policy.sh
build/lilt-js-trial: src/js_worker.c src/fetch_task.h src/dynamic_script.h src/fetch_wire.h build/lilt-js build/deps/qjs-policy.o
	$(CC) $(JS_CFLAGS) -DLILT_TEST_NETWORK src/js_worker.c src/origin.c media/mse/mse.c media/timeline/timeline.c build/deps/qjs-policy.o $(JS_LIBS) -o $@
build/trial-loader: tests/trial_loader.c tests/trial_known.h tests/trial_fetch.h src/net.c src/classic_policy.h build/trial-scripts.o $(TRIAL_SUPPORT) | build/lilt-js-trial
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< build/trial-scripts.o $(TRIAL_SUPPORT) $(LDLIBS) -o $@
build/trial-gtk: tests/trial_gtk.c tests/mse_gui.c tests/trial_known.h tests/trial_fetch.h src/net.c src/browser.c src/classic_policy.h build/trial-scripts.o $(TRIAL_SUPPORT) | build/lilt-js-trial
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< build/trial-scripts.o $(TRIAL_SUPPORT) $(LDLIBS) -o $@
-include build/trial-scripts.d build/trial-loader.d build/trial-gtk.d

build/wire-check: tests/wire.c src/media_query.h src/script_wire.h src/script_action.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< -o $@

TEST_BINS := build/wire-check build/mse-gui build/trial-gtk build/trial-loader build/live-test build/preview-test build/check build/gui-test build/gl-test build/ua-test build/controls build/controls-gui build/record-gui
-include $(TEST_BINS:=.d)
# Optional process-isolated HTML media path. No network or package installation
# is performed by this dependency probe. Fallback builds retain the existing
# bounded, local-only FFmpeg path; never emit the worker in a web document.
MEDIA_ISOLATION :=
ifeq ($(ISOLATION_READY),yes)
MEDIA_ISOLATION := -DLILT_MEDIA_ISOLATED
build/media/inline_video.o build/media/player.o build/src/stream.o build/src/scripts.o build/trial-scripts.o: CPPFLAGS += $(MEDIA_ISOLATION)
build/trial-loader build/trial-gtk: private CPPFLAGS += $(MEDIA_ISOLATION)
build/lilt-media: media/decoder/main.c media/decoder/isolate.h media/decoder/build.sh
	@mkdir -p build
	sh media/decoder/build.sh $@
build/lilt-dual: media/dual/worker.c media/dual/build.sh media/decoder/isolate.h media/decoder/build.sh
	@mkdir -p build
	sh media/dual/build.sh $@
build/media/incremental/progress.o build/media/incremental/presenter.o build/media/splitprogress/split.o: media/incremental/track_internal.h
build/lilt-progress: media/incremental/track_internal.h media/incremental/worker.c media/incremental/wire.h media/incremental/build.sh media/decoder/isolate.h media/decoder/build.sh
	@mkdir -p build
	sh media/incremental/build.sh $@
$(TEST_BINS) build/lilt: | build/lilt-media build/lilt-dual build/lilt-progress
endif

.PHONY: FORCE_MEDIA
FORCE_MEDIA:
build/.media-mode: FORCE_MEDIA
	@mkdir -p build
	@printf '%s\n' '$(MEDIA_ISOLATION)' | cmp -s - $@ || printf '%s\n' '$(MEDIA_ISOLATION)' > $@
build/media/inline_video.o build/media/player.o build/src/stream.o build/src/scripts.o build/trial-scripts.o: build/.media-mode

# The default smoke gate stays serial. The parallel variant reuses every
# recipe, with distinct temporary X servers per lane and grouped output.
SMOKE_LANES := core bridge ui media
ifneq ($(MEDIA_ISOLATION),)
SMOKE_LANES += decoder timing stages trial-seek trial-start local-seek local-start
endif
LILT_TEST_JOBS ?= 6
LILT_X_OFFSET ?= 0
.PHONY: test-build smoke parallel-smoke $(addprefix smoke-,$(SMOKE_LANES))
ifeq ($(shell uname -s),Linux)
$(TEST_BINS) build/lilt: | build/lilt-raster build/lilt-markup
build/lilt-markup: src/markup_worker.c src/markup_wire.h src/markup_scan.h src/worker_runtime.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) $< -o $@
build/lilt-raster: src/raster_worker.c src/raster_wire.h src/worker_runtime.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) $< $$(pkg-config --cflags --libs libpng libjpeg) -o $@
endif
test-build: all scripts $(TEST_BINS)
smoke: test-build
	@mkdir -p tmp
	+@$(MAKE) --no-print-directory -s -j1 $(addprefix smoke-,$(SMOKE_LANES))
parallel-smoke: test-build
	@mkdir -p tmp
	+@$(MAKE) --no-print-directory -s -j$(LILT_TEST_JOBS) --output-sync=target $(addprefix private-,$(SMOKE_LANES))

private-core: BASE_X=120
private-bridge: BASE_X=130
private-ui: BASE_X=140
private-media: BASE_X=150
private-decoder: BASE_X=160
private-timing: BASE_X=170
private-stages: BASE_X=180
private-trial-start: BASE_X=190
private-trial-seek: BASE_X=200
private-local-start: BASE_X=210
private-local-seek: BASE_X=220
private-%:
	+@env NO_AT_BRIDGE=1 SDL_AUDIODRIVER=dummy LP_NUM_THREADS=2 \
	  xvfb-run -a -n $$(( $(BASE_X) + $(LILT_X_OFFSET) )) -s "-screen 0 1280x900x24 +extension GLX" \
	  $(MAKE) --no-print-directory -s smoke-$*

smoke-core:
	./build/check
	/usr/bin/python3 tests/worker_ready.py
	/usr/bin/python3 tests/raster.py
	/usr/bin/python3 tests/markup.py
	./build/wire-check
	./build/gui-test
	./build/preview-test
	./build/gl-test
	/usr/bin/python3 tests/check_ua.py
	sh tests/script.sh
	/usr/bin/python3 tests/bundle.py
	/usr/bin/python3 tests/controls_loopback.py
smoke-bridge:
	/usr/bin/python3 tests/readiness.py
	/usr/bin/python3 tests/dom_script.py
	/usr/bin/python3 tests/mutations.py
	/usr/bin/python3 tests/custom_elements.py
	/usr/bin/python3 tests/templates.py
	/usr/bin/python3 tests/shadow.py
	/usr/bin/python3 tests/trial_network.py
smoke-ui:
	./build/live-test
	./build/controls
	/usr/bin/python3 tests/record_page.py
smoke-media:
	sh media/tests/run.sh
	sh media/tests/grant.sh
	sh media/tests/clips.sh
	sh media/tests/player.sh $(MEDIA_ISOLATION)
	sh media/tests/player-audio.sh $(MEDIA_ISOLATION)
ifeq ($(MEDIA_ISOLATION),)
	sh media/tests/inline-video.sh
	sh media/tests/stream-audio.sh
else
smoke-decoder:
	sh media/codec_probe/check.sh
	sh media/tests/isolated.sh
	sh media/mse/check.sh
	sh media/timeline/check.sh
	sh media/dual/check.sh
	sh media/dual/timing.sh
smoke-timing:
	sh media/incremental/check.sh
	sh media/incremental/presenter.sh
	sh media/splitprogress/check.sh
	sh media/replay/check.sh
smoke-stages:
	/usr/bin/python3 tests/mse.py --gui
	sh media/vorbis/check.sh
	/usr/bin/python3 tests/trial_gtk.py
	/usr/bin/python3 tests/trial_navigation.py
smoke-trial-start:
	/usr/bin/python3 tests/trial_prefix.py
	/usr/bin/python3 tests/trial_prefix.py --split
	/usr/bin/python3 tests/trial_hd.py
	/usr/bin/python3 tests/trial_hd.py --changed
smoke-trial-seek:
	/usr/bin/python3 tests/trial_prefix.py --seek --vorbis
	/usr/bin/python3 tests/trial_prefix.py --seek
	/usr/bin/python3 tests/trial_prefix.py --seek --split
smoke-local-start:
	LILT_ISOLATED_SMOKE=1 /usr/bin/python3 tests/local_prefix.py
	LILT_ISOLATED_SMOKE=1 /usr/bin/python3 tests/local_prefix.py --split
smoke-local-seek:
	LILT_ISOLATED_SMOKE=1 /usr/bin/python3 tests/local_prefix.py --seek
	LILT_ISOLATED_SMOKE=1 /usr/bin/python3 tests/local_prefix.py --split --seek
endif
# Explicit opt-in diagnostic only. Never part of the local smoke gate.
build/youtube-controls: tests/youtube_controls.c src/browser.c $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
-include build/youtube-controls.d
build/preview-test: tests/preview.c src/browser.c $(APP_SUPPORT) src/lilt.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@

# Explicit dual-engine package. The historical "all" and "scripts" builds
# remain available without fetching V8. The network trial worker is separate.
V8_ARCH := $(shell uname -m)
V8_DIR := build/deps/v8
V8_DIST := $(V8_DIR)/v158.1.0/$(V8_ARCH)-unknown-linux-gnu/v8.a
V8_TEMPORAL := $(V8_DIR)/temporal/libtemporal_capi.a
V8_ICU := $(V8_DIR)/icu/icu.o
V8_LIBS := $(V8_DIST) $(V8_TEMPORAL) $(V8_ICU)
V8_HEADERS := $(wildcard src/*.h) $(wildcard src/v8/*.h) $(URL_CORE)
.PHONY: browser v8 v8-archives
browser: all scripts v8
v8: build/lilt-js-v8.required
build/lilt-js-v8.required: build/lilt-js-v8
	@printf 'v8\n' > $@.new
	@mv -f $@.new $@
v8-archives:
	@for t in x86_64-unknown-linux-gnu aarch64-unknown-linux-gnu x86_64-apple-darwin aarch64-apple-darwin; do \
		sh tools/v8.sh "$$t" --archive-only || exit 1; done
$(V8_DIST): tools/v8.sh
	sh tools/v8.sh $(V8_ARCH)-unknown-linux-gnu
$(V8_TEMPORAL): tools/v8_temporal.sh
	sh tools/v8_temporal.sh
$(V8_ICU): tools/v8_icu.sh
	sh tools/v8_icu.sh
build/lilt-js-v8-trial: private V8_FLAGS = -DLILT_TEST_NETWORK
build/lilt-js-gpu-v8: private V8_FLAGS = -DLILT_LOCAL_WEBGPU
build/lilt-js-v8 build/lilt-js-v8-trial build/lilt-js-gpu-v8: src/js_worker.c $(V8_HEADERS) $(V8_LIBS)
	$(CC) $(JS_CFLAGS) -DLILT_V8 $(V8_FLAGS) src/js_worker.c src/origin.c media/mse/mse.c media/timeline/timeline.c \
		-Wl,--gc-sections,-z,noexecstack -s $(V8_LIBS) -lstdc++ -lm -ldl -pthread $(shell pkg-config --libs gio-2.0) -o $@.new
	mv -f $@.new $@

build/test-js-choice: tests/js_choice.c src/browser.c $(APP_SUPPORT) src/lilt.h src/js_choice.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
-include build/test-js-choice.d
.PHONY: engine-check
engine-check: browser build/test-js-choice
	@mkdir -p tmp
	xvfb-run -a -n 250 -s '-screen 0 1280x900x24' /usr/bin/python3 tests/dual_vm.py

.PHONY: engine-fixture-build engine-fixture-check
engine-fixture-build: browser build/lilt-js-v8-trial build/trial-loader build/trial-gtk
engine-fixture-check: engine-fixture-build
	@mkdir -p tmp
	/usr/bin/python3 tests/v8_fixture.py network
ifneq ($(MEDIA_ISOLATION),)
	/usr/bin/python3 tests/v8_fixture.py gtk
	/usr/bin/python3 tests/v8_fixture.py scale
	/usr/bin/python3 tests/v8_fixture.py viewport
endif
