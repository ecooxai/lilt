# Synthetic replay utility, deliberately not part of the shipping build.
# Invoke with make -f Makefile -f tests/observer/build.mk observer
OBSERVER := build/observer
OBS_OBJS = $(addprefix $(OBSERVER)/,main.o host.o realm.o)
# Compile only dependencies of the in-memory pipeline. In particular, do
# not link net.c, the desktop UI or any player/decoder into this worker.
OBS_CORE := src/origin.c src/controls.c src/policy.c src/find.c src/style.c src/color.c src/identity.c media/mse/mse.c media/timeline/timeline.c
OBS_LINK := $(patsubst %.c,$(OBSERVER)/%.o,$(OBS_CORE))
$(OBS_LINK): $(OBSERVER)/%.o: %.c tests/observer/build.mk
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
.PHONY: observer
observer: $(OBSERVER)/lilt-observer
$(OBSERVER):
	mkdir -p $@
$(OBSERVER)/%.o: tests/observer/%.c tests/observer/build.mk | $(OBSERVER)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(OBSERVER)/realm.o: tests/observer/realm.c tests/observer/build.mk build/deps/qjs-policy.o | $(OBSERVER)
	$(CC) -I. $(JS_CFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(OBSERVER)/lilt-observer: $(OBS_OBJS) $(OBS_LINK) build/deps/qjs-policy.o build/deps/libqjs-core.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--gc-sections,-z,now $^ $(JS_LIBS) $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -o $@
-include $(OBS_OBJS:.o=.d) $(OBS_LINK:.o=.d)
