#ifndef LILT_MEDIA_QUERY_H
#define LILT_MEDIA_QUERY_H
/* A common, deterministic subset of Media Queries for the layout engine and
 * both script realms. No locale, regex, heap allocation or device probing.
 * Dimensions are CSS pixels. A DPR of 1500 is 1.5 dppx. */
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
enum { MEDIA_QUERY_BYTES=1024, MQ_MAX_DEPTH=8, MQ_MAX_TERMS=64 };
typedef struct { uint32_t width,height,scale,scripting; } MediaViewport;
static inline int viewport_valid(MediaViewport v){
    return v.width && v.height && v.width<=65536 && v.height<=65536 &&
           v.scale>=100 && v.scale<=32000 && v.scripting<=1;
}
static inline int viewport_same(MediaViewport a,MediaViewport b){
    return a.width==b.width && a.height==b.height && a.scale==b.scale && a.scripting==b.scripting;
}
typedef struct {const char *p;unsigned terms;MediaViewport v;} MqInput;
static inline int mq_space(char c){return c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f';}
static inline int mq_digit(char c){return c>='0'&&c<='9';}
static inline int mq_letter(char c){return (c>='a'&&c<='z')||c=='_'||c=='-';}
static inline const char *mq_skip(const char *p){while(mq_space(*p))p++;return p;}
static inline int mq_token(MqInput *q,const char *token){
    const char *a=mq_skip(q->p);size_t n=strlen(token);
    if(strncmp(a,token,n))return 0;
    if(mq_letter(*token)&&(mq_letter(a[n])||mq_digit(a[n])))return 0;
    q->p=mq_skip(a+n);return 1;
}
static inline int mq_number(MqInput *q,double *out){
    const char *a=q->p;
    int negative=*a=='-';if(negative||*a=='+')a++;
    double value=0;
    if(!mq_digit(*a)&&(*a!='.'||!mq_digit(a[1])))return 0;
    while(mq_digit(*a)){value=value*10+(*a++-'0');if(value>1e12)return 0;}
    if(*a=='.'){
        if(!mq_digit(*++a))return 0;
        double k=.1;
        while(mq_digit(*a)){value+=(*a++-'0')*k;k*=.1;}
    }
    if(*a=='e'&&(mq_digit(a[1])||a[1]=='+'||a[1]=='-')){
        int sign=*++a=='-';if(*a=='+'||*a=='-')a++;
        if(!mq_digit(*a))return 0;
        unsigned n=0;
        while(mq_digit(*a)){n=n*10+(*a++-'0');if(n>12)return 0;}
        while(n--)value*=sign?.1:10;
    }
    q->p=a;*out=negative?-value:value;return 1;
}
enum { MQ_DIMENSION, MQ_RESOLUTION, MQ_RATIO };
static inline int mq_scalar(MqInput *q,int kind,double *value){
    const char *p=q->p;
    if(!mq_number(q,value))return 0;
    if(kind==MQ_RATIO){
        double denominator=1;
        if(mq_token(q,"/")&&!mq_number(q,&denominator))return 0;
        if(*value<0||denominator<=0)return 0;
        *value/=denominator;
    }else if(!mq_space(*q->p)&&mq_letter(*q->p)){
        if(kind==MQ_RESOLUTION){
            if(mq_token(q,"dpi"))*value/=96;
            else if(mq_token(q,"dpcm"))*value*=2.54/96;
            else if(!mq_token(q,"dppx")&&!mq_token(q,"x"))return 0;
        }else{
            if(mq_token(q,"em")||mq_token(q,"rem"))*value*=16;
            else if(mq_token(q,"in"))*value*=96;
            else if(mq_token(q,"cm"))*value*=96/2.54;
            else if(mq_token(q,"mm"))*value*=96/25.4;
            else if(mq_token(q,"pt"))*value*=96/72.0;
            else if(mq_token(q,"pc"))*value*=16;
            else if(!mq_token(q,"px"))return 0;
        }
    }else if(*value!=0||kind!=MQ_DIMENSION)return 0;
    q->p=mq_skip(q->p);
    return q->p>p&&isfinite(*value);
}
/* Each term can scale a measured quantity by ordinary unitless factors.
 * Reject invalid products, division by zero and unsupported functions. */
static inline int mq_product(MqInput *q,int kind,double *value){
    const char *start=q->p;
    if(!mq_scalar(q,kind,value)){
        q->p=start;double factor;
        if(!mq_number(q,&factor)||!mq_token(q,"*")||!mq_scalar(q,kind,value))return 0;
        *value*=factor;
    }
    for(unsigned n=0;n<16;n++){
        int divide=*q->p=='/';
        if(!divide&&*q->p!='*')return isfinite(*value);
        q->p=mq_skip(q->p+1);
        double factor;if(!mq_number(q,&factor)||(divide&&factor==0))return 0;
        *value=divide?*value/factor:*value*factor;
        q->p=mq_skip(q->p);
    }
    return 0;
}
/* Resolve bounded sums of terms in one feature's dimensional type. */
static inline int mq_value(MqInput *q,int kind,double *value){
    if(kind==MQ_RATIO||strncmp(q->p,"calc(",5))return mq_scalar(q,kind,value);
    q->p=mq_skip(q->p+5);
    if(!mq_product(q,kind,value))return 0;
    for(unsigned n=0;n<16;n++){
        if(mq_token(q,")"))return isfinite(*value);
        if(!mq_space(q->p[-1])||(*q->p!='+'&&*q->p!='-')||!mq_space(q->p[1]))return 0;
        int sub=*q->p=='-';q->p=mq_skip(q->p+1);
        double term;if(!mq_product(q,kind,&term))return 0;
        *value+=sub?-term:term;
    }
    return 0;
}
enum { MQ_NONE=0, MQ_EQ=1, MQ_LT=-2, MQ_LE=-3, MQ_GT=2, MQ_GE=3 };
static inline int mq_compare(double a,int op,double b){
    int equal=fabs(a-b)<=1e-8;
    switch(op){
    case MQ_EQ:return equal;
    case MQ_LT:return a<b&&!equal;
    case MQ_LE:return a<b||equal;
    case MQ_GT:return a>b&&!equal;
    case MQ_GE:return a>b||equal;
    default:return 0;
    }
}
static inline int mq_operator(MqInput *q){
    if(mq_token(q,"<="))return MQ_LE;
    if(mq_token(q,">="))return MQ_GE;
    if(mq_token(q,"<"))return MQ_LT;
    if(mq_token(q,">"))return MQ_GT;
    if(mq_token(q,"="))return MQ_EQ;
    return MQ_NONE;
}
static inline int mq_measure(MqInput *q,int *kind,double *actual){
    *kind=MQ_DIMENSION;
    if(mq_token(q,"width"))*actual=q->v.width;
    else if(mq_token(q,"height"))*actual=q->v.height;
    else if(mq_token(q,"aspect-ratio")){
        *kind=MQ_RATIO;*actual=(double)q->v.width/q->v.height;
    }else if(mq_token(q,"resolution")){
        *kind=MQ_RESOLUTION;*actual=(double)q->v.scale/1000;
    }else return 0;
    return 1;
}
/* -1 = unsupported or malformed; in particular, don't turn an unrecognised
 * expression into a positive claim about its inverse. */
static inline int mq_feature(MqInput *q){
    const char *p=q->p;
    if(mq_token(q,"orientation")){
        if(*q->p==')')return 1;
        if(!mq_token(q,":"))return -1;
        if(mq_token(q,"landscape"))return q->v.width>q->v.height;
        if(mq_token(q,"portrait"))return q->v.width<=q->v.height;
        return -1;
    }
    if(mq_token(q,"prefers-color-scheme")){
        if(*q->p==')')return 1;
        if(!mq_token(q,":"))return -1;
        if(mq_token(q,"light"))return 1;
        if(mq_token(q,"dark"))return 0;
        return -1;
    }
    if(mq_token(q,"prefers-reduced-motion")){
        /* No configured override yet. Do not infer input or device state. */
        if(*q->p==')')return 0;
        if(!mq_token(q,":"))return -1;
        if(mq_token(q,"no-preference"))return 1;
        if(mq_token(q,"reduce"))return 0;
        return -1;
    }
    if(mq_token(q,"scripting")){
        if(*q->p==')')return (int)q->v.scripting;
        if(!mq_token(q,":"))return -1;
        if(mq_token(q,"enabled"))return (int)q->v.scripting;
        if(mq_token(q,"none"))return !q->v.scripting;
        if(mq_token(q,"initial-only"))return 0;
        return -1;
    }
    /* Lilt's page backing store is true-color with 8 bits per channel. */
    if(mq_token(q,"color")){
        if(*q->p==')')return 1;
        double bits;if(!mq_token(q,":")||!mq_number(q,&bits))return -1;
        q->p=mq_skip(q->p);return bits==8;
    }
    int op=MQ_NONE,kind;double value,actual;
    if(!strncmp(p,"min-",4)){q->p+=4;op=MQ_GE;}
    if(!strncmp(p,"max-",4)){q->p+=4;op=MQ_LE;}
    if(mq_measure(q,&kind,&actual)){
        if(mq_token(q,":"))op=op?op:MQ_EQ;
        else if(op)return -1;
        else if(*q->p==')')return actual!=0;
        else op=mq_operator(q);
        if(!op||!mq_value(q,kind,&value))return -1;
        return mq_compare(actual,op,value);
    }
    if(op)return -1;
    /* The dimension controls how the left operand is parsed. */
    for(int guess=MQ_DIMENSION;guess<=MQ_RATIO;guess++){
        q->p=p;
        if(!mq_value(q,guess,&value)||(op=mq_operator(q))==0||
           !mq_measure(q,&kind,&actual)||kind!=guess)continue;
        int yes=mq_compare(value,op,actual);
        int more=mq_operator(q);if(!more)return yes;
        if(more==MQ_EQ||op==MQ_EQ||(more<0)!=(op<0)||!mq_value(q,kind,&value))return -1;
        return yes&&mq_compare(actual,more,value);
    }
    return -1;
}
static inline int mq_conditions(MqInput *q,unsigned depth,int allow_or){
    if(depth>MQ_MAX_DEPTH)return -1;
    int negate=mq_token(q,"not"),result=0,join=0;
    for(;;){
        if(++q->terms>MQ_MAX_TERMS||!mq_token(q,"("))return -1;
        int nested=*q->p=='('||!strncmp(q->p,"not ",4);
        int value=nested?mq_conditions(q,depth+1,1):mq_feature(q);
        if(value<0||!mq_token(q,")"))return -1;
        if(negate)return !value;
        result=join==1?(result&&value):join==2?(result||value):value;
        int next=mq_token(q,"and")?1:mq_token(q,"or")?2:0;
        if(!next)return result;
        if((next==2&&!allow_or)||(join&&next!=join))return -1;
        join=next;
    }
}
static inline int mq_one(MqInput *q){
    const char *p=q->p;
    int negate=mq_token(q,"not");
    if(*q->p=='('){q->p=p;return mq_conditions(q,0,1);}
    if(!negate)mq_token(q,"only");
    int screen=mq_token(q,"all")||mq_token(q,"screen");
    if(!screen){
        if(!mq_letter(*q->p))return -1;
        while(mq_letter(*q->p)||mq_digit(*q->p))q->p++;
        q->p=mq_skip(q->p);
    }
    if(mq_token(q,"and")){
        int condition=mq_conditions(q,0,0);
        if(condition<0)return -1;
        screen=screen&&condition;
    }
    return negate?!screen:screen;
}
/* CSSOM serialization for the supported syntax. Preserve an unknown
 * well-formed media type, recover a missing final ')' at EOF and represent
 * structurally invalid list entries as 'not all'. */
static inline int mq_put(char *s,unsigned *at,char c){
    if(*at>=MEDIA_QUERY_BYTES)return 0;
    s[(*at)++]=c;return 1;
}
static inline int mq_normalize(const char *input,char *output){
    unsigned n=0,items=0;
    const char *p=mq_skip(input);
    if(!*p){output[0]=0;return 1;}
    for(;;){
        if(items++>=16)return 0;
        if(n&&(!mq_put(output,&n,',')||!mq_put(output,&n,' ')))return 0;
        unsigned begin=n;
        int depth=0,gap=0,invalid=0;
        while(*p&&(*p!=','||depth>0)){
            char c=*p++;
            if(c>='A'&&c<='Z')c=(char)(c+'a'-'A');
            if(mq_space(c)){gap=1;continue;}
            if(c=='/'&&*p=='*'){
                const char *end=strstr(p+1,"*/");
                p=end?end+2:p+strlen(p);gap=1;continue;
            }
            if(c=='('&&++depth>MQ_MAX_DEPTH+1)return 0;
            if(c==')'){
                if(!depth)invalid=1;
                else depth--;
            }
            int op=c=='<'||c=='>'||c=='='||c=='/';
            if((gap||op)&&n>begin&&output[n-1]!='('&&c!=')'&&c!=':'&&!mq_put(output,&n,' '))return 0;
            if(!mq_put(output,&n,c))return 0;
            if(c==')'){
                /* CSSOM serializes computed additive resolution calc() in
                 * canonical dppx units. Preserve author units outside calc. */
                unsigned from=n-1;
                while(from>begin&&output[from]!='(')from--;
                if(from>=begin+4&&!memcmp(output+from-4,"calc(",5)){
                    output[n]=0;
                    MqInput math={output+from-4,0,{0,0,0,0}};
                    double value;
                    if(mq_value(&math,MQ_RESOLUTION,&value)&&!*math.p&&fabs(value)<1e9&&floor(value)==value){
                        int written=snprintf(output+from,MEDIA_QUERY_BYTES+1-from,"(%ddppx)",(int)value);
                        if(written<1||(unsigned)written>MEDIA_QUERY_BYTES-from)return 0;
                        n=from+(unsigned)written;
                    }
                }
            }
            if((c=='<'||c=='>')&&*p=='='){
                if(!mq_put(output,&n,*p++))return 0;
            }
            gap=op||c==':';
        }
        while(depth-->0)if(!mq_put(output,&n,')'))return 0;
        output[n]=0;
        if(n==begin||(output[begin]!='('&&!mq_letter(output[begin])))invalid=1;
        else{
            /* Syntax outside parenthesized general-enclosed expressions is
             * constrained to an optional media type plus logical keywords. */
            MqInput q={output+begin,0,{800,600,1000,0}};
            int parsed=mq_one(&q);
            if(parsed>=0&&*q.p)invalid=1;
            if(parsed<0&&!strchr(output+begin,'('))invalid=1;
        }
        if(invalid){
            n=begin;
            for(const char *bad="not all";*bad;bad++)if(!mq_put(output,&n,*bad))return 0;
        }
        if(!*p)break;
        p++;
    }
    output[n]=0;return 1;
}
static inline int mq_evaluate(MediaViewport viewport,const char *query){
    if(!query||!*query)return 1;
    if(!viewport_valid(viewport))return 0;
    const char *start=query;
    for(int i=0;i<16;i++){
        MqInput q={start,0,viewport};
        int match=mq_one(&q);
        if(match>0&&(!*q.p||*q.p==','))return 1;
        const char *comma=strchr(start,',');if(!comma)return 0;
        start=mq_skip(comma+1);
    }
    return 0;
}
static inline int media_query(MediaViewport viewport,const char *query){
    if(!query||!*query)return 1;
    char serialized[MEDIA_QUERY_BYTES+1];
    return strlen(query)<=MEDIA_QUERY_BYTES&&mq_normalize(query,serialized)&&mq_evaluate(viewport,serialized);
}
#endif
