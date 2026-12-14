#ifndef LILT_SOURCES_TOKENS_H
#define LILT_SOURCES_TOKENS_H
/* Private, read-only lexical utilities for the two compatibility checks.
 * Borrowed pointers are valid only for this single observer invocation. */
enum {MAX_LEXEMES=130000};
static const char *const lexical_vocabulary[]={
#include "vocabulary.inc"
};
_Static_assert(G_N_ELEMENTS(lexical_vocabulary)==120,"inventory vocabulary");
typedef struct {const char *v;unsigned short n;unsigned char kind,label;} Lexeme;
enum { WORD=1,QUOTED=2,OPAQUE=3 };
static inline int ascii_name(char x){return g_ascii_isalnum(x)||x=='_'||x=='$';}
static inline int same_word(Lexeme a,Lexeme b){
    return a.kind==WORD&&b.kind==WORD&&a.n&&a.n==b.n&&!memcmp(a.v,b.v,a.n);
}
static inline int text_is(Lexeme a,const char *text){
    return a.n&&strlen(text)==a.n&&!memcmp(a.v,text,a.n);
}
static inline unsigned label_for(const char *p,size_t n){
    if(!n||n>40)return 0;
    unsigned lo=0,hi=G_N_ELEMENTS(lexical_vocabulary);
    while(lo<hi){
        unsigned k=(lo+hi)/2;size_t m=strlen(lexical_vocabulary[k]);
        int d=memcmp(p,lexical_vocabulary[k],MIN(m,n));
        if(!d&&m==n)return k+1;
        if(d<0||(!d&&n<m))hi=k;
        else lo=k+1;
    }
    return 0;
}
/* String and template contents are opaque except an entire simple
 * literal member key. Skip comments. Regexes and scoping are deliberately
 * not interpreted. No execution or recursive grammar expansion. */
static inline int lex(const char *s,unsigned n,Lexeme *a){
    unsigned count=0;
    for(unsigned i=0;i<n;){
        if(g_ascii_isspace(s[i])){i++;continue;}
        if(s[i]=='/'&&i+1<n&&s[i+1]=='/'){
            i+=2;while(i<n&&s[i]!='\n'&&s[i]!='\r')i++;continue;
        }
        if(s[i]=='/'&&i+1<n&&s[i+1]=='*'){
            i+=2;while(i+1<n&&(s[i]!='*'||s[i+1]!='/'))i++;i+=2;continue;
        }
        if(count>=MAX_LEXEMES)return -1;
        unsigned begin=i,kind=(unsigned char)s[i++];
        if(ascii_name(s[begin])){
            while(i<n&&ascii_name(s[i]))i++;
            kind=WORD;
        }else if(kind=='\''||kind=='"'||kind==96){
            unsigned char quote=kind;kind=OPAQUE;
            int escaped=0;
            while(i<n&&(unsigned char)s[i]!=quote){
                if(s[i]=='\\'&&i+1<n){i++;escaped=1;}
                i++;
            }
            if(i<n&&quote!=96&&!escaped)kind=QUOTED;
            unsigned len=i-begin-1;
            a[count++]=(Lexeme){s+begin+1,len<=64?len:0,kind,kind==QUOTED?label_for(s+begin+1,len):0};
            if(i<n)i++;
            continue;
        }else if(kind<32||kind>=127)kind=OPAQUE;
        unsigned len=i-begin;
        a[count++]=(Lexeme){s+begin,len<=64?len:0,kind,kind==WORD?label_for(s+begin,len):0};
    }
    return (int)count;
}
static inline int global_name(Lexeme token){
    return token.kind==WORD&&(text_is(token,"window")||text_is(token,"globalThis")||text_is(token,"self"));
}
#endif
