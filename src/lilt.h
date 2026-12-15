#ifndef LILT_H
#define LILT_H
#include <gtk/gtk.h>
#include "origin.h"
#include "script_action.h"
#include "media_query.h"

#define LILT_VERSION "0.1.0"
#define LILT_MAX_BODY (4u * 1024u * 1024u)
#define LILT_MAX_NODES 16000
#define LILT_MAX_DEPTH 128
#define LILT_MAX_RULES 1024
#define LILT_MAX_CSP_BYTES 16384u
#define LILT_MAX_CSP_FIELDS 16u
#define LILT_MAX_HEIGHT 1000000
#define LILT_MAX_TEXT 500000
#define LILT_MATCH_LIMIT 500u

typedef struct Document Document;
typedef struct ScriptSession ScriptSession;
typedef struct DocPolicy DocPolicy;
typedef enum {
    CSP_DEFAULT,CSP_IMAGE,CSP_MEDIA,CSP_CONNECT,CSP_STYLE,CSP_STYLE_ELEM,CSP_STYLE_ATTR,
    CSP_SCRIPT,CSP_SCRIPT_ELEM,CSP_BASE,CSP_FORM,CSP_COUNT
} PolicyKind;
typedef enum { FLEX_AUTO,FLEX_START,FLEX_END,FLEX_CENTER,FLEX_STRETCH,FLEX_BETWEEN,FLEX_AROUND,FLEX_EVEN } FlexAlign;
typedef struct {
    char *url, *mime, *refresh, *csp;
    GBytes *body;
    long status;
    unsigned capture_allowed,capture_all;
    /* End offsets in csp retain enforced HTTP field boundaries without
     * duplicating policy text. Only final HTTP(S) responses populate them. */
    guint16 csp_ends[LILT_MAX_CSP_FIELDS];
    guint8 csp_count,csp_dropped;
} Response;
typedef struct {
    GdkRGBA color, bg, edge[4];
    double margin[4], padding[4], border[4];
    double width, height, minwidth, minheight, maxwidth, maxheight, font, line, radius;
    enum { INLINE, BLOCK, HIDDEN, BREAK, IMAGE, RULE, LIST } display;
    enum { TABLE_NONE, TABLE_BOX, TABLE_COLUMNS, TABLE_COLUMN, TABLE_GROUP, TABLE_ROW, TABLE_CELL, TABLE_CAPTION } table_part;
    gboolean contents,border_collapse,vertical,vertical_ltr,kerning_off,inline_ink,anonymous_row,suppress_marker,measure_text,zero_line;
    gboolean flex,column,reverse,wrap,wrap_reverse,safe_justify,safe_align,auto_minheight;
    int order;
    double grow,shrink,basis,row_gap,col_gap;
    FlexAlign justify,align,self,lines;
    gboolean auto_left, auto_right, border_box, bold, italic, mono, underline, center, pre, nowrap, invisible, clip;
    enum { STATIC_BOX, RELATIVE_BOX, ABSOLUTE_BOX, FIXED_BOX } position;
    double top,left,spacing_x,spacing_y;
    double outline,letter_spacing,indent,opacity;
    enum { TEXT_DEFAULT, TEXT_UPPER, TEXT_LOWER, TEXT_TITLE } transform_text;
    gboolean smallcaps;
    GdkRGBA outline_color;
    guint8 overflow_mode;
    gboolean inline_box, left_set, top_set, floated, clear, transform_box, perspective_box, flow_root, clip_only;
    double translate_x,translate_y;
    int background_kind;
    double tile_w, tile_h, pos_x, pos_y, angle, stop1, stop2, radius_bg;
    gboolean stop1_px, stop2_px;
    GdkRGBA start_color,end_color;
    char family[64];
} Style;
typedef struct Node {
    char *name, *text, *script, *script_url, *edited, *content, *bg_current;
    GHashTable *vars;
    struct Node *pseudo[4];
    gboolean own_color, own_font, own_family, first_used, line_used;
    unsigned index,reverse_index,type_index,reverse_type_index;
    int toggle;
    gboolean scriptable,laid_out;
    guint8 virtual_frame;
    guint32 raw_offset,raw_length; /* offsets only, for script policy diagnostics */
    GHashTable *attr;
    struct Node *parent, *first, *last, *next, *prev;
    Style style;
    double x, y, w, h, intrinsic,grid_min;
    GdkPixbuf *pix;
} Node;
/* Traverse the children of the CSS box, including descendants promoted out
 * of display:contents. The document tree is untouched. */
static inline Node *box_child(Node *parent,Node *after){
    Node *n;
    if(!after)n=parent->first;
    else{
        while(after!=parent&&!after->next)after=after->parent;
        n=after==parent?NULL:after->next;
    }
    while(n&&n->style.contents){
        if(n->first){n=n->first;continue;}
        while(n!=parent&&!n->next)n=n->parent;
        n=n==parent?NULL:n->next;
    }
    return n;
}
typedef struct { char *selector,*body,*media; unsigned priority,order,pseudo,layer; Node *owner; gboolean enabled,expired; } Rule;
typedef struct { double x,y,w,h; const char *href; } Link;
struct Document {
    LiltOrigin origin;
    DocPolicy *policy;
    unsigned capture_allowed,capture_all;
    ScriptSession *session;
    gboolean action_limit;
    guint synthetic_sources;
    guint media_action;
    gint64 media_seek_us;
    struct LiltFeed *feed;
    Node *buffered_video;
    GBytes *buffered_clip,*buffered_audio;
    char *buffered_type;
    GPtrArray *nodes, *rules, *controls;
    GArray *links;
    GRegex *find_pattern;
    GArray *find_y;
    guint find_active;
    GHashTable *layers;
    Node *root,*body, *html;
    char *title,*url,*base;
    int viewport_w,viewport_h,height;
    unsigned viewport_scale;
    double scroll_y;
    gboolean truncated,policy_incomplete;
    size_t text_bytes,work,pseudo_count,generated_bytes;
    int image_count, script_status;
    /* Remaining acquisition capacity is transferred to the worker's
     * host-owned lease once, never recalculated from retained scripts. */
    gsize source_bytes_left;
    guint source_hops_left,source_slots_left;
    guint script_errors;
    ScriptLog log;
    gboolean script_hidden,script_capable;
};
static inline MediaViewport document_viewport(const Document *doc){
    return (MediaViewport){
        doc->viewport_w>0?(unsigned)doc->viewport_w:800,
        doc->viewport_h>0?(unsigned)doc->viewport_h:600,
        doc->viewport_scale?doc->viewport_scale:1000,!!doc->script_capable
    };
}
void find_start(Document *d,const char *text);
void find_clear(Document *d);
void find_matches(Document *d,PangoLayout *layout,double y);
const char *attr(const Node *node,const char *key);
gboolean tag(const Node *node,const char *name);
/* A template's contents are inert, even when author CSS overrides the UA
 * display rule. The tokenizer's immutable ancestry initially represents its
 * fragment; the JS worker moves the children into a separate owner document. */
static inline gboolean template_content(const Node *n){
    unsigned depth=0;
    for(const Node *p=n?n->parent:NULL;p;p=p->parent){
        if(++depth>LILT_MAX_DEPTH||tag(p,"template"))return TRUE;
    }
    return FALSE;
}
Document *parse_document(const char *url,const char *source,size_t size);
void free_document(Document *d);
void policy_add(Document *d,const char *raw);
void policy_clear(Document *d);
gboolean policy_url(const Document *d,PolicyKind kind,const char *url);
gboolean policy_inline(const Document *d,PolicyKind kind,const Node *n,const char *text);
void clear_generated(Node *n);
Document *document_from_response(Response *r,GError **err);
gboolean css_color(const char *text,const GdkRGBA *current,GdkRGBA *out);
void add_css(Document *doc,const char *text);
void add_sheet(Document *doc,Node *owner,const char *text);
void compute_styles(Document *doc,int width,int height);
void fit_contents(Node *parent,double available);
void render(Document *doc,cairo_t *cr,int width,int height);
const char *link_at(Document *doc,double x,double y);
gboolean snapshot(Document *doc,const char *path,int width,int height,GError **err);
char *resolve_url(const char *base,const char *uri);
char *navigation_url(const char *base,const char *uri);
char *document_refresh(Document *d,const char *header,guint *delay);
char *address_target(const char *text);
Response *fetch(const char *uri,GCancellable *cancel,GError **err);
void free_response(Response *r);
GStrv response_policy_fields(const Response *r);
void load_resources(Document *doc,GCancellable *cancel);
int browser(int argc,char **argv,const char *url);
int browser_preview(int argc,char **argv);
extern const char *start_page;
extern gboolean enable_local_scripts;
void run_scripts(Document *doc,GCancellable *cancel);
void run_gui_scripts(Document *doc,GCancellable *cancel);
GSubprocess *scripts_worker(const Document *doc);
void scripts_close(Document *doc);
guint scripts_wait_ms(const Document *doc);
gboolean scripts_need_resize(const Document *doc);
gboolean scripts_control(Document *d,Node *which,unsigned event,const char *value,
                         GCancellable *cancel,GAsyncReadyCallback cb,gpointer data);
gboolean scripts_playback(Document *d,Node *video,const ScriptPlayback *state,
                          GCancellable *cancel,GAsyncReadyCallback cb,gpointer data);
gboolean scripts_finish(Document *d,GAsyncResult *res);
#endif

