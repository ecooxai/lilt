#ifndef LILT_MARKUP_SCAN_H
#define LILT_MARKUP_SCAN_H
#include "markup_wire.h"
#include <stdlib.h>
#include <string.h>
/* Pure C lexical pass over a NUL-terminated UTF-8 buffer. For network HTML
 * this code is called only in the isolated process; the host consumes offsets. */
static int token_name_is(const char *p,unsigned n,const char *lit){
    if(strlen(lit)!=n)return 0;
    for(unsigned i=0;i<n;i++)if(mark_lower(p[i])!=(unsigned char)lit[i])return 0;
    return 1;
}
static uint32_t token_raw_stop(const char *s,uint32_t p,uint32_t size,uint32_t start,uint32_t len){
    for(;p+len+2<size;p++){
        if(s[p]!='<'||s[p+1]!='/'||!(s[p+2+len]=='>'||mark_space(s[p+2+len])))continue;
        unsigned j=0;while(j<len&&mark_lower(s[p+2+j])==mark_lower(s[start+j]))j++;
        if(j==len)return p;
    }
    return size;
}
static int mark_scan(const char *s,uint32_t size,Markup *out){
    if(size>MARKUP_LIMIT||s[size]||memchr(s,0,size))return 0;
    out->h=(MarkHeader){.abi=MARKUP_ABI,.bytes=size};
    uint32_t slots=size<MARKUP_PARTS?size+1:MARKUP_PARTS;
    uint32_t fields=size<MARKUP_ATTRS?size+1:MARKUP_ATTRS;
    out->parts=calloc(slots,sizeof(MarkPart));
    out->fields=calloc(fields,sizeof(MarkAttr));
    if(!out->parts||!out->fields)return 0;
    uint32_t p=0;
    while(p<size){
        if(out->h.parts==slots){out->h.flags|=M_TRUNCATED;break;}
        MarkPart *t=&out->parts[out->h.parts++];
        t->start=p;t->first=out->h.fields;
        if(s[p]!='<'||(!mark_letter(s[p+1])&&s[p+1]!='!'&&s[p+1]!='?'&&s[p+1]!='/')){
            t->type=M_TEXT;
            do p++;while(p<size&&s[p]!='<');
        }else if(s[p+1]=='!'||s[p+1]=='?'){
            t->type=M_SKIP;
            int comment=size-p>=4&&!memcmp(s+p,"<!--",4);
            const char *finish=comment?strstr(s+p+4,"-->"):strchr(s+p+2,'>');
            if(finish)p=(uint32_t)(finish-s)+(comment?3:1);
            else{out->h.flags|=M_INCOMPLETE;p=size;}
        }else{
            int closing=s[p+1]=='/';
            p+=closing?2:1;
            uint32_t begin=p;
            while(mark_name(s[p]))p++;
            uint32_t name=p-begin;
            if(!name||name>MARKUP_TAG||closing){
                if(name&&name<=MARKUP_TAG){t->type=M_END;t->name_len=name;}
                else{t->type=M_SKIP;out->h.flags|=M_INCOMPLETE;}
                while(p<size&&s[p]!='>')p++;
                if(p<size)p++;else out->h.flags|=M_INCOMPLETE;
            }else{
                t->type=M_START;t->name_len=name;
                unsigned attrs=0;int complete=0;
                while(p<size){
                    while(mark_space(s[p]))p++;
                    if(p==size)break;
                    if(s[p]=='>'){p++;complete=1;break;}
                    if(s[p]=='/'&&s[p+1]=='>'){p+=2;t->self=1;complete=1;break;}
                    if(!mark_name(s[p])){out->h.flags|=M_INCOMPLETE;p++;continue;}
                    uint32_t start=p;
                    while(mark_name(s[p]))p++;
                    uint32_t len=p-start;
                    while(mark_space(s[p]))p++;
                    uint32_t off=p,length=0;
                    if(s[p]=='='){
                        p++;while(mark_space(s[p]))p++;
                        char quote=s[p]=='\''||s[p]=='"'?s[p++]:0;
                        off=p;
                        while(p<size&&(quote?s[p]!=quote:!mark_space(s[p])&&s[p]!='>'))p++;
                        length=p-off;
                        if(quote&&p<size)p++;
                    }
                    if(attrs++>=MARKUP_FIELDS||len>MARKUP_NAME||length>MARKUP_VALUE){
                        out->h.flags|=M_INCOMPLETE;continue;
                    }
                    if(out->h.fields==fields){
                        out->h.flags|=M_TRUNCATED;
                        out->h.fields=t->first;out->h.parts--;return 1;
                    }
                    out->fields[out->h.fields++]=(MarkAttr){start,len,off,length};
                    t->count++;
                }
                if(!complete)out->h.flags|=M_INCOMPLETE;
                t->after=p;
                if(token_name_is(s+begin,name,"script")||token_name_is(s+begin,name,"style")||
                   token_name_is(s+begin,name,"title")||token_name_is(s+begin,name,"textarea")){
                    p=token_raw_stop(s,p,size,begin,name);
                    if(p==size)out->h.flags|=M_INCOMPLETE;
                }
            }
        }
        if(t->type!=M_START)t->after=p;
        t->stop=p;
    }
    return 1;
}
typedef struct {uint32_t id;char name[MARKUP_TAG+1];} MarkParent;
static int mark_set_has(const char *name,const char *set){
    size_t len=strlen(name);
    while(*set){
        const char *next=strchr(set,' ');
        size_t n=next?(size_t)(next-set):strlen(set);
        if(n==len&&!memcmp(name,set,n))return 1;
        if(!next)break;
        set=next+1;
    }
    return 0;
}
/* Indices 0-3 correspond to #document, html, head and body. Every other
 * parent is an earlier ordinary start tag, indexed by 4 + record number. */
static void mark_tree(const char *s,Markup *m){
    MarkParent stack[MARKUP_DEPTH+1]={{0,"#document"},{1,"html"},{2,"head"}};
    unsigned depth=2;int in_body=0;
    for(uint32_t i=0;i<m->h.parts;i++){
        MarkPart *p=&m->parts[i];p->parent=UINT32_MAX;
        if(depth>=MARKUP_DEPTH){
            m->h.flags|=M_TRUNCATED;m->h.parts=i;m->h.fields=p->first;
            return;
        }
        if(p->type==M_SKIP)continue;
        if(p->type==M_TEXT){
            if(stack[depth].id<3){
                uint32_t k=p->start;
                while(k<p->stop&&mark_space(s[k]))k++;
                if(k==p->stop)continue;
                depth=2;stack[2]=(MarkParent){3,"body"};in_body=1;
            }
            p->parent=stack[depth].id;continue;
        }
        char name[MARKUP_TAG+1];
        uint32_t start=p->start+(p->type==M_END?2:1);
        for(uint32_t j=0;j<p->name_len;j++)name[j]=(char)mark_lower(s[start+j]);
        name[p->name_len]='\0';
        if(p->type==M_END){
            unsigned k=depth;
            while(k&&strcmp(stack[k].name,name))k--;
            if(k)depth=k-1;
            continue;
        }
        const char *parent=stack[depth].name;
        if(depth&&((!strcmp(parent,"p")&&mark_set_has(name,"p div h1 h2 h3 h4 h5 h6 section table ul ol pre hr article header footer"))||
           (!strcmp(parent,"li")&&!strcmp(name,"li"))||(!strcmp(parent,"option")&&!strcmp(name,"option"))||
           (!strcmp(parent,"head")&&!strcmp(name,"body"))))depth--;
        if(!strcmp(name,"html")||!strcmp(name,"head"))continue;
        if(!strcmp(name,"body")){
            if(!in_body){in_body=1;depth=2;stack[2]=(MarkParent){3,"body"};}
            continue;
        }
        if(stack[depth].id<3){
            depth=2;
            if(!in_body&&mark_set_has(name,"base basefont bgsound link meta noframes noscript script style template title"))
                stack[2]=(MarkParent){2,"head"};
            else{in_body=1;stack[2]=(MarkParent){3,"body"};}
        }
        p->parent=stack[depth].id;
        if(!p->self&&!mark_set_has(name,"area base br col embed hr img input link meta param source track wbr script style title textarea")){
            depth++;stack[depth].id=4+i;memcpy(stack[depth].name,name,p->name_len+1);
        }
    }
}
static int mark_parse(const char *s,uint32_t size,Markup *m){
    if(!mark_scan(s,size,m))return 0;
    mark_tree(s,m);return 1;
}
#endif
