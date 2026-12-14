/* This is an intentionally small lexical hint, not a parser or proof of
 * dependency identity. No requested name, line, exception or value escapes.
 * Use only in the offline QuickJS comparator; do not alter VM properties. */
#if !defined(LILT_BUNDLE_FRAME) || !defined(LILT_ISOLATED_ENTRY) || defined(LILT_LOOKUP) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER)
#error unsupported receiver observer profile
#endif
enum {RC_NAME=1, RC_MEMBER, RC_GLOBAL, RC_BRACKET, RC_GLOBAL_BRACKET, RC_PAREN};

static size_t previous_token(const char *s,size_t i,size_t start){
    while(i>start&&g_ascii_isspace(s[i-1]))i--;
    return i;
}
static size_t token_start(const char *s,size_t i,size_t start){
    while(i>start&&api_identifier(s[i-1]))i--;
    return i;
}
static int named_global(const char *s,size_t end,size_t start){
    const size_t i=token_start(s,end,start),n=end-i;
    if(i>0&&(api_identifier(s[i-1])||s[i-1]=='.'))return 0;
    return (n==6&&!memcmp(s+i,"window",n))||
           (n==10&&!memcmp(s+i,"globalThis",n))||(n==4&&!memcmp(s+i,"self",n));
}
static unsigned receiver_syntax(const char *s,size_t mark,size_t *left){
    size_t start=mark>80?mark-80:0;
    size_t i=previous_token(s,mark,start);
    if(i==start)return 0;
    *left=i-1;
    if(s[i-1]==')')return RC_PAREN; /* parenthesized expression or call */
    if(s[i-1]==']'){
        for(size_t j=i-1;j>start;j--){
            if(s[j-1]==']'||s[j-1]==';')break;
            if(s[j-1]=='['){
                size_t end=previous_token(s,j-1,start);
                *left=token_start(s,end,start);
                if(named_global(s,end,start))return RC_GLOBAL_BRACKET;
                break;
            }
        }
        return RC_BRACKET;
    }
    if(!api_identifier(s[i-1]))return 0;
    *left=token_start(s,i,start);
    size_t dot=previous_token(s,*left,start);
    if(dot<=start||s[dot-1]!='.')return RC_NAME;
    size_t end=previous_token(s,dot-1,start);
    *left=token_start(s,end,start);
    return named_global(s,end,start)?RC_GLOBAL:RC_MEMBER;
}
static unsigned receiver_hint(const char *s,size_t n,size_t cursor){
    if(cursor>n)return 0;
    size_t lo=cursor>24?cursor-24:0,hi=cursor+64<n?cursor+64:n,best=10;
    unsigned answer=0;
    for(size_t i=lo;i<hi&&i+10<=n;i++){
        size_t len;
        if(s[i]=='.'&&!memcmp(s+i,".prototype",10)){
            if(i+10<n&&api_identifier(s[i+10]))continue;
            len=10;
        }else if(s[i]=='['&&i+13<=n&&
                 (!memcmp(s+i,"['prototype']",13)||!memcmp(s+i,"[\"prototype\"]",13)))len=13;
        else continue;
        size_t left=i;
        unsigned hint=receiver_syntax(s,i,&left);
        if(!hint)continue;
        size_t d=cursor<left?left-cursor:cursor>i+len?cursor-i-len:0;
        if(d<best){best=d;answer=hint;}
        else if(d==best&&hint!=answer)answer=0;
    }
    return answer;
}
