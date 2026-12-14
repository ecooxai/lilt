build/toolbar-test: tests/toolbar.c src/browser.c src/toolbar.h src/toolbar_theme.h $(APP_SUPPORT)
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -MMD -MP $< $(APP_SUPPORT) $(LDLIBS) -o $@
-include build/toolbar-test.d
