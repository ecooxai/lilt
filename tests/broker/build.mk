# Separate from all shipping entry points. Only the test harness supplies
# a generated private root, anonymous pipes and a loopback test responder.
.PHONY: test-broker
test-broker: build/broker/lilt-broker
build/broker/lilt-broker: tests/broker/broker.c tests/broker/pinned.h tests/observer/observe.h src/resource_budget.h tests/broker/build.mk
	mkdir -p $(dir $@)
	$(CC) -I. $(CFLAGS) $(shell pkg-config --cflags libsoup-3.0) $< $(shell pkg-config --libs libsoup-3.0) -o $@
