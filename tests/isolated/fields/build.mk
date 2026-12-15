# Controlled loopback-only diagnostic. Never a dependency of browser or loader.
FI := tests/isolated/fields
FO := build/isolated/fields
FBASE := $(CPPFLAGS) $(CFLAGS) -ffunction-sections -fdata-sections -MMD -MP
FC := $(FBASE) -DLILT_PRIVATE_FIELDS
FL := $(LDFLAGS) -Wl,--gc-sections,-z,now,-z,noexecstack,--no-export-dynamic
.PHONY: private-fields
private-fields: $(FO)/collect $(FO)/inspect $(ISO)/clean
$(FO):
	mkdir -p $@
$(FO)/collect.o: $(FI)/collect.c $(FI)/build.mk | $(FO)
	$(CC) $(FC) -c $< -o $@
$(FO)/collect: $(FO)/collect.o $(OBSERVER)/src/identity.o
	$(CC) $(FL) $^ $(shell pkg-config --libs libsoup-3.0) -Wl,--no-export-dynamic -lm -o $@
$(FO)/inspect.o: $(FI)/inspect.c $(FI)/build.mk | $(FO)
	$(CC) $(FC) -DLILT_ENTRY_FRAME -DLILT_SEALED_STILL -DLILT_OFFLINE_SURFACE -DLILT_NOMINATION_ONLY -c $< -o $@
$(FO)/policy.o: $(FI)/policy.c $(FI)/build.mk | $(FO)
	$(CC) $(FC) -DLILT_TT_PARSE_ONLY -c $< -o $@
$(FO)/compiler.o: src/typed_policy.c $(FI)/build.mk | $(FO)
	$(CC) $(FC) -DLILT_TT_PARSE_ONLY -c $< -o $@
$(FO)/inspect: $(FO)/inspect.o $(FO)/policy.o $(FO)/compiler.o $(OBS_LINK)
	$(CC) $(FL) $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -lm -o $@
-include $(FO)/collect.d $(FO)/inspect.d $(FO)/policy.d $(FO)/compiler.d

# Separate opt-in builds only. No make target performs a site request.
.PHONY: watch-fields-build
watch-fields-build: private-fields $(FO)/strict-loop $(FO)/watch-document $(FO)/watch-inventory $(FO)/peer-check
$(FO)/strict-loop.o: $(FI)/strict.c $(FI)/build.mk | $(FO)
	$(CC) $(FC) -c $< -o $@
$(FO)/watch-document.o: $(FI)/strict.c $(FI)/build.mk | $(FO)
	$(CC) $(FBASE) -DLILT_WATCH_FIELDS -c $< -o $@
$(FO)/strict-loop $(FO)/watch-document: %: %.o $(OBSERVER)/src/identity.o
	$(CC) $(FL) $^ $(shell pkg-config --libs libsoup-3.0) -Wl,--no-export-dynamic -lm -o $@
$(FO)/watch-inventory.o: $(FI)/inspect.c $(FI)/build.mk | $(FO)
	$(CC) $(FBASE) -DLILT_WATCH_FIELDS -DLILT_ENTRY_FRAME -DLILT_SEALED_STILL -DLILT_OFFLINE_SURFACE -DLILT_NOMINATION_ONLY -c $< -o $@
$(FO)/watch-policy.o: $(FI)/policy.c $(FI)/build.mk | $(FO)
	$(CC) $(FBASE) -DLILT_WATCH_FIELDS -DLILT_TT_PARSE_ONLY -c $< -o $@
$(FO)/watch-inventory: $(FO)/watch-inventory.o $(FO)/watch-policy.o $(FO)/compiler.o $(OBS_LINK)
	$(CC) $(FL) $^ $(shell pkg-config --libs gdk-3.0 gio-2.0) -Wl,--no-export-dynamic -lm -o $@
$(FO)/peer-check: $(FI)/peer-check.c $(FI)/peer.h $(FI)/build.mk | $(FO)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLILT_WATCH_FIELDS $< $(shell pkg-config --libs gio-2.0) -o $@
-include $(FO)/strict-loop.d $(FO)/watch-document.d $(FO)/watch-inventory.d $(FO)/watch-policy.d
