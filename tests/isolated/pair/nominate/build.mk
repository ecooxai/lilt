# No URL, VM, presentation, acquisition or production targets.
NOM := tests/isolated/pair/nominate
NOBJ := build/isolated/pair/nominate
NFLAGS := -I. -I$(NOBJ) -DLILT_NOMINATION_ONLY -DLILT_OFFLINE_PAIR -DLILT_ENTRY_FRAME -DLILT_OFFLINE_SURFACE -DLILT_SEALED_STILL -ffunction-sections -fdata-sections -MMD -MP
.PHONY: offline-nomination
offline-nomination: $(NOBJ)/check $(ISO)/clean
$(NOBJ):
	mkdir -p $@
$(NOBJ)/nominate_pins.h: $(NOM)/examples.py $(NOM)/prepare.py tests/isolated/page.c tests/isolated/static.h tests/isolated/path.h tests/isolated/pair/check/admit.h | $(NOBJ)
	/usr/bin/python3 -B -O $(NOM)/prepare.py
$(NOBJ)/check.o: $(NOM)/check.c $(NOM)/build.mk $(NOBJ)/nominate_pins.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(NFLAGS) -c $< -o $@
$(NOBJ)/check: $(NOBJ)/check.o $(OBS_LINK)
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -lm -o $@
-include $(NOBJ)/check.d
