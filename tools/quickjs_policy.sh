#!/bin/sh
# Build only for the private-origin test executable. Keep the pinned archive
# and pristine source unchanged. Its embedded copyright notice stays intact.
set -eu
cd build/deps
version=2026-06-04
src="quickjs-$version/quickjs.c"
hash=a00762d2eee42316cecbc9c15efc4549b715ec500461845cd91b2a6c38190d08
if command -v sha256sum >/dev/null; then
    printf '%s  %s\n' "$hash" "$src" | sha256sum -c -
else
    printf '%s  %s\n' "$hash" "$src" | shasum -a 256 -c -
fi
# In this revision JS_EvalObject is the common VM entry point for eval and
# the four function constructors. C-provided program and module sources use
# JS_EvalInternal directly and remain available. Do not shadow JS globals.
awk '
    /^static JSValue JS_EvalObject\(JSContext \*ctx, JSValueConst this_obj,$/ {
        candidate=1; declaration=$0; next
    }
    candidate {
        if ($0 ~ /scope_idx\)$/) {
            n++
            print "static JSValue lilt_eval_error(JSContext *ctx, const char *fmt, ...) {"
            print "    va_list ap;"
            print "    va_start(ap, fmt);"
            print "    JSValue result = JS_ThrowError(ctx, JS_EVAL_ERROR, fmt, ap);"
            print "    va_end(ap);"
            print "    return result;"
            print "}"
            print declaration
            print $0
            print "{"
            print "    if (!JS_IsString(val)) return JS_DupValue(ctx, val);"
            print "    return lilt_eval_error(ctx, \"String compilation is disabled by script policy\");"
            print "}"
            skip=1; candidate=0; next
        }
        print declaration; candidate=0
    }
    skip { if ($0 == "}") skip=0; next }
    { print }
    END { if (n!=1 || skip || candidate) exit 1 }
' "$src" >quickjs-policy.c
"${CC:-cc}" -I"quickjs-$version" -D_GNU_SOURCE -DCONFIG_VERSION="\"$version\"" \
    -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c quickjs-policy.c -o qjs-policy.o
