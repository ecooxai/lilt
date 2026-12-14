#ifndef LILT_DOM_LIVE_STYLE_H
#define LILT_DOM_LIVE_STYLE_H
/* Synchronous read-through for a small property set, inside the existing
 * opt-in local realm. This never invokes layout, imports a sheet, resolves
 * a network URL, modifies boxes or changes the host's policy. Complex or
 * unavailable rule sets fall back to the host's last paint snapshot. */
#if LILT_FILE_CLASSIC
enum { LIVE_DEPTH=32, LIVE_CHARS=16384, LIVE_RULES=96, LIVE_CACHE=16, LIVE_VALUE=192 };
enum { LC_COLOR,LC_BACKGROUND,LC_VISIBLE,LC_FONT,LC_OPACITY,LC_DISPLAY,LC_VAR };
typedef struct {unsigned rank;char value[LIVE_VALUE];} LiveChoice;
typedef struct {
    Selector tree;
    DeclBlock declarations;
    int chain[LIVE_DEPTH],length,kind;
    LiveChoice winner[LIVE_DEPTH];
    char key[129];
    unsigned rules,chars;
} LiveCascade;
static uint64_t style_committed;
static struct {
    uint64_t epoch;
    unsigned id;
    char key[129],value[LIVE_VALUE];
    int found;
} live_cache[LIVE_CACHE];
static unsigned live_ring;
static int live_color(const char *name,uint32_t *out){
    static const struct {const char *name;uint32_t rgb;} known[]={
        {"black",0},{"silver",0xc0c0c0},{"gray",0x808080},{"white",0xffffff},
        {"maroon",0x800000},{"red",0xff0000},{"purple",0x800080},{"fuchsia",0xff00ff},
        {"green",0x008000},{"lime",0x00ff00},{"olive",0x808000},{"yellow",0xffff00},
        {"navy",0x000080},{"blue",0x0000ff},{"teal",0x008080},{"aqua",0x00ffff},
        {"grey",0x808080},{"orange",0xffa500},{"magenta",0xff00ff},{"cyan",0x00ffff},
        {"gold",0xffd700},{"rebeccapurple",0x663399},{"pink",0xffc0cb},{"brown",0xa52a2a}
    };
    if(!strcasecmp(name,"transparent")){*out=0;return 1;}
    for(unsigned j=0;j<sizeof known/sizeof *known;j++){
        if(!strcasecmp(name,known[j].name)){*out=(known[j].rgb<<8)|255;return 1;}
    }
    return css_function_color(name,out)==1;
}
/* Score matched branches separately, so an unmatched ID in a comma
 * list never raises the winning specificity of a matching class. */
static int live_specificity(const Selector *s,int rule){
    int score=1;
    for(int r=rule;r>=0;r=s->parts[r].left)
        for(int n=s->parts[r].first;n>=0;n=s->atoms[n].next){
            int code=s->atoms[n].code;
            if(code==S_NOT||code==S_IS||code==S_HAS)return -1;
            score+=code==S_ID?65536:code==S_TAG?1:code==S_ANY?0:256;
        }
    return score;
}
static const DeclItem *live_item(const LiveCascade *q){
    const DeclBlock *b=&q->declarations;
    for(unsigned j=b->count;j;j--){
        const DeclItem *r=&b->row[j-1];
        if(!strcmp(r->key,q->key))return r;
        if(q->kind==LC_BACKGROUND&&!strcmp(r->key,"background"))return r;
    }
    return NULL;
}
static int live_choose(LiveChoice *choice,const DeclItem *item,unsigned rank){
    if(item->high)rank|=1u<<28;
    if(rank<choice->rank)return 1;
    if(strlen(item->val)>=sizeof choice->value)return 0;
    choice->rank=rank;strcpy(choice->value,item->val);return 1;
}
static int live_rule(LiveCascade *q,char *head,char *body){
    if(++q->rules>LIVE_RULES||decl_parse(&q->declarations,body))return 0;
    const DeclItem *item=live_item(q);
    if(!item)return 1;
    Selector *t=&q->tree;
    memset(t->atoms,0,(size_t)t->used*sizeof *t->atoms);
    t->used=t->steps=0;t->p=head;
    int first=sel_list(t,0,0,0);
    if(first<0||*t->p)return 0;
    for(int rule=first;rule>=0;rule=t->parts[rule].alternative){
        int score=live_specificity(t,rule);if(score<0)return 0;
        for(int j=0;j<q->length;j++){
            int id=q->chain[j];
            if(shadow_tree_root(id)!=-1)continue;
            if(sel_match(t,rule,id)&&!live_choose(q->winner+j,item,(unsigned)score))return 0;
        }
        if(t->remaining<=0)return 0;
    }
    return 1;
}
/* Ignore delimiters in comments, quoted strings and balanced functions.
 * The supported statement grammar is style rules and nested @media. */
static char *live_boundary(char *p,int closing){
    int quote=0,round=0,depth=0;
    for(;*p;p++){
        if(*p=='\\'&&p[1]){p++;continue;}
        if(quote){if(*p==quote)quote=0;continue;}
        if(*p=='"'||*p=='\''){quote=*p;continue;}
        if(p[0]=='/'&&p[1]=='*'){
            char *end=strstr(p+2,"*/");if(!end)return NULL;
            memset(p,' ',(size_t)(end+2-p));p=end+1;continue;
        }
        if(*p=='('){round++;continue;}
        if(*p==')'){if(!round)return NULL;round--;continue;}
        if(round)continue;
        if(*p=='{'){if(!closing)return p;depth++;}
        else if(*p=='}'){if(!depth)return closing?p:NULL;depth--;}
        else if(!closing&&*p==';')return NULL;
    }
    return !closing&&!quote&&!round?p:NULL;
}
static int live_rules(LiveCascade *q,char *css,int nesting){
    if(nesting>3)return 0;
    while(*css){
        char *open=live_boundary(css,0);if(!open)return 0;
        if(!*open)return !*strip_css(css);
        *open++=0;
        char *close=live_boundary(open,1);if(!close)return 0;
        *close++=0;
        char *head=strip_css(css);
        if(*head=='@'){
            if(strncasecmp(head,"@media",6)||(!mq_space(head[6])&&head[6]!='('))return 0;
            if(mq_evaluate(page.viewport,head+6)&&!live_rules(q,open,nesting+1))return 0;
        }else if(!live_rule(q,head,open))return 0;
        css=close;
    }
    return 1;
}
static int live_sheet(LiveCascade *q,unsigned id){
    JNode *node=page.nodes+id;
    const char *media=attr_value(id,"media"),*type=attr_value(id,"type");
    if(type&&*type&&strcasecmp(type,"text/css"))return 1;
    if(media&&*media&&!mq_evaluate(page.viewport,media))return 1;
    char source[TEXT];int children[NODES],n=ordered_children(id,children);
    size_t used=0;
    if(!n)strcpy(source,node->text);
    else{
        source[0]=0;
        for(int j=0;j<n;j++){
            JNode *textnode=page.nodes+children[j];
            if(strcmp(textnode->name,"#text"))continue;
            size_t bytes=strlen(textnode->text);
            if(bytes>=sizeof source-used)return 0;
            memcpy(source+used,textnode->text,bytes+1);used+=bytes;
        }
    }
    q->chars+=(unsigned)strlen(source);
    return q->chars<=LIVE_CHARS&&live_rules(q,source,0);
}
static int live_cascade(LiveCascade *q,int id){
    for(unsigned i=(unsigned)id;i<page.count;i=shadow_parent(i)){
        if(node_kind(page.nodes[i].name)!=1)continue;
        if(q->length>=LIVE_DEPTH)return 0;
        q->chain[q->length++]=(int)i;
    }
    if(!q->length||!sel_tree(&q->tree,-1))return 0;
    for(int i=0;i<q->tree.count;i++){
        unsigned row=q->tree.order[i];const char *tag=page.nodes[row].name;
        if(!strcmp(tag,"link")){
            const char *rel=attr_value(row,"rel");
            if(rel&&strcasestr(rel,"stylesheet"))return 0;
        }
        if(!strcmp(tag,"style")&&!live_sheet(q,row))return 0;
    }
    for(int j=0;j<q->length;j++){
        const char *raw=attr_value((unsigned)q->chain[j],"style");if(!raw||!*raw)continue;
        if(decl_parse(&q->declarations,raw))return 0;
        const DeclItem *item=live_item(q);
        if(item&&!live_choose(q->winner+j,item,1u<<26))return 0;
    }
    return 1;
}
static int live_result(LiveCascade *q,char *out){
    int inherited=q->kind==LC_COLOR||q->kind==LC_VISIBLE||q->kind==LC_FONT||q->kind==LC_VAR;
    for(int j=0;j<q->length;j++){
        const char *v=q->winner[j].value;
        if(!*v){if(!inherited)return 0;continue;}
        if(!strcasecmp(v,"inherit")||(inherited&&!strcasecmp(v,"unset"))||
            (q->kind==LC_COLOR&&!strcasecmp(v,"currentcolor")))continue;
        if(q->kind==LC_VAR){strcpy(out,v);return 1;}
        if(q->kind==LC_VISIBLE){
            if(strcasecmp(v,"visible")&&strcasecmp(v,"hidden")&&strcasecmp(v,"collapse"))return 0;
        }else if(q->kind==LC_COLOR||q->kind==LC_BACKGROUND){
            uint32_t color;
            if(!live_color(v,&color))return 0;
            css_color_text(out,color);return 1;
        }else if(q->kind==LC_FONT||q->kind==LC_OPACITY){
            MqInput m={v,0,{0}};double x;
            if(!mq_number(&m,&x)||!isfinite(x))return 0;
            if(q->kind==LC_FONT){
                if(x<0||(strcasecmp(m.p,"px")&&(*m.p||x!=0)))return 0;
                snprintf(out,LIVE_VALUE,"%.7gpx",x);return 1;
            }
            if(*m.p=='%'){m.p++;x/=100.;}
            if(*m.p)return 0;
            snprintf(out,LIVE_VALUE,"%.7g",fmin(1.,fmax(0.,x)));return 1;
        }else if(q->kind==LC_DISPLAY){
            static const char *const names[]={"inline","block","inline-block","inline-flex","flex","contents","none","list-item","table","inline-table","flow-root",NULL};
            int n=0;while(names[n]&&strcasecmp(v,names[n]))n++;
            if(!names[n])return 0;
        }
        strcpy(out,v);lower_ascii(out);return 1;
    }
    return 0;
}
static const char *live_style(unsigned id,const char *name){
    if(!page.local_inline||id>=page.count||!connected(id)||!*name)return NULL;
    int custom=!strncmp(name,"--",2);
    if(!custom&&style_generation==style_committed)return NULL;
    char key[129];if(!decl_key(key,name))return NULL;
    int kind=!strcmp(key,"color")?LC_COLOR:!strcmp(key,"background-color")?LC_BACKGROUND:
             !strcmp(key,"visibility")?LC_VISIBLE:!strcmp(key,"font-size")?LC_FONT:
             !strcmp(key,"opacity")?LC_OPACITY:!strcmp(key,"display")?LC_DISPLAY:custom?LC_VAR:-1;
    if(kind<0)return NULL;
    for(unsigned j=0;j<LIVE_CACHE;j++)if(live_cache[j].epoch==style_generation&&
        live_cache[j].id==id&&!strcmp(live_cache[j].key,key))
        return live_cache[j].found?live_cache[j].value:NULL;
    LiveCascade *q=calloc(1,sizeof *q);if(!q)return NULL;
    q->kind=kind;strcpy(q->key,key);
    unsigned i=live_ring++%LIVE_CACHE;
    live_cache[i].id=id;strcpy(live_cache[i].key,key);live_cache[i].epoch=style_generation;
    live_cache[i].found=live_cascade(q,(int)id)&&live_result(q,live_cache[i].value);
    free(q);return live_cache[i].found?live_cache[i].value:NULL;
}
#endif
#endif
