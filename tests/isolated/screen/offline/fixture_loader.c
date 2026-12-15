/* Tiny offline producer for the exact framed-pipe control. No URL or
 * script input, resolver, network, files, desktop or other transport. */
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "tests/isolated/targets.h"
#define DOMAIN "https://www.youtube.com"
#define OPEN "<script nonce=\"TestNonce98\""
#define ASSET(n) OPEN " src=\"/fixture/body" #n ".js\"></script>"
#define SCRIPT(s) OPEN ">" s "</script>"
static const char header[]="default-src 'none'; script-src 'nonce-TestNonce98' 'self'; "
    "style-src 'unsafe-inline'; base-uri 'none', require-trusted-types-for 'script', "
    "script-src 'nonce-TestNonce98' 'strict-dynamic' https:";
static const char top[]="<!doctype html><html><head><meta charset=\"UTF-8\">"
    "<style>body{margin:0;background:#f9f6ed;color:white;font-size:24px}"
    "#card{height:112px;padding-top:64px;text-align:center}"
    ".first{width:390px;background:#34445b}.ready{width:732px;background:#21634e}"
    ".reject{width:233px;background:#7d2439}</style></head><body>"
    "<div id=\"card\" class=\"first\">Preparing collection</div>"
    "<script type=\"application/json\" id=\"state\">{\"begin\":1}</script>"
    SCRIPT("window.chain=JSON.parse(document.getElementById('state').text).begin;")
    ASSET(0) ASSET(1) ASSET(2)
    OPEN " src=\"https://unavailable.invalid/news.js\"></script>"
    ASSET(3) ASSET(4) ASSET(5)
    SCRIPT("let card=document.getElementById('card'),ok=window.chain===7;"
           "card.textContent=ok?'Collection ready':'Sequence error';"
           "card.className=ok?'ready':'reject';")
    "</body></html>";
static int send_all(const void *p,size_t n){
    const unsigned char *data=p;
    while(n){
        ssize_t sent=write(1,data,n<3001?n:3001);
        if(sent<=0)return 0;
        data+=sent;n-=(size_t)sent;
    }
    return 1;
}
static int emit(const char *url,const char *mime,const char *csp,const char *body,unsigned extra,unsigned max){
    const uint32_t fields[]={200,0,strlen(url),strlen(mime),strlen(csp),strlen(body)+extra};
    uint32_t n=sizeof fields+fields[2]+fields[3]+fields[4]+fields[5];
    const uint32_t greeting[]={0x4f424931u,2,n,1};
    if(n>max||!send_all(greeting,sizeof greeting)||!send_all(fields,sizeof fields)||
       !send_all(url,fields[2])||!send_all(mime,fields[3])||!send_all(csp,fields[4]))return 1;
    char spaces[3907];memset(spaces,' ',sizeof spaces);
    if(!send_all(body,strlen(body)))return 1;
    while(extra){
        unsigned block=extra<sizeof spaces?extra:sizeof spaces;
        if(!send_all(spaces,block))return 1;
        extra-=block;
    }
    return 0;
}
int main(int argc,char **argv){
    struct stat mode;
    if(fstat(1,&mode)||!S_ISFIFO(mode.st_mode))return 2;
    if(argc==2&&!strcmp(argv[1],"watch"))
        return emit(pages[0],"text/html",header,top,0,2*1024*1024);
    if(argc!=3||strcmp(argv[1],"asset")||fstat(0,&mode)||!S_ISFIFO(mode.st_mode))return 2;
    char *last=NULL;
    unsigned long cap=strtoul(argv[2],&last,10);
    if(*last||cap<1024||cap>8*1024*1024)return 2;
    char input[32]={0};size_t used=0;
    while(used+1<sizeof input){
        ssize_t n=read(0,input+used,sizeof input-used-1);
        if(n<0)return 3;
        if(!n)break;
        used+=(size_t)n;
    }
    if(!used||strlen(input)!=used)return 3;
    for(unsigned i=0;i<6;i++){
        char url[96],code[128];
        snprintf(url,sizeof url,DOMAIN "/fixture/body%u.js",i);
        if(strcmp(input,url+sizeof DOMAIN-1))continue;
        snprintf(code,sizeof code,"window.chain=window.chain===%u?%u:-1;",i+1,i+2);
        return emit(url,i&1?"application/javascript":"text/javascript","",code,
                    i==3?131123:0,(unsigned)cap);
    }
    return 4;
}
