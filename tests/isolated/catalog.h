#ifndef LILT_ENTRY_CATALOG_H
#define LILT_ENTRY_CATALOG_H
/* The response sequence is supplied separately from its exact original
 * document. No code has run in the discovery process. Every source needs
 * an independently eligible node, exact canonical HTTPS address, status,
 * MIME, UTF-8 body and any declared integrity evidence again at replay. */
typedef struct {
    const guint8 *next;
    gsize left;
    guint remaining;
} Catalog;
static int accept_source(Document *d,Node *n,const char *url,Catalog *c){
    guint32 x[6];
    if(!c->remaining||c->left<sizeof x)return 0;
    memcpy(x,c->next,sizeof x);
    if(x[0]!=200||x[1]||!x[2]||x[2]>512||!x[3]||x[3]>128||x[4]>16384||
       x[5]<1||x[5]>8u*1024*1024||sizeof x+x[2]+x[3]+x[4]+x[5]>c->left)return 0;
    const guint8 *data=c->next+sizeof x;
    if(x[2]!=strlen(url)||memcmp(data,url,x[2]))return 0;
    data+=x[2];
    if(!g_utf8_validate((const char *)data,x[3],NULL)||
       !g_utf8_validate((const char *)data+x[3],x[4],NULL))return 0;
    g_autofree char *mime=g_strndup((const char *)data,x[3]);
    data+=x[3]+x[4];
    g_autoptr(GBytes) body=g_bytes_new_static(data,x[5]);
    Response r={.status=200,.url=(char *)url,.mime=mime,.body=body};
    if(!classic_source(d,n,&r,PROGRAM))return 0;
    c->left-=(gsize)(data+x[5]-c->next);
    c->next=data+x[5];c->remaining--;
    return 1;
}
#endif
