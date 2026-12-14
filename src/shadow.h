#ifndef LILT_SHADOW_H
#define LILT_SHADOW_H
/* Logical parentNode never crosses a boundary. Separate, host-owned worker
 * tables drive connectivity, distribution, event paths and projected paint.
 * All handles use zero for none and one plus the node ID otherwise. */
typedef struct {
    unsigned host;
    unsigned char closed,manual,clonable,serializable,delegates_focus,declarative;
} ShadowState;
static ShadowState shadow_states[NODES];
static unsigned shadow_count,shadow_for[NODES],slot_for[NODES];
static unsigned slot_first[NODES],slot_next[NODES],manual_slot[NODES],manual_order[NODES];
static int shadow_root_id(int id){
    return (unsigned)id<page.count?(int)shadow_for[id]-1:-1;
}
static int shadow_is_root(int id){
    return (unsigned)id<page.count&&shadow_states[id].host;
}
static unsigned shadow_parent(unsigned i){
    return shadow_states[i].host?shadow_states[i].host-1:page.nodes[i].parent;
}
/* Ordinary tree root; -1 denotes the original document. */
static int shadow_tree_root(int i){
    for(unsigned n=0;n<page.count&&(unsigned)i<page.count;n++){
        unsigned p=page.nodes[i].parent;
        if(p==ORIGINAL_ROOT)return -1;
        if(p>=page.count)return i;
        i=(int)p;
    }
    return -2;
}
static int shadow_contains(int root,int id){
    for(unsigned i=0;i<page.count&&(unsigned)id<page.count;i++){
        if(root==id)return 1;
        unsigned p=shadow_parent((unsigned)id);
        if(p>=page.count)break;
        id=(int)p;
    }
    return 0;
}
/* Slots remain inert wrappers in the host's layout snapshot. Logical
 * assignments, including closed roots, never cross the frame boundary. */
static unsigned shadow_paint_parent(unsigned i){
    unsigned p=page.nodes[i].parent;
    if(!shadow_count||p>=page.count)return p;
    if(shadow_is_root((int)p))return shadow_states[p].host-1;
    if(shadow_for[p])return slot_for[i]?slot_for[i]-1:DETACHED;
    if(slot_first[p])return DETACHED;
    return p;
}
static unsigned shadow_paint_order(unsigned i){
    if(slot_for[i]&&manual_order[i]){
        int root=shadow_tree_root((int)slot_for[i]-1);
        if(shadow_is_root(root)&&shadow_states[root].manual)return manual_order[i];
    }
    return page.nodes[i].order;
}
static unsigned char slot_dirty[NODES];
static JSValue deliver_slots(JSContext *c,const unsigned char *pending);
static int slot_node(int i);
static int slottable(int i);
static int shadow_sync(JSContext *c);
static int shadow_make(JSContext *c,int host,ShadowState init);
#endif
