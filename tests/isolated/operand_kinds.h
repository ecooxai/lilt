/* Included only inside the pinned private test copy. The interpreter
 * reports the preceding instruction category at a failed field read.
 * No argument contents, stack, addresses, keys or values are recorded. */
#if !defined(LILT_TEST_OPERAND_COPY)
#error fixture-only dependency copy
#endif
extern void lilt_op_record(unsigned category);
static unsigned lilt_prev_class(unsigned previous){
    switch(previous){
        case OP_get_loc: case OP_get_loc_check:
#if SHORT_OPCODES
        case OP_get_loc8: case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3:
#endif
            return 1;
        case OP_get_arg:
#if SHORT_OPCODES
        case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3:
#endif
            return 2;
        case OP_get_var_ref: case OP_get_var_ref_check:
#if SHORT_OPCODES
        case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
#endif
            return 3;
        case OP_get_var: case OP_get_var_undef:
            return 4;
        case OP_get_field: case OP_get_field2:
            return 5;
        case OP_get_array_el: case OP_get_array_el2: case OP_get_array_el3:
            return 6;
        case OP_call: case OP_call_method: case OP_apply:
#if SHORT_OPCODES
        case OP_call0: case OP_call1: case OP_call2: case OP_call3:
#endif
            return 7;
        case OP_undefined:
            return 8;
        default:return 9;
    }
}
