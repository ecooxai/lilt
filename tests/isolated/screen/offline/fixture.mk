# Offline control only, never a member of any display or loader package.
$(SURFACE)/lilt-fixture-loader: $(OFFLINE_SRC)/fixture_loader.c tests/isolated/targets.h $(OFFLINE_SRC)/fixture.mk
	mkdir -p $(@D)
	$(CC) -I. -std=c11 -Wall -Wextra -Werror -O2 -fstack-protector-strong -Wl,-z,relro,-z,now,-z,noexecstack $< -o $@
	chmod 0500 $@
.PHONY: lilt-fixture-loader
lilt-fixture-loader: $(SURFACE)/lilt-fixture-loader
