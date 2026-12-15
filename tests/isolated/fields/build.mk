# Controlled loopback-only diagnostic. Never a dependency of browser or loader.
FI := tests/isolated/fields
FO := build/isolated/fields
FC := $(CPPFLAGS) $(CFLAGS) -DLILT_PRIVATE_FIELDS -ffunction-sections -fdata-sections -MMD -MP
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
