#!/bin/sh
# The shipping VM and the policy VM are unchanged; an independent fixture copy
# keeps the original notices and string-compilation restrictions.
set -eu
cd build/deps
version=2026-06-04
printf '%s  %s\n' ae7fccb7137baa8bf0e4fe5a73f994da925533a7c210492c7a96b5f6064724a1 quickjs-policy.c | sha256sum -c -
awk '
  /^JSValue JS_Throw\(JSContext \*ctx, JSValue obj\)$/ {
    print "#include \"operand_kinds.h\""
    header++
  }
  NR==7359 && /current_exception = obj;/ {
    # A later or rethrown exception must not inherit a previous category.
    print "    lilt_op_record(0);"
    clear++
  }
  NR==17787 && /^#if !DIRECT_DISPATCH/ {
    print "    unsigned lilt_previous=OP_nop,lilt_current=OP_nop,lilt_failed=0;"
    init++
  }
  /^#define SWITCH\(pc\)/ {
    if(sub(/opcode = \*pc\+\+/,"(lilt_previous=lilt_current,lilt_current=opcode=*pc++)")) instr++
  }
  NR>19180 && NR<19212 && /GET_FIELD_INLINE\(get_field2?, [01], 0\);/ {
    print "            lilt_failed=(JS_IsUndefined(sp[-1]) && get_u32(pc)==JS_ATOM_prototype) ?"
    print "                lilt_prev_class(lilt_previous) : 0;"
    read++
  }
  NR>20400 && NR<20700 && /^ exception:$/ {
    print
    print "    if (lilt_failed) {lilt_op_record(lilt_failed); lilt_failed=0;}"
    thrown++; next
  }
  { print }
  END {
    if (header!=1||clear!=1||init!=1||instr!=2||read!=2||thrown!=1) {
        print "Pinned match totals:",header,clear,init,instr,read,thrown > "/dev/stderr"
        exit 1
    }
  }
' quickjs-policy.c >../isolated/quickjs-operand.c
"${CC:-cc}" -I"quickjs-$version" -I../../tests/isolated -DLILT_TEST_OPERAND_COPY -D_GNU_SOURCE -DCONFIG_VERSION="\"$version\"" \
    -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c ../isolated/quickjs-operand.c -o ../isolated/qjs-operand.o
