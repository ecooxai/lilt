# Opt-in local files only. Uses the real parser, JS worker, DOM wire, style,
# layout and paint. No active graphics driver or WebGPU symbol in the JS ABI.
.PHONY: webgpu-fixture
webgpu-fixture: build/lilt-webgpu build/lilt-js-gpu
build/gpu/host.o: gpu/host.c gpu/host.h gpu/wire.h gpu/gpu.h
	mkdir -p build/gpu
	$(CC) $(CFLAGS) -c $< -o $@
build/gpu/web-assets.h: gpu/web-demo.js gpu/web-clear.js gpu/web-errors.js
	mkdir -p build/gpu
	@set -eu; for name in demo clear errors; do \
	    echo "static const unsigned char fixture_$$name[] = {"; \
	    od -An -v -tu1 "gpu/web-$$name.js" | awk '{for(i=1;i<=NF;i++)printf "%s,",$$i;print ""}'; \
	    echo '0};'; done > $@.new; mv $@.new $@
build/lilt-js-gpu: src/js_worker.c src/dom_walk.h src/script_wire.h gpu/web_wire.h gpu/web_api.h gpu/web_values.h gpu/profile.h gpu/gpu.h build/lilt-js
	$(CC) $(JS_CFLAGS) -DLILT_LOCAL_WEBGPU src/js_worker.c src/origin.c media/mse/mse.c media/timeline/timeline.c $(JS_LIBS) -o $@
build/lilt-webgpu: tests/webgpu/runner.c tests/webgpu/present.h build/gpu/web-assets.h gpu/web_wire.h gpu/gpu.h gpu/host.h build/gpu/host.o $(filter-out build/src/scripts.o,$(APP_SUPPORT)) | build/lilt-markup build/lilt-raster build/lilt-js-gpu
	$(CC) $(CPPFLAGS) $(CFLAGS) $(MEDIA_ISOLATION) -DLILT_LOCAL_WEBGPU -MMD -MP $(LDFLAGS) $< build/gpu/host.o $(filter-out build/src/scripts.o,$(APP_SUPPORT)) $(LDLIBS) -o $@
-include build/lilt-webgpu.d

# Explicitly opt in. The broker and fixed-authority canvas are shared,
# while the normal production JS workers do not link in this API.
.PHONY: webgpu-fixture-dual
webgpu-fixture-dual: webgpu-fixture build/lilt-js-gpu-v8
build/lilt-js-gpu-v8: gpu/web_wire.h gpu/web_api.h gpu/web_values.h gpu/profile.h gpu/gpu.h
