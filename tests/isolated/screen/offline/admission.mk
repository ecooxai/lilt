# A separate static-only diagnostic. No interpreter, JS loader, decoder,
# GTK viewer or HTTP transport linked. The C guest emits fixed counters.
ADMIT_FLAGS := $(OFFLINE_FLAGS) -DLILT_ADMISSION_ONLY
ADMIT_OBJS := $(addprefix $(SURFACE)/admission-,input.o page.o render.o)
$(SURFACE)/admission-input.o: tests/observer/main.c $(OFFLINE_SRC)/admission.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ADMIT_FLAGS) -c $< -o $@
$(SURFACE)/admission-page.o: tests/isolated/page.c $(OFFLINE_SRC)/admission.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ADMIT_FLAGS) -c $< -o $@
$(SURFACE)/admission-render.o: src/render.c src/embedded_text.h $(OFFLINE_SRC)/admission.mk
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ADMIT_FLAGS) $(shell pkg-config --cflags $(FACE_PKGS)) -DLILT_GRID_TEXT -DLILT_EMBEDDED_TEXT -c $< -o $@
$(SURFACE)/lilt-admission: $(ADMIT_OBJS) $(SURFACE)/composed-face.o $(SURFACE)/composed-style.o $(filter-out $(OBSERVER)/src/style.o,$(OBS_LINK))
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(shell pkg-config --libs gdk-3.0 gio-2.0 pangocairo $(FACE_PKGS)) -lm -Wl,--no-export-dynamic -o $@
.PHONY: lilt-admission
lilt-admission: $(SURFACE)/lilt-admission $(ISO)/clean
-include $(ADMIT_OBJS:.o=.d)
