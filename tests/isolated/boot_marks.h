/* Synthetic-only; compiled in a distinct, sealed interpreter image.
 * Atom handles live solely in this process. Keeping a reference prevents
 * aliasing after deletion and reuse. No key is converted, copied into a
 * message, exposed as a JS property, or read through a getter. */
#if !defined(LILT_BOOT_ORDER) || !defined(LILT_TEST_FLOW_COPY)
#error private synthetic bootstrap check only
#endif
enum { BOOT_TURNS=96, BOOT_CELLS=1024, BOOT_TABLE=2048, BOOT_KEYS=192 };
typedef struct {
    JSAtom atom;
    uint8_t slot;
    uint8_t status[2*BOOT_TURNS+1]; /* own bit 1, lexical bit 2 */
} BootCell;
static struct {
    BootCell cell[BOOT_CELLS];
    uint16_t table[BOOT_TABLE],key[BOOT_KEYS];
    uint32_t events[BOOT_TURNS+1];
    unsigned count,keys,turns,phase,failed;
} boot;
static BootCell *boot_cell(JSContext *ctx,JSAtom a){
    if(!a||__JS_AtomIsTaggedInt(a)||
       ctx->rt->atom_array[a]->atom_type!=JS_ATOM_TYPE_STRING)return NULL;
    /* At most half of this private table can be occupied. */
    unsigned i=a%BOOT_TABLE;
    while(boot.table[i]){
        BootCell *s=boot.cell+boot.table[i]-1;
        if(s->atom==a)return s;
        i=(i+1)%BOOT_TABLE;
    }
    if(boot.count==BOOT_CELLS){boot.failed=1;return NULL;}
    BootCell *s=boot.cell+boot.count;
    s->atom=JS_DupAtom(ctx,a);
    boot.table[i]=(uint16_t)++boot.count;
    return s;
}
static unsigned boot_miss(JSContext *ctx,JSAtom a){
    BootCell *s=boot_cell(ctx,a);
    if(!s)return F_IDX_WINDOW;
    if(!s->slot){
        if(boot.keys==BOOT_KEYS){boot.failed=1;return F_IDX_WINDOW;}
        boot.key[boot.keys]=(uint16_t)(s-boot.cell);
        s->slot=(uint8_t)++boot.keys;
    }
    return s->slot;
}
static void boot_shape(JSContext *ctx,JSValue obj,unsigned position,uint8_t flag){
    if(!JS_IsObject(obj)){boot.failed=1;return;}
    JSShape *shape=JS_VALUE_GET_OBJ(obj)->shape;
    if(shape->prop_count>BOOT_TABLE){boot.failed=1;return;}
    for(int j=0;j<shape->prop_count;j++){
        BootCell *s=boot_cell(ctx,get_shape_prop(shape)[j].atom);
        if(s)s->status[position]|=flag;
    }
}
static void boot_snapshot(JSContext *ctx,unsigned position){
    boot_shape(ctx,ctx->global_obj,position,1);
    boot_shape(ctx,ctx->global_var_obj,position,2);
}
/* Snapshots fall just before and after JS_Eval. Positions between
 * evaluations include Promise jobs, events and parser changes. Do not
 * attribute those intervals to a particular writer or script body. */
void lilt_boot_boundary(JSContext *ctx,unsigned turn,unsigned catalog,unsigned source,unsigned after){
    if(boot.failed)return;
    if(!turn||turn>BOOT_TURNS||!catalog||catalog>BOOT_TURNS||source<1||source>4||
       after!=boot.phase||turn!=boot.turns+1){boot.failed=1;return;}
    uint32_t word=turn|(catalog<<8)|(source<<24);
    if(!after){boot.events[turn]=word;boot.phase=1;}
    else if(boot.events[turn]!=word){boot.failed=1;return;}
    else{boot.turns=turn;boot.phase=0;}
    boot_snapshot(ctx,2*(turn-1)+after);
}
static uint32_t boot_point(unsigned pos){
    if(!pos)return 3u<<16; /* before first JS_Eval */
    return boot.events[(pos+1)/2]|((pos&1u?1u:2u)<<16);
}
/* Only bounded slot/phase pairs leave this diagnostic. Bootstrap changes
 * entirely inside a turn can be invisible. Neither presence nor a lexical
 * binding proves a usable implementation of the provider. */
int lilt_boot_result(JSContext *ctx,unsigned n,unsigned first,uint32_t word,uint32_t *out){
    int ok=!boot.failed&&!boot.phase&&boot.turns==n&&n>0;
    unsigned slot=word>>16&255u,frame=word>>24,kind=word>>8&255u;
    if(ok&&first&&first<=n&&kind==25&&(word&255u)==first&&frame>=45&&frame<=54&&
       slot&&slot<=boot.keys){
        boot_snapshot(ctx,n*2);
        BootCell *s=boot.cell+boot.key[slot-1];
        out[0]=boot_point(2*first-1);
        unsigned seen=0;
        for(unsigned i=0;i<=n*2;i++){
            unsigned own=s->status[i]&1u;
            if(i<2*first-1){
                if(own&&!seen)out[1]=boot_point(i);
                if(!own&&seen)out[2]=boot_point(i);
            }else if(own&&!out[3])out[3]=boot_point(i);
            if((s->status[i]&2u)&&!out[4])out[4]=boot_point(i);
            seen=own;
        }
        ok=!boot.failed;
    }
    for(unsigned i=0;i<boot.count;i++)JS_FreeAtom(ctx,boot.cell[i].atom);
    memset(&boot,0,sizeof boot);
    return ok;
}
