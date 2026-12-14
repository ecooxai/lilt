/* Native form input and link traversal. The C owner knows only the
 * one approved term and the three destinations. It never accepts a
 * string, URI or script-provided request body from the guest. */
static int catalog_keys(Browser *s){
    char work[8]={0};
    unsigned used=0;
    while(s->shown<MAX_FRAMES){
        Record ask=rec(s->boot,PROMPT,s->shown,INPUT_KEY,0,0,0),e;
        CHECK(header(&s->view,ask));
        ask.kind=ARMED;
        CHECK(expect(&s->view,ask));
        printf("KEY %u %u %u\n",s->epoch,s->xid,s->shown);
        CHECK(take(&s->view,&e,sizeof e)&&edit_key(e,s->boot,s->shown));
        if(e.b==13){
            CHECK(used==5&&!memcmp(work,"light",5)&&header(&s->guest,e));
            return 1;
        }
        if(e.b==8){
            CHECK(used>0);work[--used]=0;
        }else{
            CHECK(used+1<sizeof work);work[used++]=(char)e.b;
        }
        CHECK(header(&s->guest,e));
        CHECK(paint(s,"input",0x87efd0,0,0,0));
    }
    return 0;
}

static int browse(Browser *s){
    unsigned role=s->boot.c;
    CHECK(is_catalog(role)&&!s->granted&&s->mode==NORMAL);
    /* No live network helper while entering text. Only the local server
     * listeners stay open until the next trusted navigation. */
    CHECK(finish(&s->broker,0));
    CHECK(paint(s,role==CATALOG?"catalog":"results",0x87efd0,0,0,0));
    CHECK(click(s));
    if(role==CATALOG){
        CHECK(paint(s,"focus",0x87efd0,0,0,0)&&catalog_keys(s));
    }
    unsigned next=role==CATALOG?RESULTS:STREAM;
    CHECK(expect(&s->guest,rec(s->boot,NEXT_DOC,s->shown,next,0,0,0)));
    CHECK(document_done(s)&&server_done(s));
    CHECK(header(&s->view,rec(s->boot,NEXT_DOC,s->shown,0,0,0,0)));
    printf("NAV %u %u %u\n",s->epoch,role,next);
    return 1;
}
