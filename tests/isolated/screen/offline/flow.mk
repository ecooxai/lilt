# Same page collector and isolation, but discard both surfaces inside the
# guest and only return bounded numeric measurements. No launcher or UI.
.PHONY: sealed-flow
sealed-flow: $(ISO)/lilt-sealed-flow $(ISO)/lilt-sealed-control $(ISO)/lilt-scan $(ISO)/clean
# The composed page includes inert JSON slots. Its peer MUST use the
# matching OFFLINE_FLAGS wire layout, never the standalone observer's.
$(SURFACE)/flow-surface-realm.o: tests/isolated/realm.c $(OFFLINE_SRC)/flow.mk build/deps/qjs-policy.o
	mkdir -p $(@D)
	$(CC) -I. $(JS_CFLAGS) $(OFFLINE_FLAGS) -DLILT_ISOLATED_ENTRY -DLILT_FLOW_TEST -c $< -o $@
$(SURFACE)/flow-sink.o: $(OFFLINE_SRC)/flow_sink.c $(OFFLINE_SRC)/flow.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOUND_FLAGS) -DLILT_SEALED_HEALTH -c $< -o $@
$(ISO)/lilt-sealed-flow: $(SURFACE)/flow-sink.o $(SURFACE)/bound-page.o $(SURFACE)/flow-surface-realm.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK)) $(ISO)/qjs-flow.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
$(ISO)/lilt-sealed-control: $(SURFACE)/flow-sink.o $(SURFACE)/bound-page.o $(SURFACE)/composed-realm.o $(SURFACE)/still-policy.o $(SURFACE)/admission-render.o $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o $(OBSERVER)/src/policy.o,$(OBS_LINK)) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
-include $(SURFACE)/flow-sink.d $(SURFACE)/flow-surface-realm.d
