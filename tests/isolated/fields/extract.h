static int header_copy(Envelope *e,unsigned char *buf,const char *value,uint32_t *extent,size_t limit){
    size_t n=strlen(value);
    if(!plain(value)||n>limit||n>CAP-e->total)return 0;
    memcpy(buf+e->total,value,n);*extent=(uint32_t)n;e->total+=*extent;
    return 1;
}
static int message(Envelope *e,unsigned char *buf,SoupMessageHeaders *res,size_t *declared){
    const char *ct=NULL,*cl=NULL,*te=NULL,*key,*value;
    SoupMessageHeadersIter iter;
    soup_message_headers_iter_init(&iter,res);
    while(soup_message_headers_iter_next(&iter,&key,&value)){
        if(!g_ascii_strcasecmp(key,"Content-Type")){if(ct)return 0;ct=value;}
        else if(!g_ascii_strcasecmp(key,"Content-Length")){if(cl)return 0;cl=value;}
        else if(!g_ascii_strcasecmp(key,"Transfer-Encoding")){if(te)return 0;te=value;}
        else if(!g_ascii_strcasecmp(key,"Content-Encoding")||!g_ascii_strcasecmp(key,"Content-Range")||
                !g_ascii_strcasecmp(key,"Refresh")||!g_ascii_strcasecmp(key,"Trailer")||
                !g_ascii_strcasecmp(key,"Location"))return 0;
    }
#ifdef LILT_PRIVATE_BOOT_ASSET
    if(!ct||strcmp(ct,"text/javascript; charset=utf-8")||
       soup_message_headers_get_one(res,"Content-Security-Policy"))return 0;
#else
    if(!exact_type(ct))return 0;
#endif
    if(!frame_type(e->http,cl,te,declared)||
       !header_copy(e,buf,ct,&e->ct,128)||
       (cl&&!header_copy(e,buf,cl,&e->cl,7))||(te&&!header_copy(e,buf,te,&e->te,7)))return 0;
#ifndef LILT_PRIVATE_BOOT_ASSET
    Response r={0};enforced_fields(&r,res);
    g_auto(GStrv) fields=response_policy_fields(&r);
    g_free(r.csp);
    if(!fields||!r.csp_count||r.csp_dropped||g_strv_length(fields)!=r.csp_count)return 0;
    e->count=r.csp_count;
    for(unsigned i=0;i<e->count;i++)
        if(!header_copy(e,buf,fields[i],e->length+i,FIELD_BYTES))return 0;
#endif
    return e->total+DIGEST<CAP&&*declared<=CAP-e->total-DIGEST;
}
