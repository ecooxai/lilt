# Isolated, numeric loopback only. This rule never changes the installed app.
.PHONY: reflection-fixture
build/trial-reflection: private CPPFLAGS += $(MEDIA_ISOLATION)
build/trial-reflection: tests/trial_reflection.c tests/trial_known.h tests/trial_fetch.h src/net.c src/classic_policy.h build/trial-scripts.o $(TRIAL_SUPPORT)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< build/trial-scripts.o $(TRIAL_SUPPORT) $(LDLIBS) -o $@
build/descriptor-wire: tests/descriptor_wire.c src/script_wire.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_TEST_NETWORK -MMD -MP $< -o $@
-include build/trial-reflection.d build/descriptor-wire.d
reflection-fixture: build/descriptor-wire build/trial-reflection build/lilt-js-v8-trial build/lilt-js-trial build/lilt-markup build/lilt-raster
	./build/descriptor-wire
	/usr/bin/python3 -B -O tests/trial_reflection.py
	/usr/bin/python3 -B -O tests/trial_reflection_chrome.py
