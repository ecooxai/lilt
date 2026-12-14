#!/bin/sh
# The isolated observer only. Keep both the original and the policy VM intact.
set -eu
cd build/deps
version=2026-06-04
printf '%s  %s\n' ae7fccb7137baa8bf0e4fe5a73f994da925533a7c210492c7a96b5f6064724a1 quickjs-policy.c | sha256sum -c -
awk '
  /^JSValue JS_GetPropertyInternal\(JSContext \*ctx, JSValueConst obj,$/ {
    section++
    print "extern void lilt_lookup_step(void);"
    print "extern void lilt_window_absent(const unsigned char *,unsigned);"
    print "extern void lilt_undefined_prototype(void);"
    print "static void lilt_window_miss(JSContext *ctx, JSValueConst receiver, JSAtom prop){"
    print "    if (JS_VALUE_GET_TAG(receiver) == JS_TAG_OBJECT && JS_VALUE_GET_OBJ(receiver) == JS_VALUE_GET_OBJ(ctx->global_obj) &&"
    print "        prop != JS_ATOM_NULL && !__JS_AtomIsTaggedInt(prop)) {"
    print "        JSAtomStruct *sym = ctx->rt->atom_array[prop];"
    print "        if (sym->atom_type == JS_ATOM_TYPE_STRING && !sym->is_wide_char)"
    print "            lilt_window_absent(sym->u.str8, sym->len);"
    print "    }"
    print "}"
    inside=1
  }
  inside && /^    tag = JS_VALUE_GET_TAG\(obj\);$/ {a++;print "    lilt_lookup_step();"}
  inside && /^        case JS_TAG_UNDEFINED:$/ {
    b++; print; print "            if (prop == JS_ATOM_prototype) lilt_undefined_prototype();"; next
  }
  inside && /^    if \(unlikely\(throw_ref_error\)\) \{$/ {
    c++
    print "    lilt_window_miss(ctx,this_obj,prop);"
  }
  inside && /^}/ {inside=0}
  # The same property operation has a second (inlined, named field)
  # path which returns JS_UNDEFINED without entering JS_GetPropertyInternal.
  # This range is valid only for the exact source digest checked above.
  19145<=NR && NR<19193 && /obj = sp\[-1\];/ {
    d++; print "                lilt_lookup_step(); \\"
  }
  19145<=NR && NR<19193 && /val = JS_UNDEFINED;/ {
    e++; print "                        lilt_window_miss(ctx,sp[-1],atom); \\"
  }
  { print }
  END {if (section!=1||inside||a!=1||b!=1||c!=1||d!=1||e!=1)exit 1}
' quickjs-policy.c >../isolated/quickjs-lookup.c
"${CC:-cc}" -I"quickjs-$version" -D_GNU_SOURCE -DCONFIG_VERSION="\"$version\"" \
    -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c ../isolated/quickjs-lookup.c -o ../isolated/qjs-lookup.o
