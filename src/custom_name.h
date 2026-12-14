#ifndef LILT_CUSTOM_NAME_H
#define LILT_CUSTOM_NAME_H
/* Autonomous names may be rendered as ordinary containers. Reject all native
 * names, grammar delimiters and reserved foreign names, including non-ASCII
 * code points outside PotentialCustomElementName. Shared with frame validation. */
static inline int custom_name(const char *name){
    static const char *const reserved[]={"annotation-xml","color-profile","font-face","font-face-src",
        "font-face-uri","font-face-format","font-face-name","missing-glyph",NULL};
    if(!name||*name<'a'||*name>'z'||!strchr(name,'-'))return 0;
    for(int i=0;reserved[i];i++)if(!strcmp(name,reserved[i]))return 0;
    const unsigned char *p=(const unsigned char *)name+1;
    while(*p){
        unsigned x=*p++;
        if((x>='a'&&x<='z')||(x>='0'&&x<='9')||x=='-'||x=='_'||x=='.')continue;
        if(x<0xc2||x>=0xf5)return 0;
        unsigned count=x<0xe0?1:x<0xf0?2:3;
        x&=count==1?31:count==2?15:7;
        for(unsigned j=0;j<count;j++){if((*p&0xc0)!=0x80)return 0;x=(x<<6)|(*p++&63);}
        if((count==2&&x<0x800)||(count==3&&x<0x10000))return 0;
        if(!(x==0xb7||(x>=0xc0&&x<=0xd6)||(x>=0xd8&&x<=0xf6)||(x>=0xf8&&x<=0x37d)||
          (x>=0x37f&&x<=0x1fff)||(x>=0x200c&&x<=0x200d)||(x>=0x203f&&x<=0x2040)||
          (x>=0x2070&&x<=0x218f)||(x>=0x2c00&&x<=0x2fef)||(x>=0x3001&&x<=0xd7ff)||
          (x>=0xf900&&x<=0xfdcf)||(x>=0xfdf0&&x<=0xfffd)||(x>=0x10000&&x<=0xeffff)))return 0;
    }
    return 1;
}
/* Shared by initial text packing and the isolated tree implementation. */
static inline int shadow_host_tag(const char *tag){
    static const char *const hosts[]={"article","aside","blockquote","body","div","footer",
        "h1","h2","h3","h4","h5","h6","header","main","nav","p","section","span"};
    for(size_t i=0;i<sizeof hosts/sizeof *hosts;i++)if(!strcmp(tag,hosts[i]))return 1;
    return custom_name(tag);
}
#endif
