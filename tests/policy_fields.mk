# Alternate outputs only. No preview relink, browser profile or trial worker.
FIELDS_DIR := build/policy-fields
FIELDS_SUPPORT := $(patsubst build/%.o,$(FIELDS_DIR)/%.o,$(APP_SUPPORT))
FIELDS_OBJS := $(patsubst build/%.o,$(FIELDS_DIR)/%.o,$(OBJECTS))
$(FIELDS_DIR)/media/inline_video.o $(FIELDS_DIR)/media/player.o $(FIELDS_DIR)/src/stream.o $(FIELDS_DIR)/src/scripts.o: CPPFLAGS += $(MEDIA_ISOLATION)
$(FIELDS_OBJS): $(FIELDS_DIR)/%.o: %.c tests/policy_fields.mk
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
$(FIELDS_DIR)/lilt-markup: src/markup_worker.c src/markup_wire.h src/markup_scan.h src/worker_runtime.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) $< -o $@
$(FIELDS_DIR)/lilt: $(FIELDS_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(FIELDS_DIR)/check: tests/check.c $(FIELDS_SUPPORT)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(FIELDS_SUPPORT) $(LDLIBS) -o $@
$(FIELDS_DIR)/policy: tests/policy_fields.c src/typed_policy.c src/typed_policy.h src/net.c $(filter-out $(FIELDS_DIR)/src/net.o,$(FIELDS_SUPPORT)) tests/policy_fields.mk
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -DLILT_TT_PARSE_ONLY $< src/typed_policy.c $(filter-out $(FIELDS_DIR)/src/net.o,$(FIELDS_SUPPORT)) $(LDLIBS) -o $@
.PHONY: policy-fields
policy-fields: $(FIELDS_DIR)/lilt-markup $(FIELDS_DIR)/policy $(FIELDS_DIR)/lilt $(FIELDS_DIR)/check
-include $(FIELDS_OBJS:.o=.d) $(FIELDS_DIR)/check.d
