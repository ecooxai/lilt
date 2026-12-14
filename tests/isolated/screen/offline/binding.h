/* One bounded, in-memory handoff. This proves consistency with a
 * pre-dispatch grant set, not the identity of a network server. Only the
 * separately verified acquisition process can establish the latter.
 * The supervisor hashes fixed spans. Markup is interpreted only in the
 * already confined child. The ordinal is in *approved* source order. */
#ifndef LILT_BOUND_SURFACE
#error not part of a normal page or viewer
#endif
enum { SEAL_MAGIC=0x35544c42, SEAL_VERSION=1 };
typedef struct {
    guint32 ordinal,begin,end;
    guint8 tag_hash[32],record_hash[32];
} ScriptGrant;
typedef struct {
    guint32 magic,version,length,count,seen,denied;
    guint8 document_hash[32],transcript_hash[32];
    ScriptGrant grants[7];
    guint32 deadline_lo,deadline_hi;
} Seal;
_Static_assert(sizeof(ScriptGrant)==76&&sizeof(Seal)==628,"fixed assembly header");
extern Seal active_seal;
/* The original acquisition clock never restarts during a handoff.
 * A monotonic stamp limits usability on this machine. No unkeyed
 * value can establish provenance or prevent malicious local replay. */
static inline int timely(const Seal *s){
    const guint64 due=((guint64)s->deadline_hi<<32)|s->deadline_lo;
    const guint64 current=(guint64)g_get_monotonic_time();
    return due>current&&due-current<=22000000;
}
enum { ASSEMBLY_STATUS=61, STOP_INPUT=1, STOP_SCOPE, STOP_POLICY, STOP_SOURCES,
       STOP_PREPARATION, STOP_REALM, STOP_RETURN, STOP_PIXELS, STOP_CHANGE=16 };
/* Only a stage and the existing first issue's numeric family/ordinal
 * accompany this profile. No page strings, pointers or stack data. */
static inline int assembly_report(Record r,Record key){
    return match(r,key,ASSEMBLY_STATUS,0)&&(r.a<=STOP_PIXELS||
           (r.a>STOP_CHANGE&&r.a<=STOP_CHANGE+27))&&r.b<=SCRIPT_LIMIT&&
           r.c<=r.b&&r.d<=63&&(!!r.c==!!r.d);
}
static inline int sealed_hash(const guint8 *bytes,size_t n,const guint8 expected[32]){
    g_autoptr(GChecksum) c=g_checksum_new(G_CHECKSUM_SHA256);
    if(!c||!n||n>MAX_TRANSCRIPT)return 0;
    guint8 actual[32];gsize k=sizeof actual;
    g_checksum_update(c,bytes,(gssize)n);
    g_checksum_get_digest(c,actual,&k);
    return k==32&&!memcmp(actual,expected,32);
}
static inline int bound_transcript(ObserverInput h,const guint8 *body,const Seal *s){
    if(!timely(s)||!compatible(h)||!envelope(h,body)||h.count<2||s->magic!=SEAL_MAGIC||
       s->version!=SEAL_VERSION||s->length!=sizeof *s||s->count!=h.count-1||
       s->seen>SCRIPT_LIMIT||s->denied>s->seen||s->seen-s->denied!=s->count)return 0;
    guint8 hash[32];
    if(!fingerprint(h,body,hash)||memcmp(hash,s->transcript_hash,sizeof hash))return 0;
    guint32 meta[6];
    memcpy(meta,body,sizeof meta);
    guint header=sizeof meta+meta[2]+meta[3]+meta[4];
    guint size=header+meta[5];
    /* Restore the original document-only v2 header, not a hash of the
     * markup alone: the URL, MIME, headers and length are bound as well. */
    ObserverInput single={OBS_MAGIC,2,size,1};
    if(size>2u*1024*1024||!fingerprint(single,body,hash)||
       memcmp(hash,s->document_hash,sizeof hash))return 0;
    guint32 cursor=size,previous=0;
    const ScriptGrant empty={0};
    for(guint i=0;i<G_N_ELEMENTS(s->grants);i++){
        const ScriptGrant *r=&s->grants[i];
        if(i>=s->count){
            if(memcmp(r,&empty,sizeof empty))return 0;
            continue;
        }
        if(r->ordinal!=i||r->begin<previous||r->end<=r->begin||r->end>meta[5]||
           r->end-r->begin>4096||!sealed_hash(body+header+r->begin,r->end-r->begin,r->tag_hash))
            return 0;
        previous=r->end;
        if(cursor>h.bytes||h.bytes-cursor<sizeof meta)return 0;
        guint32 item[6];
        memcpy(item,body+cursor,sizeof item);
        /* The envelope already bounded every field, but no hash ever
         * extends past this exact transcript or its per-record budget. */
        guint bytes=sizeof item+item[2]+item[3]+item[4]+item[5];
        if(bytes>h.bytes-cursor||bytes>8u*1024*1024||
           !sealed_hash(body+cursor,bytes,r->record_hash))return 0;
        cursor+=bytes;
    }
    return cursor==h.bytes;
}
