#include "src/lilt.h"
#include <string.h>
#include <stdio.h>
static Document *from(const char *s){
    return parse_document("https://example.org/base/document.html",s,strlen(s));
}
static Node *by(Document *d,const char *id){
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!strcmp(attr(n,"id"),id))return n;
    }
    return NULL;
}
static void dom(void){
    Document *d=from("<!doctype html><HTML><head><title>O&#75; &amp; &#x21;</title><script> <b>bad</b></script></head><body><p id=x class=\"a b\" class='d'>One<p id=y>Two</body></HTML>");
    g_assert_cmpstr(d->title,==,"OK & !");
    g_assert_cmpstr(attr(by(d,"x"),"class"),==,"a b");
    g_assert_true(by(d,"x")->next==by(d,"y"));
    g_assert_cmpstr(by(d,"y")->first->text,==,"Two");
    free_document(d);
}
static void implicit_document(void){
    Document *d=from("<title>Sample</title>\n<style>body{margin:0}</style><p id=x>A</p><body class='test'><p id=y>B");
    g_assert_true(d->root->first==d->html&&d->root->last==d->html);
    g_assert_true(tag(d->html->first,"head")&&d->html->last==d->body);
    g_assert_true(tag(d->html->first->first,"title"));
    g_assert_true(by(d,"x")->parent==d->body&&by(d,"y")->parent==d->body);
    g_assert_cmpstr(attr(d->body,"class"),==,"test");
    free_document(d);
    d=from("Plain text");g_assert_cmpstr(d->body->first->text,==,"Plain text");free_document(d);
}
static void href(void){
    char *u=navigation_url("https://a.example/a/b","../c?q=a%26b&b=3#f");
    g_assert_cmpstr(u,==,"https://a.example/c?q=a%26b&b=3#f");g_free(u);
    g_assert_null(navigation_url("https://a.example/","file:///private"));
    g_assert_null(navigation_url("https://a.example/","javascript:alert(1)"));
    g_assert_null(navigation_url(NULL,"ftp://example.org/"));
    g_assert_null(navigation_url(NULL,"https://example.org@localhost/"));
    u=navigation_url(NULL,"example.org");g_assert_cmpstr(u,==,"https://example.org/");g_free(u);
    static const struct {const char *base,*url,*expected;} examples[]={
        {NULL,"HTTPS://ExAmPle.ORG:443?x","https://example.org/?x"},
        {NULL,"http://host:80#abc","http://host/#abc"},
        {NULL,"http://[0:0:0:0:0:0:0:0]:80","http://[::]/"},
        {NULL,"https://[1:0:0:2:0:0:3:4]:444","https://[1::2:0:0:3:4]:444/"},
        {NULL,"http://[::ffff:192.0.2.1]","http://[::ffff:c000:201]/"},
        {NULL,"https://T.example/A%41bc%7a%2Ehtml?q=%2B%252F#%25","https://t.example/A%41bc%7a%2Ehtml?q=%2B%252F#%25"},
        {"https://example.org/%41/%42?q=%2e","?%43#part","https://example.org/%41/%42?%43#part"},
        {"https://example.org/a/b/","%2e%2e/c/.%2E/d?%2e%2e","https://example.org/a/d?%2e%2e"},
        {"http://example.org/A/","//WWW.Example.org:80/%7e","http://www.example.org/%7e"},
        {"http://example.org/a","a%2Fb","http://example.org/a%2Fb"},
        {"http://example.org/a","%2e%2e%2e","http://example.org/%2e%2e%2e"},
        {NULL,"file:///tmp/item.html","file:///tmp/item.html"},
    };
    for(guint i=0;i<G_N_ELEMENTS(examples);i++){
        u=resolve_url(examples[i].base,examples[i].url);
        g_assert_cmpstr(u,==,examples[i].expected);g_free(u);
    }
}
static void css(void){
    Document *d=from("<style>body {margin:0} body > .note[data-type='a']{color:green!important} #x{color:red} div + p{padding:2px 4px 6px 8px;width:50%;width:-3px;}</style><body><div></div><p id=x class='important note' data-type=a style='color:blue'>A");
    compute_styles(d,600,420);
    Node *n=by(d,"x");
    g_assert_cmpfloat(n->style.color.green,>,.49);g_assert_cmpfloat(n->style.color.blue,==,0);
    g_assert_cmpfloat(n->style.padding[3],==,8);g_assert_cmpfloat(n->style.width,==,300);
    free_document(d);
}
static cairo_surface_t *paint(Document *d){
    cairo_surface_t *s=cairo_image_surface_create(CAIRO_FORMAT_RGB24,600,420);
    cairo_t *cr=cairo_create(s);render(d,cr,600,420);cairo_destroy(cr);cairo_surface_flush(s);return s;
}
static guint px(cairo_surface_t *s,int x,int y){
    unsigned char *row=cairo_image_surface_get_data(s)+y*cairo_image_surface_get_stride(s);
    return ((guint32 *)row)[x]&0xffffff;
}
static void layout(void){
    Document *d=from("<body style='margin:0;background:white'><div style='position:relative;margin:10px;background:blue;height:40px'><div style='position:absolute;left:4px;top:3px;background:red;padding:3px'><div style='background:lime;width:20px;height:10px'></div></div></div>");
    cairo_surface_t *s=paint(d);
    g_assert_cmpuint(px(s,1,1),==,0xffffff);
    g_assert_cmpuint(px(s,12,12),==,0xff);
    g_assert_cmpuint(px(s,14,13),==,0xff0000);
    g_assert_cmpuint(px(s,17,16),==,0xff00);
    g_assert_cmpuint(px(s,40,20),==,0xff);
    cairo_surface_destroy(s);free_document(d);
}
static void css_generated(void){
    Document *d=from("<style>html{--prefix:'Ke';--fg:green}div{color:var(--fg)}div::before{content:var(--prefix) 'y'}div::after{content:' = ' attr(data-value)}div::first-letter{color:blue}</style>"
                     "<div id='host' data-value='One'> binding</div><div id='b'></div>");
    Node *n=by(d,"host");
    cairo_surface_t *s=paint(d);cairo_surface_destroy(s);
    g_assert_true(n->pseudo[0]&&n->pseudo[0]->first&&n->pseudo[1]&&n->pseudo[1]->first);
    g_assert_cmpstr(n->pseudo[0]->first->text,==,"Key");
    g_assert_cmpstr(n->pseudo[1]->first->text,==," = One");
    g_assert_cmpfloat(n->style.color.green,>,.49);
    g_assert_true(n->first_used&&n->pseudo[2]->style.color.blue==1);
    g_assert_cmpstr(n->first->text,==," binding");
    g_hash_table_replace(n->attr,g_strdup("data-value"),g_strdup("Two"));
    s=paint(d);cairo_surface_destroy(s);
    g_assert_cmpstr(n->pseudo[1]->first->text,==," = Two");
    free_document(d);
    d=from("<style>body::before{--loop:var(--loop);content:var(--loop)}body::after{content:var(--unknown,'fallback')}</style>");
    s=paint(d);cairo_surface_destroy(s);
    g_assert_cmpint(d->body->pseudo[0]->style.display,==,HIDDEN);
    g_assert_cmpstr(d->body->pseudo[1]->first->text,==,"fallback");free_document(d);
}
static void text_render(void){
    const char *pairs[][2]={
        {"<style>p::first-letter{color:navy;font-size:24px}</style><p>“D”ay", "<p><span style='color:navy;font-size:24px'>“D”</span>ay"},
        {"<div style='text-transform:capitalize'>one small step.</div>","<div>One Small Step.</div>"},
        {"<div style='text-transform:uppercase'>ß and i</div>","<div>SS AND I</div>"},
        {"<style>p{color:red}p::first-line{color:blue}</style><p>Hello", "<p style='color:blue'>Hello"},
        {"<style>[12bad],p{color:red}</style><p>Text", "<p>Text"}
    };
    for(guint i=0;i<G_N_ELEMENTS(pairs);i++){
        Document *a=from(pairs[i][0]),*b=from(pairs[i][1]);
        cairo_surface_t *sa=paint(a),*sb=paint(b);
        size_t bytes=(size_t)cairo_image_surface_get_stride(sa)*cairo_image_surface_get_height(sa);
        g_assert_cmpmem(cairo_image_surface_get_data(sa),bytes,cairo_image_surface_get_data(sb),bytes);
        cairo_surface_destroy(sa);cairo_surface_destroy(sb);free_document(a);free_document(b);
    }
}
static void navigation(void){
    char *target=address_target("? C++ / café");
    g_assert_cmpstr(target,==,"https://www.google.com/search?q=C%2B%2B%20%2F%20caf%C3%A9");g_free(target);
    g_assert_null(address_target("? "));
    g_assert_null(address_target("private path not a URL"));
    Document *d=from("<template><meta http-equiv=refresh content='0;/wrong'></template>"
        "<noscript><meta http-equiv='Refresh' content=\"0; URL='../search?x=a&amp;b=c'\"></noscript>");
    guint wait=10;
    target=document_refresh(d,NULL,&wait);
    g_assert_cmpuint(wait,==,0);g_assert_cmpstr(target,==,"https://example.org/search?x=a&b=c");g_free(target);
    target=document_refresh(d," 2.75 ; URL = /instead",&wait);g_assert_cmpuint(wait,==,2);
    g_assert_cmpstr(target,==,"https://example.org/instead");g_free(target);free_document(d);
    d=from("<title>Page</title>");
    const char *deny[]={"-1; /other","0;https://example.net/","0;http://example.org/plain","0, javascript:alert(1)",
                         "0 ; URL=file:///tmp/sample","0","4;","0;document.html","36500;URL=slow"};
    for(guint i=0;i<G_N_ELEMENTS(deny);i++)g_assert_null(document_refresh(d,deny[i],&wait));
    free_document(d);
}
static void find_page(void){
    Document *d=from("<p>CAFÉ [a.b] cafe</p><p style='display:none'>café</p>"
                     "<div style='height:520px'></div><p>café</p>");
    find_start(d,"café");cairo_surface_t *s=paint(d);cairo_surface_destroy(s);
    g_assert_cmpuint(d->find_y->len,==,2);
    g_assert_cmpfloat(g_array_index(d->find_y,double,1),>,500);
    find_start(d,"[a.b]");s=paint(d);cairo_surface_destroy(s);
    g_assert_cmpuint(d->find_y->len,==,1);
    find_start(d,"");g_assert_null(d->find_pattern);free_document(d);
    GString *text=g_string_new("<div>");
    for(int i=0;i<700;i++)g_string_append(text,"x ");
    d=from(text->str);g_string_free(text,TRUE);find_start(d,"x");
    s=paint(d);cairo_surface_destroy(s);g_assert_cmpuint(d->find_y->len,==,LILT_MATCH_LIMIT);
    free_document(d);
}
static void colors(void){
    GdkRGBA c;
    struct vector {const char *input; double r,g,b,a;} cases[]={
        {"#2f68",2./15,1,.4,8./15},{"rgba( 0%, 100% ,0% ,1 )",0,1,0,1},
        {"rgb(120% -3% 25% / 20%)",1,0,.25,.2},{"hsl(.5turn 100% 50% / 42%)",0,1,1,.42},
        {"hwb(0 30% 20%)",.8,.3,.3,1},{"color(display-p3 1 0 0)",1,0,0,1},
        {"lch(100% 0 270)",1,1,1,1},{"lab(0% 0 0)",0,0,0,1},
        {"oklch(50% 0.2 0)",.70492,.02351,.37073,1},
        {"color(srgb-linear .214041 .214041 .214041)",.5,.5,.5,1},
        {"color-mix(in srgb, red, blue 25%)",.75,0,.25,1},
        {"color-mix(in srgb, 40% red, transparent 10%)",1,0,0,.4},
        {"contrast-color(#ffff00)",0,0,0,1},{"contrast-color(#000020)",1,1,1,1},
        {"light-dark(red, blue)",1,0,0,1}
    };
    for(guint i=0;i<G_N_ELEMENTS(cases);i++){
        struct vector *t=&cases[i];
        g_test_message("%s",t->input);
        g_assert_true(css_color(t->input,NULL,&c));
        g_assert_cmpfloat_with_epsilon(c.red,t->r,.00015);
        g_assert_cmpfloat_with_epsilon(c.green,t->g,.00015);
        g_assert_cmpfloat_with_epsilon(c.blue,t->b,.00015);
        g_assert_cmpfloat_with_epsilon(c.alpha,t->a,.00015);
    }
    const char *bad[]={"hsla(0 30%)","rgb(0 1)","#22222","color(fake 1 0 1)",
       "hsl(20%,100%,100%)","color-mix(in srgb,red 0%,blue 0%)","rgb(0, 1, 3 / 4)","rgb(1e999 0 0)"};
    for(guint i=0;i<G_N_ELEMENTS(bad);i++)g_assert_false(css_color(bad[i],NULL,&c));
    Document *d=from("<style>body{margin:0} #a{width:20px;height:20px;background:currentcolor;opacity:40%}"
      "#a{color:var(--fg);--fg:blue}#b{height:10px;background:blue}</style><div id=a><article id=b></article></div>");
    cairo_surface_t *s=paint(d);
    g_assert_cmpuint(px(s,5,5),==,0x9999ff);
    g_assert_cmpuint(px(s,5,15),==,0x9999ff);
    cairo_surface_destroy(s);free_document(d);
}
static void media_layers(void){
    Document *d=from("<style>@layer base, hue; @layer hue{div{color:green;background:blue!important}}"
        "@layer base{#sample{color:red;background:green!important}}"
        "@media screen and (min-width:500px){#sample{height:52px}}"
        "@media print{#sample{color:red}}</style>"
        "<style media='print'>div{color:red}</style><div id=sample></div>");
    Node *n=by(d,"sample");
    compute_styles(d,600,420);
    g_assert_cmpfloat(n->style.color.green,>,.49);
    g_assert_cmpfloat(n->style.bg.green,>,.49);
    g_assert_cmpfloat(n->style.height,==,52);
    compute_styles(d,320,600);g_assert_cmpfloat(n->style.height,==,-1);free_document(d);
    d=from("<style>div{height:0;width:0;margin-left:30px;outline:10px solid red;overflow:clip}</style>"
           "<p style='height:50px'></p><div><article id='x'></article></div>");
    cairo_surface_t *s=paint(d);Node *a=by(d,"x")->parent;
    g_assert_cmpuint(px(s,a->x-1,a->y-1),==,0xff0000);
    cairo_surface_destroy(s);
    add_css(d,"article {margin-top:-140px}");
    s=paint(d);g_assert_cmpfloat(a->y,<,0);cairo_surface_destroy(s);free_document(d);
}
static void links(void){
    Document *d=from("<body><a href='/page'>First <b>link</b></a><p>Next</p></body>");
    cairo_surface_t *s=paint(d);
    g_assert_cmpuint(d->links->len,>,0);
    Link l=g_array_index(d->links,Link,0);
    g_assert_cmpstr(link_at(d,l.x+l.w*.5,l.y+l.h*.5),==,"/page");
    g_assert_null(link_at(d,555,410));cairo_surface_destroy(s);free_document(d);
}
static void table_grid(void){
    Document *d=from("<style>table{border-spacing:4px 3px;width:130px}td{height:15px;padding:0}"
                     "#a{width:34px;background:green}#d{height:31px}</style>"
                     "<table id=t><tbody><tr><td id=a></td><td id=b></td></tr>"
                     "<tr><td id=c></td><td id=d></td></tr>"
                     "<tr><td id=e colspan=2></td></tr></tbody></table>");
    cairo_surface_t *p=paint(d);
    Node *a=by(d,"a"),*b=by(d,"b"),*c=by(d,"c"),*last=by(d,"d");
    g_assert_cmpfloat(a->x,==,c->x);g_assert_cmpfloat(a->w,==,34);
    g_assert_cmpfloat(b->x,==,last->x);g_assert_cmpfloat(b->x,==,a->x+38);
    g_assert_cmpfloat(c->h,==,last->h);g_assert_cmpfloat(c->h,==,31);
    g_assert_cmpfloat(c->y,==,a->y+18);
    g_assert_cmpfloat(by(d,"e")->w,==,130);
    g_assert_cmpuint(px(p,a->x+2,a->y+2),==,0x008000);
    cairo_surface_destroy(p);free_document(d);
    d=from("<style>#grid{display:table}#col{display:table-column;min-width:92px}"
           "#row{display:table-row}.cell{display:table-cell;height:25px}"
           "#first{background:black}#second{width:80px}</style>"
           "<div id=grid><div id=col></div><div id=row><div class=cell id=first></div><div class=cell id=second></div></div></div>");
    p=paint(d);
    g_assert_cmpfloat(by(d,"first")->w,==,92);
    g_assert_cmpfloat(by(d,"second")->x,==,by(d,"first")->x+92);
    g_assert_cmpfloat(by(d,"grid")->w,==,172);
    g_assert_cmpfloat(by(d,"grid")->h,==,25);
    cairo_surface_destroy(p);free_document(d);
}
static void display_contents(void){
    Document *d=from("<style>button{display:contents;position:fixed;padding:30px;background:red}</style>"
                     "<div>Start<button id=x>Next</button>End</div>");
    cairo_surface_t *s=paint(d);Node *e=by(d,"x");
    g_assert_true(e->style.contents);g_assert_cmpuint(d->controls->len,==,0);
    g_assert_cmpfloat(e->style.bg.alpha,==,0);g_assert_cmpint(e->style.position,==,STATIC_BOX);
    cairo_surface_destroy(s);free_document(d);
}
static void font_and_axes(void){
    Document *d=from("<style>#a{font:italic small-caps bold 18px/1.5 sans-serif;font-kerning:none}"
          "#b{display:inline-block;height:25px;background:blue}"
          "#v{writing-mode:vertical-rl;height:35px;width:50px}"
          "#v span{display:inline-block;inline-size:35px;block-size:25px;background:green}</style>"
          "<div id=a>Letters<div id=b>Sample</div></div>"
          "<div id=v><span id=i></span><span id=j></span></div>");
    cairo_surface_t *p=paint(d);Style *t=&by(d,"a")->style;
    g_assert_true(t->bold&&t->italic&&t->smallcaps&&t->kerning_off);
    g_assert_cmpfloat(t->font,==,18);g_assert_cmpfloat(t->line,==,27);
    g_assert_cmpstr(t->family,==,"sans");
    g_assert_true(by(d,"b")->style.kerning_off);
    Node *a=by(d,"i"),*b=by(d,"j");
    g_assert_cmpfloat(a->w,==,25);g_assert_cmpfloat(a->h,==,35);
    g_assert_cmpfloat(a->x,==,b->x+25);
    g_assert_cmpfloat(a->y,==,b->y);
    cairo_surface_destroy(p);free_document(d);
}
static void xml_and_intrinsic(void){
    const char *markup="<html><head><style>body &gt; div{float:left;font-size:12px;text-indent:3em}"
        "<![CDATA[body>div>span{display:inline-block;width:2em;height:10px}]]></style></head>"
        "<body><div id='p'><span id='x'></span></div></body></html>";
    Response r={.url="https://example.test/title.xhtml",.mime="application/xhtml+xml",
                .body=g_bytes_new_static(markup,strlen(markup)),.status=200};
    Document *d=document_from_response(&r,NULL);g_bytes_unref(r.body);
    cairo_surface_t *s=paint(d);Node *p=by(d,"p"),*x=by(d,"x");
    g_assert_true(p->style.floated);g_assert_cmpfloat(p->w,==,60);
    g_assert_cmpfloat(x->w,==,24);g_assert_cmpfloat(x->x-p->x,==,36);
    cairo_surface_destroy(s);free_document(d);
    d=from("<table style='text-transform:capitalize'><tr><td id=left>filler text</td>"
           "<td id=right>Filler Text</td></tr></table><div style='line-height:0' id=z>Sample</div>");
    s=paint(d);g_assert_cmpfloat(by(d,"left")->w,==,by(d,"right")->w);
    g_assert_cmpfloat(by(d,"z")->h,==,0);
    cairo_surface_destroy(s);free_document(d);
}
static void flex_layout_boxes(void){
    Document *d=from("<style>body{margin:0}#f{display:flex;width:300px;height:80px;align-items:center;gap:12px}"
                     "#a{flex:1 1 0;height:20px}#b{flex:2 1 0;height:40px}#c{width:60px;height:10px;order:-1}"
                     "#g{display:flex;gap:8px;width:140px;flex-flow:row wrap}#g div{flex:none;width:56px;height:24px}"
                     "#z{display:contents}</style>"
                     "<div id=f><div id=a>A</div><div id=b>B</div><div id=c>C</div></div>"
                     "<div id=g><div id=one></div><span id=z><div id=two></div><div id=three></div></span></div>");
    cairo_surface_t *s=paint(d);Node *a=by(d,"a"),*b=by(d,"b"),*c=by(d,"c");
    g_assert_cmpfloat(c->x,==,0);g_assert_cmpfloat(c->y,==,35);
    g_assert_cmpfloat(a->w,==,72);g_assert_cmpfloat(a->x,==,72);g_assert_cmpfloat(a->y,==,30);
    g_assert_cmpfloat(b->w,==,144);g_assert_cmpfloat(b->x,==,156);g_assert_cmpfloat(b->y,==,20);
    g_assert_cmpfloat(by(d,"one")->y,==,80);g_assert_cmpfloat(by(d,"two")->x,==,64);
    g_assert_cmpfloat(by(d,"three")->x,==,0);g_assert_cmpfloat(by(d,"three")->y,==,112);
    g_assert_cmpfloat(by(d,"g")->h,==,56);
    cairo_surface_destroy(s);free_document(d);
    d=from("<style>body{margin:0}#f{display:flex;width:150px;height:200px;flex-direction:column-reverse;align-items:center;"
           "justify-content:space-between}#f div{width:100px;height:40px;background:green}"
           "#links{display:flex;width:250px;justify-content:flex-end}a{width:100px}</style>"
           "<div id=f><div id=a></div><div id=b></div></div><div id=links><a id=c href='/go'>hello</a></div>");
    s=paint(d);a=by(d,"a");b=by(d,"b");c=by(d,"c");
    g_assert_cmpfloat(a->x,==,25);g_assert_cmpfloat(a->y,==,160);
    g_assert_cmpfloat(b->x,==,25);g_assert_cmpfloat(b->y,==,0);
    g_assert_cmpuint(px(s,32,174),==,0x008000);g_assert_cmpuint(px(s,32,60),==,0xffffff);
    g_assert_cmpfloat(c->x,==,150);g_assert_cmpstr(link_at(d,153,206),==,"/go");
    cairo_surface_destroy(s);free_document(d);
    d=from("<style>#f{display:flex;width:140px;height:50px}#f div{width:100px}#a{min-width:90px}</style>"
           "<div id=f><div id=a></div><div id=b></div></div>");
    s=paint(d);a=by(d,"a");b=by(d,"b");
    g_assert_cmpfloat(a->w,==,90);g_assert_cmpfloat(b->w,==,50);
    g_assert_cmpfloat(a->h,==,50);g_assert_cmpfloat(b->h,==,50);
    cairo_surface_destroy(s);free_document(d);
}
static void flex_constraints(void){
    Document *d=from("<style>#f{display:flex;width:160px}span{flex:1;height:15px}"
        "#f span:nth-child(2n + 1){background:red}"
        "#f span:nth-last-child(2){background:green}"
        "#f span:nth-of-type(3){background:blue}"
        "#f span:nth-last-of-type(1){height:21px}</style>"
        "<div id=f>  <span id=a></span> <span id=b></span> <span id=c></span></div>");
    cairo_surface_t *s=paint(d);
    g_assert_true(by(d,"a")->style.bg.red==1&&by(d,"b")->style.bg.green>0&&by(d,"c")->style.bg.blue==1);
    g_assert_cmpfloat(by(d,"c")->h,==,21);cairo_surface_destroy(s);free_document(d);
    d=from("<style>#f{display:flex;flex-direction:column-reverse;height:60px;justify-content:safe flex-start}"
        "#a{flex:none;width:70px;height:75px}#g{display:flex;width:50px}#b{display:table;flex:1;min-width:0}</style>"
        "<div id=f><div id=a></div></div><div id=g><div id=b><div style='width:90px;height:20px'></div></div></div>");
    s=paint(d);g_assert_cmpfloat(by(d,"a")->y,==,by(d,"f")->y);g_assert_cmpfloat(by(d,"b")->w,==,90);
    cairo_surface_destroy(s);free_document(d);
    d=from("<style>#f{display:flex;width:400px}#f>div{display:table;width:350px;height:32px;flex:0 0 80px}"
           "#b div{display:table-cell;width:100px}</style>"
           "<div id=f><div id=a></div><div id=b><div></div></div></div>");
    s=paint(d);g_assert_cmpfloat(by(d,"a")->w,==,80);g_assert_cmpfloat(by(d,"b")->w,==,100);
    cairo_surface_destroy(s);free_document(d);
    d=from("<style>#f,#g{display:flex;flex-direction:column}#g{height:400px;flex-wrap:wrap;flex:1 0 0}"
           "#g div{flex:1 0 0}section{height:32px}</style>"
           "<div id=f><div id=g><div><section></section></div><div><section></section></div></div></div>");
    s=paint(d);g_assert_cmpfloat(by(d,"g")->h,==,64);g_assert_cmpfloat(by(d,"f")->h,==,64);
    cairo_surface_destroy(s);free_document(d);
}
static void site_policy(void){
    LiltOrigin first,second,local,another,opaque={0};
    origin_init(&first,"HTTPS://ExAmPlE.org:443/test?query#hash");
    origin_init(&second,"https://example.org/path");
    g_assert_cmpstr(origin_string(&first),==,"https://example.org");
    g_assert_true(origin_same(&first,&second));
    g_assert_true(first.document_id!=second.document_id);
    g_assert_false(origin_allows(&first,"http://example.org/"));
    g_assert_false(origin_allows(&first,"https://example.org:444/"));
    g_assert_false(origin_allows(&first,"https://example.org./"));
    g_assert_false(origin_allows(&first,"https://user@example.org/"));
    g_assert_true(same_origin("https://[0:0:0:0:0:0:0:1]:443/a","https://[::1]/b"));
    g_assert_true(same_origin("https://bücher.example/","https://xn--bcher-kva.example/"));
    g_assert_false(same_origin("https://example.org","https://example.org.example/"));
    g_assert_false(same_origin("file:///tmp/a","file:///tmp/a"));
    origin_init(&local,"file:///tmp/a");origin_init(&another,"file:///tmp/a");
    g_assert_false(origin_same(&local,&another));
    g_assert_true(origin_same(&local,&local));
    g_assert_false(origin_same(&opaque,&opaque));
    g_assert_cmpstr(origin_string(&local),==,"null");
    g_assert_false(origin_allows(&local,"file:///tmp/a"));
    Document *d=from("<base href='https://offsite.example/'><p>ok");
    g_assert_true(d->origin.document_id!=another.document_id);
    g_assert_cmpstr(d->base,==,"https://offsite.example/");
    g_assert_false(origin_allows(&d->origin,d->base));free_document(d);
}
static void limits(void){
    GString *s=g_string_new(NULL);
    for(int i=0;i<1500;i++)g_string_append(s,"<div>");
    Document *d=from(s->str);g_assert_true(d->truncated);
    /* The implicit head is a sibling of body, not part of this nesting path. */
    Node *last=g_ptr_array_index(d->nodes,d->nodes->len-1);
    unsigned path=0;
    for(Node *v=last;v;v=v->parent)path++;
    g_assert_cmpint(path,<=,LILT_MAX_DEPTH+1);
    g_assert_cmpint(d->nodes->len,<=,LILT_MAX_DEPTH+2);free_document(d);g_string_free(s,TRUE);
    GError *err=NULL;Response *r=fetch("file:///definitely-not-a-real-lilt-input-0876",NULL,&err);
    g_assert_null(r);g_assert_nonnull(err);g_clear_error(&err);
}
static void malformed(void){
    const char *vectors[]={"","<","<!--","<a href='abc","<head><title>test","<script><</s","<body><a href= /><body>","<style>div{background:rgba(0,0,0,1)","<div id='x'>\xf0\xff","<style>div[{}div[='x']{}</style><div>ok", "<body>&#xD800;&#99999999999999;&#0;</body>"};
    for(size_t i=0;i<G_N_ELEMENTS(vectors);i++){
        Document *d=from(vectors[i]);cairo_surface_t *s=paint(d);
        g_assert_cmpint(cairo_surface_status(s),==,CAIRO_STATUS_SUCCESS);
        cairo_surface_destroy(s);free_document(d);
    }
}
static void many(void){
    GRand *r=g_rand_new_with_seed(11);
    const char *tokens[]={"<div>","<a","<script>","<style>","</style>","<p id='a'>","<li class=red>","}","{",":root", "x{color:red}", "/*","</","<!--","---",">","x","!","\xf0&","\r\n","'","<br/>","/bad"};
    for(int i=0;i<1200;i++){
        GString *s=g_string_new("<body>");
        for(int j=0;j<42;j++)g_string_append(s,tokens[g_rand_int_range(r,0,G_N_ELEMENTS(tokens))]);
        Document *d=from(s->str);compute_styles(d,800,600);free_document(d);g_string_free(s,TRUE);
    }
    g_rand_free(r);
}
int main(int argc,char **argv){
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/lilt/dom",dom);g_test_add_func("/lilt/url",href);g_test_add_func("/lilt/css",css);
    g_test_add_func("/lilt/navigate",navigation);
    g_test_add_func("/lilt/find",find_page);
    g_test_add_func("/lilt/color",colors);
    g_test_add_func("/lilt/layers",media_layers);
    g_test_add_func("/lilt/text-render",text_render);
    g_test_add_func("/lilt/generated-content",css_generated);
    g_test_add_func("/lilt/implicit-document",implicit_document);
    g_test_add_func("/lilt/layout",layout);g_test_add_func("/lilt/links",links);
    g_test_add_func("/lilt/table-grid",table_grid);g_test_add_func("/lilt/display-contents",display_contents);
    g_test_add_func("/lilt/font-and-axes",font_and_axes);
    g_test_add_func("/lilt/xml-and-intrinsic",xml_and_intrinsic);
    g_test_add_func("/lilt/site-policy",site_policy);
    g_test_add_func("/lilt/flex",flex_layout_boxes);
    g_test_add_func("/lilt/flex-constraints",flex_constraints);
    g_test_add_func("/lilt/limits",limits);g_test_add_func("/lilt/malformed",malformed);
    g_test_add_func("/lilt/deterministic-inputs",many);
    return g_test_run();
}
