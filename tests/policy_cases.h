#ifndef LILT_POLICY_CASES_H
#define LILT_POLICY_CASES_H
/* Cases run independently at two HTTP and two TLS loopback origins.
 * The server additionally checks the exact resources that were requested. */
static void check_resources(const char *base,SoupSession *session){
    static const struct {
        const char *key;
        int images,sheet,element,style,base,form,media,blob;
    } cases[]={
        {"open",    1,1,1,1,1,1,1,1},
        {"base",    1,1,0,0,1,1,1,0},
        {"deny",    0,0,0,0,0,0,0,0},
        {"allow",   1,1,1,1,1,1,0,1},
        {"hash",    0,0,1,1,1,1,1,0},
        {"changed", 0,0,0,0,1,1,0,0},
        {"meta",    0,0,0,0,0,0,0,0},
        {"multi",   0,0,1,1,1,0,1,0},
        {"first",   0,0,0,1,1,1,1,1},
        {"restrict",0,0,0,0,1,1,0,0},
    };
    for(guint i=0;i<G_N_ELEMENTS(cases);i++){
        const char *key=cases[i].key;
        g_print("resource policy: %s ",key);fflush(stdout);
        g_autofree char *url=g_strconcat(base,"policy-",key,NULL);
        Response *r=request(url,base,8192,session,NULL,NULL);
        g_assert_nonnull(r);g_assert_cmpint(r->status,==,200);
        Document *d=document_from_response(r,NULL);
        free_response(r);
        g_assert_nonnull(d);g_assert_false(d->policy_incomplete);
        resources_with_session(d,NULL,session);
        compute_styles(d,800,600);
        g_assert_cmpint(d->image_count,==,2*cases[i].images);
        g_assert_cmpint(g_str_has_suffix(d->base,"/relative/"),==,cases[i].base);
        g_assert_cmpint(policy_url(d,CSP_MEDIA,"blob:"),==,cases[i].blob);
        Node *badge=NULL,*submit=NULL,*video=NULL,*style=NULL;
        for(guint j=0;j<d->nodes->len;j++){
            Node *n=g_ptr_array_index(d->nodes,j);
            if(!strcmp(attr(n,"id"),"item"))badge=n;
            if(tag(n,"button"))submit=n;
            if(tag(n,"video"))video=n;
            if(tag(n,"style"))style=n;
        }
        g_assert_nonnull(badge);g_assert_nonnull(submit);
        g_assert_nonnull(video);g_assert_nonnull(style);
        g_assert_cmpint(badge->style.margin[3]==19,==,cases[i].sheet);
        g_assert_cmpint(badge->style.height==56,==,cases[i].element);
        g_assert_cmpint(badge->style.width==77,==,cases[i].style);
        g_autofree char *target=form_target(d,submit,NULL);
        g_autofree char *source=video_target(d,video,NULL);
        g_assert_cmpint(target!=NULL,==,cases[i].form);
        g_assert_cmpint(source!=NULL,==,cases[i].media);
        if(!strcmp(key,"hash")||!strcmp(key,"deny")){
            /* A different value after a DOM change cannot reuse a hash. */
            g_hash_table_replace(badge->attr,g_strdup("style"),g_strdup("width:57px"));
            add_sheet(d,style,"#item{height:72px}");
            compute_styles(d,800,600);
            g_assert_false(badge->style.width==57||badge->style.height==72);
        }
        if(!strcmp(key,"open")){
            for(int n=0;n<17;n++)policy_add(d,"default-src *");
            g_assert_false(policy_url(d,CSP_IMAGE,d->url));
            g_assert_false(policy_inline(d,CSP_STYLE_ATTR,badge,"color:green"));
            g_assert_null(form_target(d,submit,NULL));
        }
        free_document(d);
        g_print("ok\n");
    }
}
#endif
