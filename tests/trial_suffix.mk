# Isolated, numeric loopback only. This rule never changes the installed app.
.PHONY: extensionless-fixture
build/trial-suffix: private CPPFLAGS += $(MEDIA_ISOLATION)
build/trial-suffix: tests/trial_suffix.c tests/trial_known.h tests/trial_fetch.h src/net.c src/classic_policy.h build/trial-scripts.o $(TRIAL_SUPPORT)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< build/trial-scripts.o $(TRIAL_SUPPORT) $(LDLIBS) -o $@
-include build/trial-suffix.d
extensionless-fixture: build/trial-suffix build/lilt-js-v8-trial build/lilt-js-trial build/lilt-markup build/lilt-raster
	/usr/bin/python3 -B -O tests/trial_suffix.py
