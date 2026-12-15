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

# One pinned long document, shared ordinary field collector, no VM.
.PHONY: offline-ordered
offline-ordered: $(NOBJ)/ordered $(ISO)/clean
$(NOBJ)/ordered_pins.h: $(NOM)/examples.py $(NOM)/prepare.py tests/isolated/page.c tests/isolated/static.h tests/isolated/path.h tests/isolated/pair/check/admit.h | $(NOBJ)
	/usr/bin/python3 -B -O $(NOM)/prepare.py --ordered
$(NOBJ)/profile.o: $(NOM)/check.c $(NOM)/build.mk $(NOBJ)/ordered_pins.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(NFLAGS) -DLILT_ORDERED_ADMISSION -c $< -o $@
ORDERED_PARSE := -I. -DLILT_TT_PARSE_ONLY -ffunction-sections -fdata-sections -MMD -MP
$(NOBJ)/fields.o: $(NOM)/ordered.c $(NOM)/build.mk src/net.c | $(NOBJ)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ORDERED_PARSE) -c $< -o $@
$(NOBJ)/typed.o: src/typed_policy.c $(NOM)/build.mk | $(NOBJ)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(ORDERED_PARSE) -c $< -o $@
$(NOBJ)/ordered: $(NOBJ)/profile.o $(NOBJ)/fields.o $(NOBJ)/typed.o $(OBS_LINK)
	$(CC) $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack $^ $(shell pkg-config --libs gdk-3.0 gio-2.0 libsoup-3.0) -Wl,--no-export-dynamic -lm -o $@
-include $(NOBJ)/profile.d $(NOBJ)/fields.d $(NOBJ)/typed.d
