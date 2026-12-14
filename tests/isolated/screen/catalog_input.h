/* Only real GTK actions enter this adapter; no direct DOM or JS injection.
 * A navigation reports a finite role, never a URL, text or form payload.
 * The owner separately checks its own keys, gesture and transition graph. */
static int next_document(Live *s,const char *url,unsigned role){
    if(!url||s->transition||!same_origin(s->doc->url,url)||strcmp(url,s->plan.resource))return 0;
    Record m=rec(s->plan.boot,NEXT_DOC,s->frames,role,0,0,0);
    s->transition=role;
    return !transfer(&m,sizeof m,1);
}
static int catalog_action(Live *s,Record m){
    if(s->transition||s->step||s->asked||s->frames>=MAX_FRAMES)return 0;
    if(s->frames==1){
        if(!valid_input(m,s->plan.boot,s->frames,0)||m.a!=TAP)return 0;
        if(s->plan.boot.c==RESULTS){
            const char *link=link_at(s->doc,m.b,m.c);
            if(!link||!*link)return 0;
            g_autofree char *target=resolve_url(s->doc->base,link);
            return next_document(s,target,STREAM);
        }
        Node *f=field_at(s->doc,m.b,m.c);
        if(!f||field_kind(f)!=FIELD_TEXT||field_disabled(f)||field_readonly(f)||
           *field_value(f)||strcmp(attr(f,"type"),"search")||strcmp(attr(f,"name"),"q"))return 0;
        s->focused=f;
        return display_frame(s,1);
    }
    if(s->plan.boot.c!=CATALOG||!s->focused||!edit_key(m,s->plan.boot,s->frames))return 0;
    if(m.b==13){
        g_autofree char *target=form_target(s->doc,s->focused,NULL);
        return next_document(s,target,RESULTS);
    }
    char next[8];
    size_t used=g_strlcpy(next,field_value(s->focused),sizeof next);
    if(used>=sizeof next)return 0;
    if(m.b==8){
        if(!used)return 0;
        next[used-1]=0;
    }else{
        if(used+1>=sizeof next)return 0;
        next[used]=(char)m.b;next[used+1]=0;
    }
    field_change(s->focused,next);
    return !strcmp(field_value(s->focused),next)&&display_frame(s,1);
}
