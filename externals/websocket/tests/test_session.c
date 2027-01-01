/* Adapter-level test with mocked Pd outlets and transport, no Pd runtime or
   network. Including the adapter lets the real receive/state code be tested. */
#include <assert.h>
#include <stdarg.h>
#include "../netchimes_pd.c"

struct wsj_client { wsj_status status; };
static json_t *sent[100];static wsj_client *sent_client[100];static unsigned nsend;
static int winds,hearts,serendipities,latest_rows,ready_state,metadata;
static char last_error[128],last_query_error[128];
static int history_rows_seen,history_strikes_seen,query_latest_seen,query_metadata,query_connected;
static t_symbol symbols_table[512];static unsigned nsym;
t_symbol s_list,s_anything;
t_symbol *gensym(const char *s)
{
    for(unsigned i=0;i<nsym;i++)if(!strcmp(symbols_table[i].s_name,s))return &symbols_table[i];
    assert(nsym<512);symbols_table[nsym].s_name=strdup(s);return &symbols_table[nsym++];
}
t_symbol *atom_getsymbol(const t_atom *a) { return a->a_type==A_SYMBOL?a->a_w.w_symbol:gensym(""); }
t_float atom_getfloat(const t_atom *a){return a->a_type==A_FLOAT?a->a_w.w_float:0;}
void outlet_anything(t_outlet *o,t_symbol *s,int n,t_atom *a)
{
    (void)o;(void)n;
    if(!strcmp(s->s_name,"subscribed"))ready_state=(int)a[0].a_w.w_float;
    if(!strcmp(s->s_name,"latest"))latest_rows++;
    if(!strcmp(s->s_name,"sensor")||!strcmp(s->s_name,"collection")||!strcmp(s->s_name,"member"))metadata++;
    if(!strcmp(s->s_name,"error"))snprintf(last_error,sizeof(last_error),"%s",a[0].a_w.w_symbol->s_name);
    if(!strcmp(s->s_name,"query_error"))snprintf(last_query_error,sizeof(last_query_error),"%s",a[0].a_w.w_symbol->s_name);
    if(!strcmp(s->s_name,"query_connected"))query_connected=(int)a[0].a_w.w_float;
    if(!strcmp(s->s_name,"history")){history_rows_seen++;assert(n==2+7*(int)a[1].a_w.w_float);}
    if(!strcmp(s->s_name,"history_strikes")){history_strikes_seen++;assert(n==3+(int)a[2].a_w.w_float);}
    if(!strcmp(s->s_name,"query_latest"))query_latest_seen++;
    if(!strcmp(s->s_name,"query_sensor")||!strcmp(s->s_name,"query_collection")||!strcmp(s->s_name,"query_member"))query_metadata++;

}
void outlet_list(t_outlet *o,t_symbol *s,int n,t_atom *a)
{
    (void)s;assert(n==6||n==7);
    assert(a[0].a_type==A_SYMBOL);
    if(o==(t_outlet *)1){winds++;assert(a[1].a_type==A_FLOAT);}
    else if(o==(t_outlet *)2){hearts++;assert(!strcmp(a[1].a_w.w_symbol->s_name,"null"));}
}
void outlet_bang(t_outlet *o){(void)o;serendipities++;}
void outlet_symbol(t_outlet *o,t_symbol *s){(void)o;(void)s;serendipities++;}
void post(const char *s,...){(void)s;}
void pd_error(const void *o,const char *s,...){(void)o;(void)s;}
void clock_delay(t_clock *x,double d){(void)x;(void)d;}
void clock_unset(t_clock *x){(void)x;}
void clock_free(t_clock *x){(void)x;}
t_clock *clock_new(void *x,t_method m){(void)x;(void)m;return NULL;}
t_outlet *outlet_new(t_object *x,t_symbol *s){(void)x;(void)s;return NULL;}
t_pd *pd_new(t_class *c){(void)c;return NULL;}
void pd_free(t_pd *x){(void)x;}
t_class *class_new(t_symbol *s,t_newmethod n,t_method f,size_t z,int g,t_atomtype a,...)
{(void)s;(void)n;(void)f;(void)z;(void)g;(void)a;return NULL;}
void class_addmethod(t_class *c,t_method f,t_symbol *s,t_atomtype a,...)
{(void)c;(void)f;(void)s;(void)a;}
void class_doaddfloat(t_class *c,t_method m){(void)c;(void)m;}
int wsj_send(wsj_client *c,const char *text,size_t n)
{assert(nsend<100);sent_client[nsend]=c;sent[nsend]=json_loadb(text,n,0,NULL);assert(sent[nsend++]);return 1;}
void wsj_get_status(wsj_client *c,wsj_status *s){*s=c->status;}
const char *wsj_phase_name(wsj_phase p){return p==WSJ_CONNECTED?"connected":"reconnecting";}
wsj_event *wsj_pop(wsj_client *c){(void)c;return NULL;}
void wsj_event_free(wsj_event *e){(void)e;}
wsj_client *wsj_new(const wsj_schema *s){(void)s;return NULL;}
void wsj_destroy(wsj_client *c){(void)c;}
int wsj_connect(wsj_client *c,const char *s){(void)c;(void)s;return 1;}
void wsj_disconnect(wsj_client *c){(void)c;}
int wsj_server(wsj_client *c,const char *s){(void)c;(void)s;return 1;}
int wsj_parse_url(const char *s,wsj_url *u){(void)s;(void)u;return 1;}
int wsj_set_protocol(wsj_client *c,const char *s){(void)c;(void)s;return 1;}
int wsj_set_cafile(wsj_client *c,const char *s){(void)c;(void)s;return 1;}
void wsj_debug(wsj_client *c,int v){(void)c;(void)v;}
void wsj_reconnect(wsj_client *c,int v){(void)c;(void)v;}
void wsj_retry_ms(wsj_client *c,unsigned v){(void)c;(void)v;}

static json_t *parse(const char *s){json_t *m=json_loads(s,0,NULL);assert(m);return m;}
static void deliver(t_nc *x,json_t *m){assert(m);receive(x,m);json_decref(m);}
static void ack(t_nc *x)
{
    json_t *s=sent[nsend-1];assert(eq(json_object_get(s,"type"),"subscribe"));
    deliver(x,json_pack("{s:s,s:O,s:O,s:O}","type","subscriptions",
        "request_id",json_object_get(s,"request_id"),"sensors",json_object_get(s,"sensors"),
        "channels",json_object_get(s,"channels")));
}
static void manifest_reply(t_nc *x,int version,int empty)
{
    json_t *m=parse("{\"type\":\"manifest\",\"protocol\":\"2.0\",\"sensors\":[{\"id\":\"nrf52840:0123456789abcdef\",\"name\":\"Buffalo\"}],\"collections\":[{\"id\":\"buffalo\",\"name\":\"Buffalo\",\"category\":\"place\",\"members\":[\"nrf52840:0123456789abcdef\"]}]}");
    json_object_set_new(m,"request_id",json_string(x->manifest_id));
    json_object_set_new(m,"version",json_integer(version));
    if(empty)json_array_clear(json_object_get(json_array_get(json_object_get(m,"collections"),0),"members"));
    deliver(x,m);
}
int main(void)
{
    wsj_client transport={.status={.phase=WSJ_CONNECTED,.enabled=1,.connection_serial=1}};
    t_nc x={.client=&transport,.wind=(t_outlet *)1,.heartbeat=(t_outlet *)2,
        .serendipity=(t_outlet *)3,.status=(t_outlet *)4,.phase=-1,.enabled=-1,
        .sensors=parse("[\"*\"]"),.channels=parse("[\"wind\",\"heartbeat\",\"serendipity\"]")};
    const char *w="{\"type\":\"event\",\"kind\":\"wind\",\"received_at\":\"2026-12-26T17:30:00Z\",\"data\":[\"nrf52840:0123456789abcdef\",3,9,79,97,3.84]}";
    poll(&x,0);assert(nsend==2&&!x.subscribed);
    deliver(&x,parse(w));assert(winds==0);
    ack(&x);assert(x.subscribed&&ready_state==1);
    deliver(&x,parse(w));assert(winds==1);
    json_t *h=parse(w);json_object_set_new(h,"kind",json_string("heartbeat"));
    json_array_set_new(json_object_get(h,"data"),1,json_null());deliver(&x,h);assert(hearts==1);
    deliver(&x,parse("{\"type\":\"serendipity\",\"received_at\":\"2026-12-26T17:30:01Z\"}"));assert(serendipities==1);
    x.dump_requested=1;manifest_reply(&x,1,0);dump_step(&x);assert(metadata==3);
    collection_method(&x,gensym("buffalo"));assert(!x.subscribed);ack(&x);assert(x.subscribed);
    assert(json_array_size(x.sent_sensors)==1);
    /* Manifest revision changes a collection to empty; never wildcard. */
    deliver(&x,parse("{\"type\":\"manifest_updated\",\"version\":2}"));
    manifest_reply(&x,2,1);assert(!x.subscribed&&json_array_size(x.sent_sensors)==0);ack(&x);
    deliver(&x,parse(w));assert(winds==1);
    t_atom id;sym(&id,"nrf52840:0123456789abcdef");
    latest_method(&x,NULL,1,&id);
    json_t *historical=json_pack("{s:s,s:s,s:[{s:s,s:o}]}","type","latest","request_id",x.latest_id,
        "readings","sensor_id","nrf52840:0123456789abcdef","observation",parse(w));
    deliver(&x,historical);assert(latest_rows==1&&winds==1);
    /* Transport serial changes even if the scheduler misses disconnect. */
    transport.status.connection_serial=2;unsigned before=nsend;poll(&x,0);
    assert(!x.subscribed&&nsend==before+1);
    manifest_reply(&x,3,0);assert(nsend==before+2);ack(&x);assert(x.subscribed);
    deliver(&x,parse(w));assert(winds==2);
    collection_method(&x,gensym("missing"));assert(!strcmp(last_error,"unknown_collection"));
    assert(json_array_size(x.sent_sensors)==0);
    /* Independent query transport and request IDs. */
    wsj_client query_transport={.status={.phase=WSJ_CONNECTED,.enabled=1,.connection_serial=1}};
    x.query_client=&query_transport;x.query_phase=-1;query_poll(&x,0);
    assert(query_connected==1);
    t_atom args[3];SETFLOAT(args,100);sym(args+1,"wind");sym(args+2,"nrf52840:0123456789abcdef");
    history_method(&x,NULL,3,args);
    assert(sent_client[nsend-1]==&query_transport&&x.query_kind==QUERY_HISTORY);
    assert(eq(json_object_get(sent[nsend-1],"request"),"history"));
    history_method(&x,NULL,3,args);assert(!strcmp(last_query_error,"request_pending"));
    json_t *reply=json_pack("{s:s,s:s,s:i,s:[s],s:[{s:s,s:[o,o]}]}",
        "type","history","request_id",x.query_id,"limit",100,"channels","wind",
        "readings","sensor_id","nrf52840:0123456789abcdef","observations",parse(w),parse(w));
    assert(reply);
    /* Same reply arriving on the live connection has no effect. */
    receive(&x,reply);assert(history_rows_seen==0);
    query_receive(&x,reply);json_decref(reply);
    assert(history_rows_seen==1&&history_strikes_seen==1&&winds==2);
    assert(x.query_kind==QUERY_NONE);
    history_method(&x,NULL,3,args);
    reply=json_pack("{s:s,s:s,s:i,s:[s],s:[{s:s,s:[]}]}", "type","history",
        "request_id","stale","limit",100,"channels","wind","readings","sensor_id","nrf52840:0123456789abcdef","observations");
    query_receive(&x,reply);assert(x.query_kind==QUERY_HISTORY);
    json_object_set_new(reply,"request_id",json_string(x.query_id));
    query_receive(&x,reply);json_decref(reply);
    assert(history_rows_seen==2&&history_strikes_seen==2);
    query_latest_method(&x,NULL,1,&id);
    reply=json_pack("{s:s,s:s,s:[{s:s,s:o}]}","type","latest","request_id",x.query_id,
        "readings","sensor_id","nrf52840:0123456789abcdef","observation",parse(w));
    query_receive(&x,reply);json_decref(reply);assert(query_latest_seen==1);
    query_manifest_method(&x);
    reply=parse("{\"type\":\"manifest\",\"protocol\":\"2.0\",\"version\":1,\"sensors\":[{\"id\":\"nrf52840:0123456789abcdef\",\"name\":\"Fixture\"}],\"collections\":[]}");
    json_object_set_new(reply,"request_id",json_string(x.query_id));
    query_receive(&x,reply);json_decref(reply);query_manifest_step(&x);assert(query_metadata==1);
    history_method(&x,NULL,3,args);
    query_transport.status.phase=WSJ_RECONNECTING;query_poll(&x,0);
    assert(query_connected==0&&x.query_kind==QUERY_NONE&&x.phase==WSJ_CONNECTED);
    destroy(&x);for(unsigned i=0;i<nsend;i++)json_decref(sent[i]);
    for(unsigned i=0;i<nsym;i++)free((void *)symbols_table[i].s_name);
    puts("Adapter handshake, ACK gating, collection revision, history isolation and reconnect passed.");
}
