/* Routing and teardown live here, not in the test driver. This code has
 * no HTTP client, decoder, script VM or GUI connection. All incoming data
 * is bounded and checked again before crossing a role boundary. */
typedef struct {
    Link view,origin,broker,guest,player;
    Plan plan;
    Record boot,gesture,receipt;
    unsigned epoch,xid,shown,granted,completed,mode,key;
    unsigned journey,site,peer;
    guint8 *frame,*video,*buffer;
    gint64 started;
} Browser;
static void init(Browser *s){
    clear_link(&s->view);clear_link(&s->origin);clear_link(&s->guest);
    clear_link(&s->broker);clear_link(&s->player);
    s->frame=g_malloc(SN);s->video=g_malloc(FILM_RGB);s->buffer=g_malloc(STREAM_BYTES);
}
static void dispose(Browser *s){
    close_end(&s->broker.in);close_end(&s->player.in);close_end(&s->guest.in);
    discard(&s->guest);discard(&s->broker);discard(&s->player);
    discard(&s->origin);discard(&s->view);
    g_free(s->video);g_free(s->frame);g_free(s->buffer);
}
static Record geometry_message(const Browser *s,unsigned kind,unsigned seq){
    return rec(s->boot,kind,seq,SW,SH,SS,SN);
}
static int new_view(Browser *s,unsigned profile,unsigned mode){
    CHECK(valid_case(profile,mode)&&s->epoch<(s->journey?3u:2u));
    Record old=s->boot,boot={0};
    uint64_t keys[3];
    CHECK(getrandom(keys,sizeof keys,0)==sizeof keys);
    boot.key=keys[0];boot.doc=keys[1];
    boot.generation=s->epoch?(old.generation==UINT32_MAX?1:old.generation+1):(unsigned)keys[2];
    CHECK(boot.generation&&boot.doc&&boot.key&&boot.key!=old.key&&boot.doc!=old.doc);
    s->boot=rec(boot,INIT,0,0,0,profile,mode);
    s->mode=mode;
    s->shown=s->granted=s->completed=s->key=0;
    if(!s->epoch)CHECK(begin(&s->view,VIEWER));
    else CHECK(s->view.pid>0&&s->view.inner>0&&running(s->view.inner,VIEWER));
    CHECK(header(&s->view,geometry_message(s,INIT,0)));
    if(s->epoch)CHECK(expect(&s->view,geometry_message(s,PAINTED,0)));
    Record mapped;
    CHECK(take(&s->view,&mapped,sizeof mapped)&&mapped.a&&
          equal_msg(mapped,rec(s->boot,MAPPED,0,mapped.a,SW,SH,MAX_FRAMES)));
    if(s->epoch)CHECK(s->xid==mapped.a);
    else s->xid=mapped.a;
    CHECK(confined(&s->view,VIEWER));
    if(s->epoch)printf("BLANK %u\n",s->epoch);
    s->epoch++;
    printf("MAPPED %u %u %u\n",s->epoch,s->xid,profile);
    return 1;
}
static int load_document(Browser *s){
    if(s->journey&&s->epoch>1)CHECK(s->origin.pid>0&&s->site&&s->peer);
    else CHECK(begin(&s->origin,FIXTURES));
    CHECK(header(&s->origin,s->boot));
    Record m;
    CHECK(take(&s->origin,&m,sizeof m)&&equal_msg(m,rec(s->boot,CA_READY,0,m.a,m.b,s->boot.c,0)));
    if(s->journey&&s->epoch>1)CHECK(m.a==s->site&&m.b==s->peer);
    s->site=m.a;s->peer=m.b;
    s->boot=rec(s->boot,INIT,0,m.a,m.b,s->boot.c,0);
    CHECK(make_plan(&s->plan,s->boot));
    CHECK(begin(&s->broker,NETWORK)&&header(&s->broker,s->boot));
    CHECK(take(&s->broker,&m,sizeof m)&&match(m,s->boot,MANIFEST,0)&&
         m.a&&m.a<=PAGE_MAX&&m.b&&m.b<=SCRIPT_MAX_BYTES&&
         m.c==strlen(s->plan.policy)&&m.d==manifest_count(s->boot.c));
    unsigned n=m.a+m.b+m.c;
    CHECK(n<=STREAM_BYTES&&take(&s->broker,s->buffer,n)&&
          approved_body(&s->plan,s->buffer,m.a)&&
          approved_source(&s->plan,s->buffer+m.a,m.b)&&
          !memcmp(s->buffer+m.a+m.b,s->plan.policy,m.c));
    CHECK(begin(&s->guest,RENDERER));
    uint32_t hello[4],want[]={0x4f425231,SCR_VERSION,MAX_FRAMES,SN};
    CHECK(take(&s->guest,hello,sizeof hello)&&!memcmp(hello,want,sizeof want));
    CHECK(confined(&s->guest,RENDERER)); /* no document bytes before independent checks */
    CHECK(header(&s->guest,s->boot)&&header(&s->guest,m)&&offer(&s->guest,s->buffer,n));
    printf("ISOLATED %u\n",s->epoch);
    return 1;
}
static int server_done(Browser *s){
    unsigned count=s->granted+manifest_count(s->boot.c);
    Record r=rec(s->boot,SERVER_STOP,count,0,0,0,0);
    CHECK(header(&s->origin,r));
    int reuse=s->journey&&is_catalog(s->boot.c);
    if(!reuse)close_end(&s->origin.in);
    r.kind=SERVER_DONE;
    CHECK(expect(&s->origin,r));
    if(!reuse)CHECK(finish(&s->origin,0)&&clean_generation());
    printf("TLS %u %u\n",s->epoch,count);
    return 1;
}
static int document_done(Browser *s){
    Record end=rec(s->boot,END,s->shown,0,0,0,0);
    CHECK(header(&s->guest,end));
    close_end(&s->guest.in);
    unsigned events=is_catalog(s->boot.c)?0:s->shown-1;
    CHECK(expect(&s->guest,rec(s->boot,DONE,s->shown,events,s->granted,events+1,0)));
    CHECK(finish(&s->guest,0));
    return 1;
}
static int region(const Browser *s){
    for(unsigned y=0;y<FILM_HEIGHT;y++)
        if(memcmp(s->frame+(y+141)*SS+160*3,s->video+y*FILM_WIDTH*3,FILM_WIDTH*3))return 0;
    return 1;
}
static unsigned pixel(Browser *s,unsigned x,unsigned y){
    const guint8 *p=s->frame+SS*y+x*3;
    return ((unsigned)p[0]<<16)|((unsigned)p[1]<<8)|p[2];
}
static int paint(Browser *s,const char *stage,unsigned color,unsigned progress,int video,unsigned pts){
    unsigned n=s->shown;
    Record m=geometry_message(s,FRAME,n);
    CHECK(n<MAX_FRAMES&&expect(&s->guest,m)&&take(&s->guest,s->frame,SN));
    if(is_movie(s->boot.c)){
        CHECK(pixel(s,168,458)==color);
        for(unsigned x=4;x<456;x+=23)
            CHECK(pixel(s,184+x,458)==(x<progress?0x99e3d1u:0x2f425fu));
        if(video)CHECK(region(s));
    }else if(is_catalog(s->boot.c)){
        CHECK(pixel(s,112,243)==color);
    }else CHECK(pixel(s,130,510)==color);
    CHECK(header(&s->view,m)&&offer(&s->view,s->frame,SN));
    Record ack=geometry_message(s,PAINTED,n);
    CHECK(expect(&s->view,ack)&&header(&s->guest,ack));
    if(n==1)s->receipt=ack;
    g_autofree char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,s->frame,SN);
    CHECK(digest);
    s->shown++;
    printf("PAINT %u %u %s %u %u %s\n",s->epoch,n,stage,pts,s->granted,digest);
    return 1;
}
static int click(Browser *s){
    CHECK(s->shown==1&&header(&s->view,rec(s->boot,PROMPT,1,0,0,0,0))&&
          expect(&s->view,rec(s->boot,ARMED,1,0,0,0,0)));
    printf("ARMED %u %u\n",s->epoch,s->xid);
    Record e;
    CHECK(take(&s->view,&e,sizeof e)&&valid_input(e,s->boot,1,0)&&e.a==TAP);
    if(is_movie(s->boot.c))
        CHECK(e.b>=160&&e.b<160+FILM_WIDTH&&e.c>=141&&e.c<141+FILM_HEIGHT);
    else if(s->boot.c==CATALOG)CHECK(e.b>=106&&e.b<694&&e.c>=354&&e.c<408);
    else if(s->boot.c==RESULTS)CHECK(e.b>=128&&e.b<326&&e.c>=374&&e.c<398);
    else CHECK(e.b>=548&&e.b<570&&e.c>=498&&e.c<520);
    s->gesture=e;
    s->started=now();
    CHECK(header(&s->guest,e)); /* renderer also hit-tests native control */
    return 1;
}
static int lesson(Browser *s){
    CHECK(paint(s,"ready",0xbec6db,0,0,0)&&click(s));
    Record request=rec(s->boot,FETCH,1,QUERY_SLOT,1,1,0),reply;
    CHECK(expect(&s->guest,request)&&header(&s->broker,s->gesture)&&header(&s->broker,request));
    s->granted++;
    CHECK(take(&s->broker,&reply,sizeof reply)&&reply.d&&reply.d<=DATA_MAX&&
         equal_msg(reply,rec(s->boot,RESPONSE,1,QUERY_SLOT,1,200,reply.d))&&
         take(&s->broker,s->buffer,reply.d)&&approved_data(s->buffer,reply.d));
    CHECK(finish(&s->broker,0)&&server_done(s));
    CHECK(header(&s->guest,reply)&&offer(&s->guest,s->buffer,reply.d));
    CHECK(paint(s,"data",s->mode==GOLD?0xffc16e:0x66edc1,0,0,0)&&document_done(s));
    return 1;
}
static int lifecycle(Browser *s){
    CHECK(s->shown==2&&s->granted==5);
    if(s->mode==SLOW){
        CHECK(expect(&s->origin,rec(s->boot,HELD,6,0,0,0,0)));
        printf("HELD %u %u\n",s->epoch,s->xid);
    }
    struct pollfd fds[]={{s->view.out,POLLIN,0},{s->broker.out,POLLIN,0}};
    CHECK(ready(fds,2,now()+610000));
    CHECK(header(&s->view,rec(s->boot,UNWATCH,2,0,0,0,0)));
    Record m;
    CHECK(take(&s->view,&m,sizeof m));
    if(match(m,s->boot,ACTION,2)){
        CHECK((m.a==F5_ACTION||m.a==ESC_ACTION)&&!m.b&&!m.c&&!m.d);
        s->key=m.a;
        CHECK(take(&s->view,&m,sizeof m));
    }
    CHECK(equal_msg(m,rec(s->boot,CLEARED,2,s->key,0,0,0)));
    if(s->mode==SLOW)CHECK(s->key&&!(fds[1].revents));
    return 1;
}
/* Only the controller's own monotone slot + checked gesture can advance
 * the broker. A message from the document alone cannot issue a GET. */
static int part(Browser *s,unsigned i){
    CHECK(i==s->granted&&i==s->completed&&i<FILM_PARTS);
    unsigned step=s->boot.c==STREAM&&i>=STREAM_HEAD?2:0;
    int tail=step&&i==STREAM_HEAD;
    Record query=rec(s->boot,FETCH,step,MOVIE_SLOT,i+1,step,0);
    CHECK(expect(&s->guest,query));
    if(tail){
        CHECK(s->shown==2&&valid_input(s->gesture,s->boot,1,0)&&s->gesture.a==TAP&&
              equal_msg(s->receipt,geometry_message(s,PAINTED,1)));
        CHECK(header(&s->view,rec(s->boot,WATCH,2,0,0,0,0))&&
              expect(&s->view,rec(s->boot,ARMED,2,WATCH,0,0,0)));
        CHECK(header(&s->broker,s->gesture)&&header(&s->broker,s->receipt));
    }
    CHECK(header(&s->broker,query));
    s->granted++;
    if(tail){
        CHECK(lifecycle(s));
        if(s->key)return 1;
    }
    unsigned n=part_size(s->boot.c,i);
    int denied=s->mode==DENY&&tail;
    Record reply=rec(s->boot,RESPONSE,step,MOVIE_SLOT,i+1,denied?0:200,denied?0:n);
    CHECK(expect(&s->broker,reply));
    if(!denied){
        CHECK(n>0&&n<=FILM_LIMIT&&take(&s->broker,s->buffer,n)&&pinned_part(s->boot.c,i,s->buffer,n));
        s->completed++;
    }
    CHECK(header(&s->guest,reply)&&(denied||offer(&s->guest,s->buffer,n)));
    return 1;
}
static int interrupt_playback(Browser *s){
    gint64 start=now(),limit=MIN(machine.until,start+500000);
    close_end(&s->broker.in);close_end(&s->guest.in);close_end(&s->player.in);
    if(s->key){
        CHECK(s->mode==SLOW&&wait_for(&s->broker,9,limit));
    }else CHECK(s->mode==DENY&&wait_for(&s->broker,0,limit));
    CHECK(wait_for(&s->guest,6,limit)&&wait_for(&s->player,6,limit));
    gint64 elapsed=now()-start;
    CHECK(elapsed<500000);
    /* The origin cannot release the held TLS transaction before this point. */
    CHECK(server_done(s));
    printf("CANCEL %u %u %lld\n",s->epoch,s->key,(long long)elapsed);
    return 1;
}
static int open_decoder(Browser *s){
    int early=s->boot.c==STREAM;
    unsigned n=early?STREAM_PREFIX:FILM_BYTES;
    Record m=rec(s->boot,MOVIE_OPEN,1,n,FILM_WIDTH,FILM_HEIGHT,FILM_FRAMES);
    CHECK(expect(&s->guest,m)&&take(&s->guest,s->buffer,n)&&clip_pin(s->boot.c,s->buffer,n));
    CHECK(installed(early?PROGRESS:DECODER));
    CHECK(begin(&s->player,early?CLOCKED:PLAYER));
    CHECK(header(&s->player,m)&&offer(&s->player,s->buffer,n));
    return 1;
}
static int movie(Browser *s){
    int stream=s->boot.c==STREAM;
    for(unsigned i=0;i<(stream?STREAM_HEAD:FILM_PARTS);i++)CHECK(part(s,i));
    if(!stream)CHECK(finish(&s->broker,0)&&server_done(s));
    CHECK(paint(s,"ready",0xf8c077,0,0,0)&&click(s)&&open_decoder(s));
    const unsigned bars[]={8,114,228,342};
    for(unsigned k=0;k<FILM_SAMPLES;k++){
        unsigned index=k*FILM_STEP,pts=index*1000000/FILM_FRAMES;
        Record frame=rec(s->boot,MOVIE_SAMPLE,k+1,index,pts,FILM_WIDTH,FILM_HEIGHT);
        CHECK(expect(&s->player,frame)&&take(&s->player,s->video,FILM_RGB)&&
              header(&s->guest,frame)&&offer(&s->guest,s->video,FILM_RGB));
        if(stream&&k==1){
            CHECK(part(s,STREAM_HEAD));
            if(s->key)return interrupt_playback(s);
            if(s->mode==DENY){
                CHECK(paint(s,"blocked",0xee454a,0,1,pts));
                return interrupt_playback(s);
            }
            CHECK(part(s,STREAM_HEAD+1)&&finish(&s->broker,0)&&server_done(s));
            Record seal=rec(s->boot,STREAM_FULL,2,STREAM_BYTES,STREAM_PREFIX,FILM_PARTS,0);
            CHECK(expect(&s->guest,seal)&&take(&s->guest,s->buffer,STREAM_BYTES)&&
                  clip_pin(STREAM,s->buffer,STREAM_BYTES)&&header(&s->player,seal)&&
                  offer(&s->player,s->buffer,STREAM_BYTES));
        }
        CHECK(paint(s,"playing",0x99e3d1,bars[k],1,pts));
        gint64 elapsed=now()-s->started;
        CHECK(elapsed+3000>=pts&&elapsed<pts+900000&&
              header(&s->player,geometry_message(s,PAINTED,k+1)));
    }
    if(stream){
        Record stat;
        CHECK(take(&s->player,&stat,sizeof stat)&&match(stat,s->boot,STREAM_STATS,FILM_SAMPLES+1)&&
              stat.a==24064&&stat.b>12000&&stat.b<=stat.a&&stat.c==7&&stat.d>0&&stat.d<stat.a);
        printf("MUTED %u %u %u %u\n",s->epoch,stat.a,stat.c,stat.d);
    }
    Record end=rec(s->boot,MOVIE_END,FILM_SAMPLES+1,FILM_FRAMES,1000000,FILM_WIDTH,FILM_HEIGHT);
    CHECK(expect(&s->player,end)&&finish(&s->player,0)&&header(&s->guest,end));
    CHECK(paint(s,"ended",0xbe9af1,456,1,1000000)&&document_done(s));
    return 1;
}
#include "navigate.h"

static int run_profile(Browser *s,unsigned profile,unsigned mode){
    s->journey=profile==CATALOG;
    for(unsigned i=0;i<(s->journey?3u:2u);i++){
        CHECK(new_view(s,profile,i?NORMAL:mode)&&load_document(s));
        if(is_catalog(profile)){
            CHECK(s->journey&&((!i&&profile==CATALOG)||(i==1&&profile==RESULTS)));
            CHECK(browse(s));
            profile=i==0?RESULTS:STREAM;
            continue;
        }
        if(is_movie(profile))CHECK(movie(s));
        else CHECK(lesson(s));
        if(s->key!=F5_ACTION)break;
        CHECK(!i&&mode==SLOW);
    }
    if(s->journey)CHECK(s->epoch==3&&s->boot.c==STREAM&&s->shown==6&&!s->key);
    CHECK(header(&s->view,rec(s->boot,END,s->shown,0,0,0,0))&&finish(&s->view,0));
    return 1;
}
