#include "mse.h"

/* Structural, single-buffer gate, not a media decoder. Only inspect bounded
 * container-level headers. Codec configuration, samples and timestamps are
 * left to the isolated worker. Each complete element is consumed only once. */
enum { MAX_UNITS=65536, MAX_CHILDREN=4096 };
typedef struct {
    gboolean ftyp, moov, pending;
} Mp4;
typedef struct {
    gboolean ebml, segment, info, tracks, in_cluster, timestamp, block;
    gsize segment_end, cluster_end;
} Webm;
struct LiltMse {
    guint8 *data;
    gsize size, cap, pos;
    guint appends, units, segments;
    gboolean mp4, failed, sealed;
    union { Mp4 mp; Webm web; } state;
};

static gboolean fail(GError **err,GIOErrorEnum code,const char *msg) {
    g_set_error_literal(err,G_IO_ERROR,code,msg);
    return FALSE;
}
gboolean lilt_mse_supported(const char *type) { return lilt_mse_type_ok(type); }
LiltMse *lilt_mse_new(const char *type,GError **err) {
    int kind=lilt_mse_type_kind(type);
    if (!kind) {
        fail(err,G_IO_ERROR_NOT_SUPPORTED,"Unsupported muxed video type or codec declaration.");
        return NULL;
    }
    LiltMse *b=g_new0(LiltMse,1);
    b->mp4=kind==1;
    return b;
}
void lilt_mse_reset(LiltMse *b) {
    if (!b) return;
    g_free(b->data);
    *b=(LiltMse){.mp4=b->mp4};
}
void lilt_mse_free(LiltMse *b) {
    if (b) g_free(b->data);
    g_free(b);
}
const char *lilt_mse_mime(const LiltMse *b) {
    return !b ? NULL : b->mp4 ? "video/mp4" : "video/webm";
}
gsize lilt_mse_size(const LiltMse *b) { return b ? b->size : 0; }
guint lilt_mse_segments(const LiltMse *b) { return b ? b->segments : 0; }

/* ISO BMFF. Require fragmented layout: ftyp + moov/trak/mvex, then one or
 * more moof + mdat groups. No open-ended box sizes or partial final boxes. */
typedef struct {
    guint32 id;
    gsize header, bytes;
} Element;
static guint32 be32(const guint8 *p) {
    return ((guint32)p[0]<<24) | ((guint32)p[1]<<16) | ((guint32)p[2]<<8) | p[3];
}
#define BOX(s) be32((const guint8 *)(s))
static int box(const guint8 *p,gsize n,Element *e) {
    if (n<8) return 0;
    guint64 size=be32(p);
    e->id=be32(p+4);
    e->header=8;
    if (size==1) {
        if (n<16) return 0;
        size=((guint64)be32(p+8)<<32) | be32(p+12);
        e->header=16;
    }
    if (size<e->header || size>LILT_MSE_MAX_BYTES) return -1;
    e->bytes=(gsize)size;
    return size<=n ? 1 : 0;
}
static gboolean bmff_children(const guint8 *p,gsize n,guint32 a,guint32 b) {
    gboolean first=FALSE,second=FALSE;
    for (guint i=0;n && i<MAX_CHILDREN;++i) {
        Element e;
        if (box(p,n,&e)!=1 || e.id==BOX("pssh")) return FALSE;
        if (e.id==a && e.bytes>e.header) first=TRUE;
        if (e.id==b && e.bytes>e.header) second=TRUE;
        p+=e.bytes;
        n-=e.bytes;
    }
    return !n && first && second;
}
static gboolean parse_mp4(LiltMse *b) {
    Mp4 *s=&b->state.mp;
    while (b->pos<b->size) {
        const guint8 *p=b->data+b->pos;
        Element e;
        int rc=box(p,b->size-b->pos,&e);
        if (rc!=1) return rc==0;
        if (++b->units>MAX_UNITS) return FALSE;
        gsize n=e.bytes-e.header;
        if (!s->ftyp) {
            if (e.id!=BOX("ftyp") || n<8) return FALSE;
            s->ftyp=TRUE;
        } else if (e.id==BOX("moov")) {
            if (s->moov || !bmff_children(p+e.header,n,BOX("trak"),BOX("mvex"))) return FALSE;
            s->moov=TRUE;
        } else if (e.id==BOX("moof")) {
            if (!s->moov || s->pending ||
                !bmff_children(p+e.header,n,BOX("mfhd"),BOX("traf"))) return FALSE;
            s->pending=TRUE;
        } else if (e.id==BOX("mdat")) {
            if (!n || (!s->pending && !b->segments)) return FALSE;
            if (s->pending) b->segments++;
            s->pending=FALSE;
        } else if (e.id!=BOX("free") && e.id!=BOX("skip") && e.id!=BOX("styp") &&
                   e.id!=BOX("sidx") && e.id!=BOX("emsg") && e.id!=BOX("prft") &&
                   e.id!=BOX("mfra")) return FALSE;
        b->pos+=e.bytes;
    }
    return TRUE;
}
#undef BOX

/* EBML IDs retain their marker; size VINTs remove it. An unknown length is
 * legal here only on Segment and Cluster. Never scan compressed payloads for
 * byte patterns to find a boundary. */
enum {
    EBML=0x1a45dfa3, SEGMENT=0x18538067, INFO=0x1549a966, TRACKS=0x1654ae6b,
    CLUSTER=0x1f43b675, SEEK_HEAD=0x114d9b74, CUES=0x1c53bb6b, TAGS=0x1254c367
};
static int vint(const guint8 *p,gsize n,guint max,guint64 *value) {
    if (!n) return 0;
    guint width=1, mask=0x80;
    while (width<=max && !(p[0]&mask)) { ++width; mask>>=1; }
    if (width>max) return -1;
    if (width>n) return 0;
    guint64 z=max==4 ? p[0] : (p[0] & (mask-1));
    for (guint i=1;i<width;++i) z=(z<<8) | p[i];
    *value=max==8 && z==(((guint64)1<<(7*width))-1) ? G_MAXUINT64 : z;
    return (int)width;
}
static int ebml_header(const guint8 *p,gsize n,Element *e) {
    guint64 id, payload;
    int i=vint(p,n,4,&id);
    if (i<=0) return i;
    int j=vint(p+i,n-(gsize)i,8,&payload);
    if (j<=0) return j;
    e->id=(guint32)id;
    e->header=(gsize)(i+j);
    if (payload==G_MAXUINT64) e->bytes=G_MAXSIZE;
    else {
        if (payload>LILT_MSE_MAX_BYTES-e->header) return -1;
        e->bytes=e->header+(gsize)payload;
    }
    return 1;
}
static gboolean webm_header(const guint8 *p,gsize n) {
    gboolean found=FALSE;
    for (guint i=0;n && i<MAX_CHILDREN;++i) {
        Element e;
        if (ebml_header(p,n,&e)!=1 || e.bytes>n) return FALSE;
        if (e.id==0x4282) {
            if (found || e.bytes-e.header!=4 || memcmp(p+e.header,"webm",4)) return FALSE;
            found=TRUE;
        }
        p+=e.bytes;
        n-=e.bytes;
    }
    return !n && found;
}
static gboolean finish_cluster(LiltMse *b) {
    Webm *s=&b->state.web;
    if (!s->timestamp || !s->block) return FALSE;
    s->in_cluster=FALSE;
    ++b->segments;
    return TRUE;
}
static gboolean parse_webm(LiltMse *b) {
    Webm *s=&b->state.web;
    while (b->pos<b->size) {
        const guint8 *p=b->data+b->pos;
        gsize left=b->size-b->pos;
        Element e;
        int rc=ebml_header(p,left,&e);
        if (rc!=1) return rc==0;
        if (s->segment && b->size>s->segment_end) return FALSE;
        if (s->in_cluster && s->cluster_end==G_MAXSIZE &&
            (e.id==CLUSTER || e.id==CUES || e.id==TAGS || e.id==SEEK_HEAD)) {
            if (!finish_cluster(b)) return FALSE;
        }
        gsize end=e.bytes==G_MAXSIZE ? G_MAXSIZE : b->pos+e.bytes;
        if (end!=G_MAXSIZE && (end>LILT_MSE_MAX_BYTES ||
            (s->segment && end>s->segment_end) || (s->in_cluster && end>s->cluster_end)))
            return FALSE;
        gboolean container=e.id==SEGMENT || e.id==CLUSTER;
        if (!container) {
            if (end==G_MAXSIZE) return FALSE;
            if (e.bytes>left) return TRUE;
        }
        if (++b->units>MAX_UNITS) return FALSE;
        if (!s->ebml) {
            if (e.id!=EBML || !webm_header(p+e.header,e.bytes-e.header)) return FALSE;
            s->ebml=TRUE;
        } else if (!s->segment) {
            if (e.id!=SEGMENT || end<b->size) return FALSE;
            s->segment=TRUE;
            s->segment_end=end;
        } else if (s->in_cluster) {
            if (container) return FALSE;
            if (e.id==0xe7) {
                if (s->timestamp || e.bytes<=e.header || e.bytes-e.header>8) return FALSE;
                s->timestamp=TRUE;
            } else if (e.id==0xa3 || e.id==0xa0) {
                if (!s->timestamp || e.bytes-e.header<4) return FALSE;
                s->block=TRUE;
            }
        } else if (e.id==INFO) {
            if (s->info || e.bytes==e.header) return FALSE;
            s->info=TRUE;
        } else if (e.id==TRACKS) {
            if (s->tracks || e.bytes==e.header) return FALSE;
            s->tracks=TRUE;
        } else if (e.id==CLUSTER) {
            if (!s->info || !s->tracks) return FALSE;
            s->in_cluster=TRUE;
            s->block=s->timestamp=FALSE;
            s->cluster_end=end;
        } else if (e.id!=SEEK_HEAD && e.id!=CUES && e.id!=TAGS &&
                   e.id!=0xec && e.id!=0xbf) return FALSE;
        b->pos+=container ? e.header : e.bytes;
        if (s->in_cluster && b->pos==s->cluster_end && !finish_cluster(b)) return FALSE;
    }
    return TRUE;
}

gboolean lilt_mse_append(LiltMse *b,const guint8 *bytes,gsize n,GError **err) {
    if (!b || b->failed || b->sealed)
        return fail(err,G_IO_ERROR_CLOSED,"Source buffer needs a reset.");
    if (!n) return TRUE;
    if (!bytes) return fail(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing source bytes.");
    if (n>LILT_MSE_MAX_BYTES-b->size || b->appends>=LILT_MSE_MAX_APPENDS)
        return fail(err,G_IO_ERROR_NO_SPACE,"Source buffer quota exceeded.");
    if (b->size+n>b->cap) {
        gsize capacity=MAX(b->cap,(gsize)4096);
        while (capacity<b->size+n) capacity*=2;
        guint8 *p=g_try_realloc(b->data,capacity);
        if (!p) return fail(err,G_IO_ERROR_NO_SPACE,"Not enough source buffer memory.");
        b->data=p;
        b->cap=capacity;
    }
    memcpy(b->data+b->size,bytes,n);
    b->size+=n;
    ++b->appends;
    if (!(b->mp4 ? parse_mp4(b) : parse_webm(b))) {
        b->failed=TRUE;
        return fail(err,G_IO_ERROR_INVALID_DATA,"Unexpected segment structure; reset required.");
    }
    return TRUE;
}

const guint8 *lilt_mse_prefix(const LiltMse *b,gsize *available) {
    if (!available) return NULL;
    *available=b&&!b->failed&&!b->sealed?b->size:0;
    return *available?b->data:NULL;
}

GBytes *lilt_mse_end(LiltMse *b,GError **err) {
    if (!b || b->failed || b->sealed) {
        fail(err,G_IO_ERROR_CLOSED,"Source buffer needs a reset.");
        return NULL;
    }
    gboolean complete=b->pos==b->size;
    if (b->mp4) complete=complete && !b->state.mp.pending;
    else {
        Webm *s=&b->state.web;
        complete=complete && (s->segment_end==G_MAXSIZE || s->segment_end==b->size);
        if (complete && s->in_cluster)
            complete=s->cluster_end==G_MAXSIZE && finish_cluster(b);
    }
    if (!complete || !b->segments) {
        fail(err,G_IO_ERROR_PARTIAL_INPUT,"Missing or incomplete media segment.");
        return NULL;
    }
    b->sealed=TRUE;
    GBytes *result=g_bytes_new_take(b->data,b->size);
    b->data=NULL;
    b->cap=0;
    return result;
}
