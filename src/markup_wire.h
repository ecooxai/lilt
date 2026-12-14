#ifndef LILT_MARKUP_WIRE_H
#define LILT_MARKUP_WIRE_H
#include <stdint.h>
/* Offsets only. The tokenizer never chooses a URL, origin, permission,
 * stylesheet, or script. Both ends use native process-local records. */
enum { MARKUP_ABI=0x4c4d4b01, MARKUP_LIMIT=4*1024*1024,
       MARKUP_PARTS=65536, MARKUP_ATTRS=131072, MARKUP_TAG=100,
       MARKUP_NAME=128, MARKUP_VALUE=262144, MARKUP_FIELDS=64, MARKUP_DEPTH=128 };
enum { M_TEXT=1,M_SKIP,M_START,M_END };
enum { M_INCOMPLETE=1, M_TRUNCATED=2 };
typedef struct {uint32_t abi,bytes,parts,fields;} MarkReady;
typedef struct {uint32_t abi,bytes;} MarkRequest;
typedef struct {uint32_t abi,bytes,parts,fields,flags;} MarkHeader;
typedef struct {
    uint32_t start,after,stop,name_len,first,count;
    uint32_t type,self,parent;
} MarkPart;
typedef struct {uint32_t start,key,offset,length;} MarkAttr;
typedef struct {MarkHeader h;MarkPart *parts;MarkAttr *fields;} Markup;

static inline int mark_name(unsigned char c){
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c==':';
}
static inline int mark_space(unsigned char c){
    return c==' '||c=='\r'||c=='\n'||c=='\t'||c=='\f';
}
static inline int mark_letter(unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
static inline unsigned char mark_lower(unsigned char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;}
#endif
