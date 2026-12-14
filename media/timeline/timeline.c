#include "timeline.h"
#include <string.h>

/* Metadata only. No codec calls, allocation, input ownership or recursion.
 * Bound work independently of the input length, including uniform truns. */
enum { MAX_SAMPLES=8192, MAX_ELEMENTS=16384 };
#define MAX_US (86400LL*1000000)
typedef struct { const guint8 *p; gsize n; } Span;
typedef struct {
    guint id, kind;
    guint32 scale, duration, size, flags;
    guint64 delay_ns, duration_ns;
    gboolean defaults;
    /* Nonzero only for the restricted two-mode Vorbis profile. */
    guint rate, block[2], previous;
} Track;
typedef struct {
    LiltTimeline *out;
    Track track[2];
    guint tracks, elements, samples;
} Scan;

static gboolean add(LiltRanges *r,gint64 start,gint64 end,gint64 tolerance) {
    if (start>=end) return TRUE;
    if (r->count) {
        LiltTimeRange *last=&r->ranges[r->count-1];
        if (start<last->start_us || end<last->end_us) return FALSE;
        if (start-last->end_us<=tolerance) {
            last->end_us=end;
            return TRUE;
        }
    }
    if (r->count>=LILT_TIMELINE_MAX_RANGES) return FALSE;
    r->ranges[r->count++]=(LiltTimeRange){start,end};
    return TRUE;
}
static gboolean normalized(const LiltRanges *r) {
    if (!r || r->count>LILT_TIMELINE_MAX_RANGES) return FALSE;
    for (guint i=0;i<r->count;i++) {
        LiltTimeRange t=r->ranges[i];
        if (t.start_us<0 || t.end_us<=t.start_us || t.end_us>MAX_US ||
            (i && t.start_us<=r->ranges[i-1].end_us)) return FALSE;
    }
    return TRUE;
}
gboolean lilt_ranges_intersect(const LiltRanges *a,const LiltRanges *b,LiltRanges *out) {
    if (!out) return FALSE;
    LiltRanges r={0};
    gboolean ok=normalized(a) && normalized(b);
    for (guint i=0,j=0;ok && i<a->count && j<b->count;) {
        LiltTimeRange x=a->ranges[i], y=b->ranges[j];
        ok=add(&r,MAX(x.start_us,y.start_us),MIN(x.end_us,y.end_us),0);
        if (x.end_us<=y.end_us) ++i;
        if (y.end_us<=x.end_us) ++j;
    }
    *out=ok ? r : (LiltRanges){0};
    return ok;
}
gboolean lilt_ranges_window(const LiltRanges *src,gint64 offset_us,gint64 start_us,
                            gint64 end_us,LiltRanges *out) {
    if (!out) return FALSE;
    LiltRanges r={0};
    gboolean ok=normalized(src) && start_us>=0 && end_us>=start_us &&
                offset_us>=-MAX_US && offset_us<=MAX_US;
    for (guint i=0;ok && i<src->count;i++) {
        LiltTimeRange x=src->ranges[i];
        ok=add(&r,MAX(start_us,x.start_us+offset_us),MIN(end_us,x.end_us+offset_us),0);
    }
    ok=ok && normalized(&r);
    *out=ok ? r : (LiltRanges){0};
    return ok;
}
static Track *find(Scan *s,guint id) {
    for (guint i=0;i<s->tracks;i++) if (s->track[i].id==id) return &s->track[i];
    return NULL;
}
static gboolean declare(Scan *s,Track t) {
    if (!t.id || !t.kind || (s->out->tracks&t.kind) || find(s,t.id) || s->tracks==2) return FALSE;
    s->out->tracks|=t.kind;
    s->track[s->tracks++]=t;
    return TRUE;
}
static gboolean sample(Scan *s,Track *t,gint64 start,gint64 end,gint64 tolerance,gboolean key) {
    if (++s->samples>MAX_SAMPLES || start>=end || end>MAX_US) return FALSE;
    if (end<=0) return TRUE;
    start=MAX(start,0);
    LiltRanges *r=t->kind==LILT_TIMELINE_VIDEO ? &s->out->video : &s->out->audio;
    if (r->count) {
        gint64 delta=start-r->ranges[r->count-1].end_us;
        if (delta < -tolerance || (delta>tolerance && !key)) return FALSE;
    } else if (!key) return FALSE;
    return add(r,start,end,tolerance);
}
static guint64 uint_be(const guint8 *p,guint n) {
    guint64 v=0;
    for (guint i=0;i<n;i++) v=(v<<8)|p[i];
    return v;
}
static void advance(Span *a,gsize n) { a->p+=n; a->n-=n; }

/* ISO BMFF: only self-contained fragments with default-base-is-moof,
 * a complete following mdat and explicit, in-bounds sample extents. */
#define TAG(s) ((guint32)uint_be((const guint8 *)(s),4))
static int box(Scan *s,Span *a,guint32 *id,Span *data) {
    if (a->n<8) return 0;
    guint64 n=uint_be(a->p,4);
    guint h=8;
    if (n==1) {
        if (a->n<16) return 0;
        n=uint_be(a->p+8,8);
        h=16;
    }
    if (n<h || n>LILT_TIMELINE_MAX_BYTES || ++s->elements>MAX_ELEMENTS) return -1;
    if (n>a->n) return 0;
    *id=TAG(a->p+4);
    *data=(Span){a->p+h,(gsize)n-h};
    advance(a,n);
    return 1;
}
static gboolean child(Scan *s,Span a,guint32 id,Span *data) {
    gboolean found=FALSE;
    while (a.n) {
        Span part;
        guint32 kind;
        if (box(s,&a,&kind,&part)!=1 || kind==TAG("edts") || kind==TAG("pssh") ||
            kind==TAG("senc")) return FALSE;
        if (kind!=id) continue;
        if (found) return FALSE;
        found=TRUE;
        *data=part;
    }
    return found;
}
static gboolean mp_track(Scan *s,Span a) {
    Track t={0};
    Span tk,mdia,md,hd,minf,stbl,desc,entry;
    if (!child(s,a,TAG("tkhd"),&tk) || !child(s,a,TAG("mdia"),&mdia) ||
        !child(s,mdia,TAG("mdhd"),&md) || !child(s,mdia,TAG("hdlr"),&hd) ||
        !child(s,mdia,TAG("minf"),&minf) || !child(s,minf,TAG("stbl"),&stbl) ||
        !child(s,stbl,TAG("stsd"),&desc) || desc.n<8 || uint_be(desc.p+4,4)!=1 ||
        !tk.n || !md.n || tk.p[0]>1 || md.p[0]>1 || hd.n<12) return FALSE;
    advance(&desc,8);
    guint32 codec;
    if (box(s,&desc,&codec,&entry)!=1 || desc.n || !entry.n) return FALSE;
    if (TAG(hd.p+8)==TAG("vide") && codec==TAG("avc1")) t.kind=LILT_TIMELINE_VIDEO;
    else if (TAG(hd.p+8)==TAG("soun") && codec==TAG("mp4a")) t.kind=LILT_TIMELINE_AUDIO;
    else return FALSE;
    guint id=tk.p[0]?20:12, ts=md.p[0]?20:12;
    if (tk.n<id+4 || md.n<ts+4) return FALSE;
    t.id=uint_be(tk.p+id,4);
    t.scale=uint_be(md.p+ts,4);
    return t.scale && declare(s,t);
}
static gboolean init_mp(Scan *s,Span a) {
    Span ext={0};
    while (a.n) {
        Span v;
        guint32 id;
        if (box(s,&a,&id,&v)!=1 || id==TAG("pssh")) return FALSE;
        if (id==TAG("trak") && !mp_track(s,v)) return FALSE;
        if (id==TAG("mvex")) {
            if (ext.p) return FALSE;
            ext=v;
        }
    }
    guint count=0;
    while (ext.n) {
        Span v;
        guint32 id;
        if (box(s,&ext,&id,&v)!=1) return FALSE;
        if (id!=TAG("trex")) continue;
        if (v.n!=24 || uint_be(v.p,4) || uint_be(v.p+8,4)!=1) return FALSE;
        Track *t=find(s,uint_be(v.p+4,4));
        if (!t || t->defaults) return FALSE;
        t->defaults=TRUE;
        t->duration=uint_be(v.p+12,4);
        t->size=uint_be(v.p+16,4);
        t->flags=uint_be(v.p+20,4);
        ++count;
    }
    return count && count==s->tracks;
}
static gboolean get32(Span *a,guint32 *v) {
    if (a->n<4) return FALSE;
    *v=uint_be(a->p,4);
    advance(a,4);
    return TRUE;
}
static gint64 to_us(guint64 ticks,guint32 scale) {
    return (gint64)(ticks/scale)*1000000 + ((ticks%scale)*1000000+scale/2)/scale;
}

static gboolean mp_run(Scan *s,Span traf,gsize *cursor,gsize limit) {
    Span hd,dt,run;
    guint32 flags,id,desc=1;
    if (!child(s,traf,TAG("tfhd"),&hd) || !child(s,traf,TAG("tfdt"),&dt) ||
        !child(s,traf,TAG("trun"),&run) || !get32(&hd,&flags) || !get32(&hd,&id) ||
        (flags&~0x3au)!=0x20000u) return FALSE;
    Track *t=find(s,id);
    if (!t) return FALSE;
    guint32 duration=t->duration, size=t->size, def=t->flags;
    if (((flags&2) && !get32(&hd,&desc)) || desc!=1 ||
        ((flags&8) && !get32(&hd,&duration)) ||
        ((flags&16) && !get32(&hd,&size)) ||
        ((flags&32) && !get32(&hd,&def)) || hd.n) return FALSE;
    guint32 version;
    if (!get32(&dt,&version) || !((version==0 && dt.n==4) ||
                                 (version==0x01000000 && dt.n==8))) return FALSE;
    guint64 tick=uint_be(dt.p,dt.n);
    if (tick>86400ULL*t->scale) return FALSE;
    guint32 count,offset,first=def;
    if (!get32(&run,&flags) || (flags&~0x01000f04u)!=1u || (flags&0x404)==0x404 ||
        !get32(&run,&count) || !count || count>MAX_SAMPLES-s->samples ||
        !get32(&run,&offset) || offset!=*cursor ||
        ((flags&4) && !get32(&run,&first))) return FALSE;
    for (guint i=0;i<count;i++) {
        guint32 f=i?def:first, cto=0;
        if (((flags&0x100) && !get32(&run,&duration)) ||
            ((flags&0x200) && !get32(&run,&size)) ||
            ((flags&0x400) && !get32(&run,&f)) ||
            ((flags&0x800) && !get32(&run,&cto)) ||
            cto || !duration || !size || size>limit-*cursor) return FALSE;
        gboolean sync=t->kind==LILT_TIMELINE_AUDIO ||
                      (!(f&0x10000) && (f&0x03000000)!=0x01000000);
        if (!sample(s,t,to_us(tick,t->scale),to_us(tick+duration,t->scale),0,sync)) return FALSE;
        tick+=duration;
        *cursor+=size;
    }
    return run.n==0;
}
static gboolean mp_fragment(Scan *s,Span frag,gsize start,gsize bytes) {
    gsize pos=start, limit=start+bytes;
    while (frag.n) {
        guint32 id;
        Span v;
        if (box(s,&frag,&id,&v)!=1) return FALSE;
        if (id==TAG("traf")) {
            if (!mp_run(s,v,&pos,limit)) return FALSE;
        } else if (id!=TAG("mfhd")) return FALSE;
    }
    return bytes && pos==limit;
}
static gboolean mp_scan(Scan *s,Span a) {
    const guint8 *base=NULL;
    Span frag={0};
    gboolean ftyp=FALSE;
    while (a.n) {
        const guint8 *start=a.p;
        guint32 id;
        Span v;
        int rc=box(s,&a,&id,&v);
        if (rc<1) return rc==0;
        if (!ftyp) {
            if (id!=TAG("ftyp")) return FALSE;
            ftyp=TRUE;
        } else if (id==TAG("moov")) {
            if (s->tracks || !init_mp(s,v)) return FALSE;
        } else if (id==TAG("moof")) {
            if (base || !s->tracks) return FALSE;
            base=start;
            frag=v;
        } else if (id==TAG("mdat")) {
            if (!base || !mp_fragment(s,frag,(gsize)(v.p-base),v.n)) return FALSE;
            base=NULL;
        } else if (id!=TAG("free") && id!=TAG("skip") && id!=TAG("styp") &&
                   id!=TAG("sidx") && id!=TAG("emsg") && id!=TAG("prft") &&
                   id!=TAG("mfra")) return FALSE;
    }
    return TRUE;
}
#undef TAG

/* WebM: the segment can have unknown size. Credit only whole finite
 * clusters, and never search compressed packet bytes for boundaries. */
enum { EBML=0x1a45dfa3, SEGMENT=0x18538067, INFO=0x1549a966,
       TRACKS=0x1654ae6b, CLUSTER=0x1f43b675 };
static int vint(Span *a,gboolean id,guint64 *v) {
    if (!a->n) return 0;
    guint n=1, mask=128;
    while (mask && !(a->p[0]&mask)) { mask>>=1; n++; }
    if (n>(id?4u:8u)) return -1;
    if (a->n<n) return 0;
    guint64 value=uint_be(a->p,n);
    if (!id) {
        guint64 bits=(1ULL<<(7*n))-1;
        value&=bits;
        if (value==bits) value=G_MAXUINT64;
    }
    *v=value;
    advance(a,n);
    return 1;
}
static int ebml(Scan *s,Span *a,guint32 *id,Span *v) {
    guint64 tag,n;
    int rc=vint(a,TRUE,&tag);
    if (rc!=1) return rc;
    rc=vint(a,FALSE,&n);
    if (rc!=1) return rc;
    if (n>LILT_TIMELINE_MAX_BYTES || ++s->elements>MAX_ELEMENTS) return -1;
    if (n>a->n) return 0;
    *id=tag;
    *v=(Span){a->p,(gsize)n};
    advance(a,n);
    return 1;
}
static gboolean number(Span v,guint64 *x) {
    if (!v.n || v.n>8) return FALSE;
    *x=uint_be(v.p,v.n);
    return TRUE;
}
/* Vorbis I, restricted to one common libvorbis setup. The three Xiph
 * headers are laced into CodecPrivate. Do not parse codebooks in the script
 * process: check the exact two-mode setup suffix instead. All actual packet
 * and setup decoding is still confined to the isolated media worker. */
static gboolean vorbis_private(Track *t,Span a) {
    if (a.n<3 || a.n>65536 || a.p[0]!=2 || a.p[1]!=30) return FALSE;
    advance(&a,2);
    guint comment=0,part;
    do {
        if (!a.n) return FALSE;
        part=a.p[0];
        advance(&a,1);
        comment+=part;
    } while (part==255);
    if (comment<7 || a.n<30+comment+19 || memcmp(a.p,"\001vorbis",7) ||
        uint_be(a.p+7,4) || !a.p[11] || a.p[11]>8 || a.p[29]!=1 ||
        memcmp(a.p+30,"\003vorbis",7)) return FALSE;
    t->rate=(guint)a.p[12]|((guint)a.p[13]<<8)|((guint)a.p[14]<<16)|((guint)a.p[15]<<24);
    guint small=a.p[28]&15, large=a.p[28]>>4;
    if (t->rate<8000 || t->rate>48000 || small<6 || small>=large || large>13) return FALSE;
    t->block[0]=1u<<small;
    t->block[1]=1u<<large;
    advance(&a,30+comment);
    if (memcmp(a.p,"\005vorbis",7) || !a.p[a.n-1]) return FALSE;
    /* Least-significant-bit first: 6-bit count-minus-one, two 41-bit
     * modes (blockflag, window, transform, mapping), framing bit, padding.
     * Require short/mapping 0 then long/mapping 1; both transforms zero. */
    const guint8 *p=a.p+a.n-12;
    guint shift=7;
    while (!(p[11]&(1u<<shift))) --shift;
    for (guint i=0;i<=88;i++) {
        guint pos=i+shift;
        guint bit=(p[pos/8]>>(pos%8))&1u;
        if (bit!=(guint)(i==0 || i==47 || i==80 || i==88)) return FALSE;
    }
    return TRUE;
}
static gboolean webm_track(Scan *s,Span a) {
    Track t={0};
    guint64 id=0, kind=0;
    guint codec=0;
    Span private={0};
    gboolean vorbis=FALSE;
    while (a.n) {
        Span v;
        guint32 tag;
        if (ebml(s,&a,&tag,&v)!=1) return FALSE;
        switch (tag) {
        case 0xd7: if (id || !number(v,&id) || !id || id>G_MAXUINT) return FALSE; break;
        case 0x83: if (kind || !number(v,&kind) || (kind!=1 && kind!=2)) return FALSE; break;
        case 0x86:
            if (codec) return FALSE;
            if (v.n==5 && (!memcmp(v.p,"V_VP9",5) || !memcmp(v.p,"V_VP8",5))) codec=1;
            else if (v.n==6 && !memcmp(v.p,"A_OPUS",6)) codec=2;
            else if (v.n==8 && !memcmp(v.p,"A_VORBIS",8)) { codec=2; vorbis=TRUE; }
            else return FALSE;
            break;
        case 0x63a2:
            if (private.p) return FALSE;
            private=v;
            break;
        case 0x23e383:
            if (!number(v,&t.duration_ns) || !t.duration_ns || t.duration_ns>1000000000)
                return FALSE;
            break;
        case 0x56aa:
            if (!number(v,&t.delay_ns) || t.delay_ns>1000000000) return FALSE;
            break;
        case 0x23314f: case 0x537f: case 0x6d80: return FALSE; /* scale, offset, encodings */
        default: break;
        }
    }
    if (kind!=codec || (kind==1 && (!t.duration_ns || t.delay_ns))) return FALSE;
    if (vorbis && (t.delay_ns || !vorbis_private(&t,private))) return FALSE;
    t.id=id;
    t.kind=kind;
    return declare(s,t);
}
static gboolean webm_init(Scan *s,Span a,gboolean info) {
    while (a.n) {
        Span v;
        guint32 tag;
        if (ebml(s,&a,&tag,&v)!=1) return FALSE;
        if (info && tag==0x2ad7b1) {
            guint64 scale;
            if (!number(v,&scale) || scale!=1000000) return FALSE;
        } else if (!info && tag==0xae && !webm_track(s,v)) return FALSE;
    }
    return info || s->tracks;
}
/* Opus TOC: duration of each coded frame and count carried by this packet. */
static guint64 opus_ns(Span a) {
    if (!a.n) return 0;
    guint cfg=a.p[0]>>3, code=a.p[0]&3;
    guint us=cfg>=16 ? (2500u<<(cfg&3)) : cfg>=12 ? (10000u<<(cfg&1)) :
             (cfg&3)==3 ? 60000u : (10000u<<(cfg&3));
    guint count=code==0 ? 1 : code!=3 ? 2 : a.n>=2 ? (a.p[1]&63) : 0;
    return us*count<=120000 ? us*count*1000u : 0;
}

static gboolean webm_block(Scan *s,Span a,gint64 base,guint64 trim,gboolean simple) {
    guint64 id;
    if (vint(&a,FALSE,&id)!=1 || id>G_MAXUINT || a.n<=3 || (a.p[2]&0x0e)) return FALSE;
    Track *t=find(s,id);
    if (!t || (!simple && t->kind==1)) return FALSE;
    gint relative=uint_be(a.p,2);
    if (relative>=32768) relative-=65536;
    gboolean key=t->kind==2 || (a.p[2]&0x80);
    advance(&a,3);
    guint64 ns=t->duration_ns;
    if (t->rate) {
        if (a.p[0]&1) return FALSE; /* headers do not carry samples */
        guint mode=(a.p[0]>>1)&1, prev=t->previous;
        t->previous=t->block[mode];
        /* The first block primes the overlapping windows, producing no
         * PCM. Each later block contributes (previous+current)/4 samples. */
        if (!prev) return !trim && ++s->samples<=MAX_SAMPLES;
        if (mode && ((a.p[0]>>2)&1)!=(prev==t->block[1])) return FALSE;
        ns=((guint64)(prev+t->previous)*250000000+t->rate/2)/t->rate;
    } else if (t->kind==2) ns=opus_ns(a);
    if (!ns || trim>=ns) return FALSE;
    gint64 start=(base+relative)*1000000-(gint64)t->delay_ns;
    gint64 end=start+(gint64)(ns-trim);
    if (t->rate && s->out->audio.count &&
        ABS(start/1000-s->out->audio.ranges[s->out->audio.count-1].end_us)>1000)
        return FALSE; /* no Vorbis gap repair, reset on discontinuity */
    /* Block timecodes are quantized to ms; coded durations are finer. */
    return sample(s,t,start/1000,(end+500)/1000,1000,key);
}
static gboolean webm_group(Scan *s,Span a,gint64 base) {
    Span block={0};
    guint64 trim=0;
    while (a.n) {
        guint32 tag;
        Span v;
        if (ebml(s,&a,&tag,&v)!=1) return FALSE;
        if (tag==0xa1 && !block.p) block=v;
        else if (tag==0x75a2 && !trim) {
            if (!number(v,&trim) || (v.p[0]&128)) return FALSE;
        } else return FALSE;
    }
    return block.p && webm_block(s,block,base,trim,FALSE);
}
static gboolean webm_cluster(Scan *s,Span a) {
    guint64 base=G_MAXUINT64;
    guint before=s->samples;
    while (a.n) {
        guint32 tag;
        Span v;
        if (ebml(s,&a,&tag,&v)!=1) return FALSE;
        if (tag==0xe7) {
            if (base!=G_MAXUINT64 || !number(v,&base) || base>86400000) return FALSE;
        } else if (tag==0xa3 || tag==0xa0) {
            if (base==G_MAXUINT64 || !(tag==0xa3 ? webm_block(s,v,base,0,TRUE)
                                                   : webm_group(s,v,base))) return FALSE;
        } else if (tag!=0xbf && tag!=0xec && tag!=0xa7 && tag!=0xab) return FALSE;
    }
    return before!=s->samples;
}
static gboolean webm_scan(Scan *s,Span a) {
    Span v;
    guint32 tag;
    int rc=ebml(s,&a,&tag,&v);
    if (rc!=1) return rc==0;
    if (tag!=EBML) return FALSE;
    guint64 id,n;
    rc=vint(&a,TRUE,&id);
    if (rc!=1) return rc==0;
    if (id!=SEGMENT) return FALSE;
    rc=vint(&a,FALSE,&n);
    if (rc!=1) return rc==0;
    if (n!=G_MAXUINT64 && (n>LILT_TIMELINE_MAX_BYTES || n<a.n)) return FALSE;
    gboolean info=FALSE;
    while (a.n) {
        rc=ebml(s,&a,&tag,&v);
        if (rc!=1) return rc==0;
        if (tag==INFO) {
            if (info || !webm_init(s,v,TRUE)) return FALSE;
            info=TRUE;
        } else if (tag==TRACKS) {
            if (s->tracks || !webm_init(s,v,FALSE)) return FALSE;
        } else if (tag==CLUSTER) {
            if (!info || !s->tracks || !webm_cluster(s,v)) return FALSE;
        } else if (tag!=0x114d9b74 && tag!=0x1c53bb6b && tag!=0x1254c367 &&
                   tag!=0xec && tag!=0xbf) return FALSE;
    }
    return TRUE;
}

gboolean lilt_timeline_scan(const guint8 *prefix,gsize length,LiltTimeline *out) {
    if (!out) return FALSE;
    memset(out,0,sizeof *out);
    if (!length) return TRUE;
    if (!prefix || length>LILT_TIMELINE_MAX_BYTES) return FALSE;
    if (length<4) return TRUE;
    Scan s={.out=out};
    Span a={prefix,length};
    gboolean ok=uint_be(prefix,4)==EBML ? webm_scan(&s,a) : mp_scan(&s,a);
    if (ok) {
        if (out->tracks==1) out->buffered=out->video;
        else if (out->tracks==2) out->buffered=out->audio;
        else if (out->tracks==3) ok=lilt_ranges_intersect(&out->video,&out->audio,&out->buffered);
    }
    if (!ok) memset(out,0,sizeof *out);
    return ok;
}
