#include "src/controls.h"
#include <string.h>

static Document *make(const char *content){
    return parse_document("https://example.org/a/f?old=abc#previous",content,strlen(content));
}
static Node *el(Document *d,const char *id){
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!strcmp(attr(n,"id"),id))return n;
    }
    g_assert_not_reached();
}
static const char fixture[]="<form id='test' action='/echo?stale#anchor'><input id='q' name='q' required>"
    "<input name='filter' type=checkbox value='a' checked id=c><input name=filter type=checkbox value=b id=c2>"
    "<input name='r' type=radio value=1 id=r checked><input name=r type=radio value=2 id=r2>"
    "<textarea id=m name=m>line1\nline2</textarea><input name='hidden' type=hidden value='^'>"
    "<select name='fmt' id='fmt'><option value=one>One</option><option value=two selected>Two</select>"
    "<input disabled name=x value=not><button type=submit name=button id=s value='go'>Go</button>"
    "<button type=reset id=reset>Clear</button></form><form><input name=y value='ignored'></form>";

static void encode(void){
    Document *d=make(fixture);Node *s=el(d,"s");
    g_assert_null(form_target(d,s,NULL));
    field_change(el(d,"q"),"C++ / α");
    field_toggle(d,el(d,"c2"));field_toggle(d,el(d,"r2"));
    g_assert_false(field_checked(el(d,"r")));g_assert_true(field_checked(el(d,"r2")));
    char *q=form_target(d,s,NULL);
    g_assert_cmpstr(q,==,"https://example.org/echo?q=C%2B%2B+%2F+%CE%B1&filter=a&filter=b&r=2&m=line1%0D%0Aline2&hidden=%5E&fmt=two&button=go#anchor");
    g_free(q);field_reset(d,el(d,"reset"));
    g_assert_true(field_checked(el(d,"r")));g_assert_false(field_checked(el(d,"r2")));
    g_assert_false(field_checked(el(d,"c2")));g_assert_cmpstr(field_value(el(d,"q")),==,"");
    g_assert_null(form_target(d,s,NULL));free_document(d);
}
static void boundaries(void){
    const char *bad[]={
        "<form method=post><button id=b>Submit</button></form>",
        "<form action='https://other.invalid/'><button id=b>Submit</button></form>",
        "<form action='https://example.org:9898/'><button id=b>Submit</button></form>",
        "<form><input type=password name=key><button id=b>Submit</button></form>",
        "<form><input type=file name=f><button id=b>Submit</button></form>",
        "<form><button id=b disabled>Submit</button></form>",
        "<form><button id=b formmethod=post>Submit</button></form>",
        "<form><button id=b formaction='file:///tmp/test'>Submit</button></form>",
        "<form><input type=checkbox required name=ok><button id=b>Submit</button></form>"};
    for(guint i=0;i<G_N_ELEMENTS(bad);i++){
        Document *d=make(bad[i]);GError *err=NULL;
        g_assert_null(form_target(d,el(d,"b"),&err));g_assert_nonnull(err);g_clear_error(&err);free_document(d);
    }
    Document *d=make(fixture);
    char *v=g_strnfill(8190,'x');field_change(el(d,"q"),v);g_free(v);
    g_assert_null(form_target(d,el(d,"s"),NULL));free_document(d);
}
static void videos(void){
    const char *html="<video id=v><source type='video/ogg' src='bad'><source src='/media/f.webm' type='video/webm; codecs=vp9'></video>";
    Document *d=make(html);g_assert_null(video_target(d,el(d,"v"),NULL));free_document(d);
    const char *loop="http://127.0.0.1:5000/index.html";
    d=parse_document(loop,html,strlen(html));
    char *url=video_target(d,el(d,"v"),NULL);g_assert_cmpstr(url,==,"http://127.0.0.1:5000/media/f.webm");
    g_free(url);free_document(d);
    html="<video id=v src='http://127.0.0.1:5001/media/f.webm'></video>";
    d=parse_document(loop,html,strlen(html));
    g_assert_null(video_target(d,el(d,"v"),NULL));free_document(d);
    g_assert_false(clip_source_allowed("https://example.org"));
    g_assert_true(clip_source_allowed("http://[::1]:8080/"));
}
static void hits(void){
    Document *d=make(fixture);
    cairo_surface_t *s=cairo_image_surface_create(CAIRO_FORMAT_RGB24,800,600);cairo_t *ctx=cairo_create(s);
    render(d,ctx,800,600);
    g_assert_cmpuint(d->controls->len,==,11);
    Node *n=el(d,"s");g_assert_true(field_at(d,n->x+1,n->y+1)==n);
    g_assert_null(field_at(d,-1,-1));
    render(d,ctx,480,600);g_assert_cmpuint(d->controls->len,==,11);
    cairo_destroy(ctx);cairo_surface_destroy(s);free_document(d);
}
int main(int argc,char **argv){
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/controls/get-and-reset",encode);g_test_add_func("/controls/boundaries",boundaries);
    g_test_add_func("/controls/media-sources",videos);g_test_add_func("/controls/hit-test",hits);
    return g_test_run();
}
