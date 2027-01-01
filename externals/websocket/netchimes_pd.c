/* Protocol-aware adapter used by the Pd [netchimes] abstraction.
   Network I/O and JSON parsing use the same worker as generic wsjson. */
#include "m_pd.h"
#include "ws_client.h"
#include "netchimes_protocol.h"
#include <math.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    t_object object;
    wsj_client *client,*query_client;
    t_clock *clock;
    t_outlet *wind,*heartbeat,*serendipity,*status;
    json_t *sensors,*channels,*manifest,*sent_sensors,*sent_channels,*latest_ids;
    char collection[65], manifest_id[48], subscribe_id[48], latest_id[48];
    unsigned sequence, connection, error_serial;
    int phase, enabled, subscribed, timestamps;
    int manifest_ticks, subscribe_ticks, latest_ticks;
    int dump_requested,dumping;
    size_t dump_sensor,dump_collection,dump_member;
    int dump_header;
    json_int_t announced;
    /* Independent query connection; it never changes live subscriptions. */
    int query_phase,query_enabled,query_ticks,query_kind,query_limit;
    unsigned query_connection,query_error_serial;
    char query_id[48];
    json_t *query_ids,*query_channels,*query_manifest;
    size_t query_sensor,query_collection,query_member;
    int query_header;

} t_nc;
static t_class *nc_class;

static const char *str(const json_t *v) { return json_is_string(v)?json_string_value(v):""; }
static int eq(const json_t *v,const char *s) { return json_is_string(v)&&!strcmp(str(v),s); }
static void sym(t_atom *a,const char *s) { SETSYMBOL(a,gensym(s)); }
static void scalar(t_atom *a,const json_t *v)
{
    if (json_is_number(v)) {
        double value=json_number_value(v);
        if (sizeof(t_float)==sizeof(float) && fabs(value)>FLT_MAX) {
            char b[64];snprintf(b,sizeof(b),"%.17g",value);sym(a,b);
        } else SETFLOAT(a,(t_float)value);
    } else sym(a,json_is_null(v)||!v?"null":str(v));
}
static void out(t_nc *x,const char *s,int n,t_atom *a) { outlet_anything(x->status,gensym(s),n,a); }
static void number(t_nc *x,const char *s,t_float f) { t_atom a;SETFLOAT(&a,f);out(x,s,1,&a); }
static void symbol(t_nc *x,const char *s,const char *v) { t_atom a;sym(&a,v);out(x,s,1,&a); }
static void err(t_nc *x,const char *s) { symbol(x,"error",s); }
static void ready(t_nc *x,int yes)
{
    if (x->subscribed!=yes) { x->subscribed=yes;number(x,"subscribed",yes); }
}
static void replace(json_t **dst,json_t *value)
{
    if (*dst) json_decref(*dst);
    *dst=value;
}
static void next(t_nc *x,char *buf,const char *prefix)
{ snprintf(buf,48,"%s-%u",prefix,++x->sequence); }
static int send_request(t_nc *x,json_t *obj)
{
    if (!obj) { err(x,"out_of_memory");return 0; }
    char *text=json_dumps(obj,JSON_COMPACT);
    json_decref(obj);
    if (!text) { err(x,"json_encode");return 0; }
    int rc=wsj_send(x->client,text,strlen(text));free(text);
    if (rc!=1) { err(x,rc==-1?"not_connected":rc==-2?"send_queue_full":"send_failed");return 0; }
    return 1;
}
static void reset_session(t_nc *x)
{
    ready(x,0);
    x->manifest_id[0]=x->subscribe_id[0]=x->latest_id[0]=0;
    x->manifest_ticks=x->subscribe_ticks=x->latest_ticks=0;
    x->announced=-1;
    x->dumping=0;
    replace(&x->manifest,NULL);replace(&x->sent_sensors,NULL);
    replace(&x->sent_channels,NULL);replace(&x->latest_ids,NULL);
}
static void request_manifest(t_nc *x)
{
    if (x->phase!=WSJ_CONNECTED||x->manifest_id[0]) return;
    next(x,x->manifest_id,"manifest");
    if (!send_request(x,nc_request("manifest",x->manifest_id,NULL))) x->manifest_id[0]=0;
    x->manifest_ticks=0;
}
/* Resolve collections client-side. Empty/missing/oversized collections never
   silently fall back to wildcard. The server's explicit limit is 512 IDs. */
static void subscribe(t_nc *x,int force)
{
    if (x->phase!=WSJ_CONNECTED) return;
    const json_t *wanted=x->sensors;
    json_t *empty=NULL;
    if (x->collection[0]) {
        if (!x->manifest) { x->subscribe_id[0]=0;ready(x,0);request_manifest(x);return; }
        wanted=nc_members(x->manifest,x->collection);
        if (!wanted||json_array_size(wanted)>NC_MAX_SENSORS) {
            err(x,wanted?"collection_too_large":"unknown_collection");
            empty=json_array();wanted=empty;
            if (!wanted) return;
        }
    }
    if (!force && x->sent_sensors && json_equal(wanted,x->sent_sensors) &&
        json_equal(x->channels,x->sent_channels) && (x->subscribed||x->subscribe_id[0])) {
        if (empty) json_decref(empty);
        return;
    }
    ready(x,0);
    next(x,x->subscribe_id,"sub");
    int ok=send_request(x,nc_subscribe(x->subscribe_id,wanted,x->channels));
    if (ok) {
        replace(&x->sent_sensors,json_incref((json_t *)wanted));
        replace(&x->sent_channels,json_incref(x->channels));
        x->subscribe_ticks=0;
    } else x->subscribe_id[0]=0;
    if (empty) json_decref(empty);
}
static void manifest_summary(t_nc *x)
{
    t_atom a[3];
    SETFLOAT(a,(t_float)json_integer_value(json_object_get(x->manifest,"version")));
    SETFLOAT(a+1,(t_float)json_array_size(json_object_get(x->manifest,"sensors")));
    SETFLOAT(a+2,(t_float)json_array_size(json_object_get(x->manifest,"collections")));
    out(x,"manifest",3,a);
}
static void dump_start(t_nc *x)
{
    x->dumping=1;x->dump_requested=0;x->dump_sensor=x->dump_collection=x->dump_member=0;x->dump_header=0;
}
/* Bounded metadata emission; discovery cannot dump thousands of Pd messages
   into a single scheduler tick. Rows are emitted on the right outlet. */
static void dump_step(t_nc *x)
{
    if (!x->dumping||!x->manifest) return;
    json_t *snapshot=json_incref(x->manifest);
    const json_t *s=json_object_get(snapshot,"sensors"),*c=json_object_get(snapshot,"collections");
    for (int i=0;i<16 && x->dumping && x->manifest==snapshot;i++) {
        t_atom a[4];
        if (x->dump_sensor<json_array_size(s)) {
            const json_t *v=json_array_get(s,x->dump_sensor++);
            sym(a,str(json_object_get(v,"id")));sym(a+1,str(json_object_get(v,"name")));
            scalar(a+2,json_object_get(v,"latitude"));scalar(a+3,json_object_get(v,"longitude"));
            out(x,"sensor",4,a);
        } else if (x->dump_collection<json_array_size(c)) {
            const json_t *v=json_array_get(c,x->dump_collection),*members=json_object_get(v,"members");
            sym(a,str(json_object_get(v,"id")));
            if (!x->dump_header) {
                sym(a+1,str(json_object_get(v,"name")));sym(a+2,str(json_object_get(v,"category")));
                out(x,"collection",3,a);x->dump_header=1;
            } else if (x->dump_member<json_array_size(members)) {
                sym(a+1,str(json_array_get(members,x->dump_member++)));out(x,"member",2,a);
            } else { x->dump_collection++;x->dump_member=0;x->dump_header=0; }
        } else {
            x->dumping=0;out(x,"manifest_end",0,NULL);break;
        }
    }
    json_decref(snapshot);
}
static void emit_event(t_nc *x,const json_t *m,nc_event_kind kind)
{
    if (!x->subscribed) return;
    const char *channel=kind==NC_WIND?"wind":kind==NC_HEARTBEAT?"heartbeat":"serendipity";
    int allowed=0;
    for (size_t i=0;i<json_array_size(x->sent_channels);i++)
        if (eq(json_array_get(x->sent_channels,i),channel)) allowed=1;
    if (!allowed) return;
    if (kind==NC_SERENDIPITY) {
        if (x->timestamps) outlet_symbol(x->serendipity,gensym(str(json_object_get(m,"received_at"))));
        else outlet_bang(x->serendipity);
        return;
    }
    const json_t *data=json_object_get(m,"data"),*id=json_array_get(data,0);
    allowed=0;
    for (size_t i=0;i<json_array_size(x->sent_sensors);i++)
        if (eq(json_array_get(x->sent_sensors,i),"*")||json_equal(json_array_get(x->sent_sensors,i),id)) allowed=1;
    if (!allowed) return;
    t_atom a[7];
    for (int i=0;i<6;i++) scalar(a+i,json_array_get(data,i));
    if (x->timestamps) sym(a+6,str(json_object_get(m,"received_at")));
    outlet_list(kind==NC_WIND?x->wind:x->heartbeat,&s_list,x->timestamps?7:6,a);
}
static void latest(t_nc *x,const json_t *m)
{
    int valid=nc_latest_ok(m,x->latest_ids);replace(&x->latest_ids,NULL);
    if (!valid) { err(x,"invalid_latest_reply");return; }
    const json_t *rows=json_object_get(m,"readings");
    for (size_t i=0;i<json_array_size(rows);i++) {
        const json_t *r=json_array_get(rows,i),*o=json_object_get(r,"observation");
        t_atom a[8];sym(a,str(json_object_get(r,"sensor_id")));
        if (json_is_null(o)) {sym(a+1,"none");out(x,"latest",2,a);continue;}
        sym(a+1,str(json_object_get(o,"kind")));
        const json_t *data=json_object_get(o,"data");
        for (int j=1;j<6;j++) scalar(a+j+1,json_array_get(data,j));
        sym(a+7,str(json_object_get(o,"received_at")));out(x,"latest",8,a);
    }
}
static void receive(t_nc *x,const json_t *m)
{
    const json_t *type=json_object_get(m,"type"),*rid=json_object_get(m,"request_id");
    if (eq(type,"manifest")&&x->manifest_id[0]&&eq(rid,x->manifest_id)) {
        x->manifest_id[0]=0;
        if (!nc_manifest_ok(m)) {err(x,"invalid_manifest");return;}
        replace(&x->manifest,json_incref((json_t *)m));
        manifest_summary(x);
        if (x->dump_requested||x->dumping) dump_start(x);
        if (x->collection[0]) subscribe(x,0);
        if (x->announced>json_integer_value(json_object_get(m,"version"))) request_manifest(x);
    } else if (eq(type,"manifest_updated")) {
        const json_t *v=json_object_get(m,"version");
        if (json_is_integer(v)) {
            json_int_t rev=json_integer_value(v);
            if (rev>x->announced) x->announced=rev;
            if (!x->manifest||rev>json_integer_value(json_object_get(x->manifest,"version"))) request_manifest(x);
        }
    } else if (eq(type,"subscriptions")&&x->subscribe_id[0]&&eq(rid,x->subscribe_id)) {
        x->subscribe_id[0]=0;
        if (json_equal(json_object_get(m,"sensors"),x->sent_sensors)&&
            json_equal(json_object_get(m,"channels"),x->sent_channels)) ready(x,1);
        else err(x,"subscription_mismatch");
    } else if (eq(type,"latest")&&x->latest_id[0]&&eq(rid,x->latest_id)) {
        x->latest_id[0]=0;latest(x,m);
    } else if (eq(type,"error")) {
        if (x->subscribe_id[0]&&eq(rid,x->subscribe_id)) {x->subscribe_id[0]=0;ready(x,0);}
        if (x->manifest_id[0]&&eq(rid,x->manifest_id)) {x->manifest_id[0]=0;x->dump_requested=0;}
        if (x->latest_id[0]&&eq(rid,x->latest_id)) {x->latest_id[0]=0;replace(&x->latest_ids,NULL);}
        const json_t *code=json_object_get(m,"code");
        err(x,nc_string(code,64)?str(code):"server_error");
    } else {
        nc_event_kind k=nc_event(m);
        if (k!=NC_INVALID) emit_event(x,m,k);
    }
}
static void poll(t_nc *x,int force)
{
    wsj_status s;wsj_get_status(x->client,&s);
    int fresh=s.phase==WSJ_CONNECTED&&x->connection!=s.connection_serial;
    if (fresh) x->connection=s.connection_serial;
    if (fresh|| (x->phase==WSJ_CONNECTED&&s.phase!=WSJ_CONNECTED)) reset_session(x);
    if (force||x->enabled!=s.enabled) {x->enabled=s.enabled;number(x,"enabled",s.enabled);}
    if (force||fresh||x->phase!=(int)s.phase) {
        x->phase=s.phase;symbol(x,"state",wsj_phase_name(s.phase));number(x,"connected",s.phase==WSJ_CONNECTED);
    }
    if (fresh) {
        request_manifest(x);
        if (!x->collection[0]) subscribe(x,1);
    }
    if (x->error_serial!=s.error_serial) {x->error_serial=s.error_serial;err(x,s.error);}
    if (force) {
        number(x,"subscribed",x->subscribed);number(x,"received",(t_float)s.received);
        number(x,"dropped",(t_float)s.dropped);number(x,"malformed",(t_float)s.malformed);
        number(x,"send_dropped",(t_float)s.send_dropped);number(x,"queued",s.queued);
    }
}
static void query_tick(t_nc *x);
static void tick(t_nc *x)
{
    poll(x,0);
    for (int i=0;i<16;i++) {
        wsj_event *e=wsj_pop(x->client);if(!e)break;
        if (e->error) err(x,e->error);
        else if (e->root&&x->phase==WSJ_CONNECTED) receive(x,e->root);
        /* Adapter debug summarizes message types rather than flooding Pd with
           a large manifest; generic wsjson retains original raw debug. */
        if (e->raw) post("netchimes: %s %lu bytes %s",e->outbound?"sent":"received",
            (unsigned long)e->raw_len,e->root?str(json_object_get(e->root,"type")):"");
        wsj_event_free(e);
    }
    dump_step(x);
    query_tick(x);
    if (x->manifest_id[0]&&++x->manifest_ticks>=1000) {x->manifest_id[0]=0;x->dump_requested=0;err(x,"manifest_timeout");}
    if (x->subscribe_id[0]&&++x->subscribe_ticks>=1000) {x->subscribe_id[0]=0;ready(x,0);err(x,"subscription_timeout");}
    if (x->latest_id[0]&&++x->latest_ticks>=500) {x->latest_id[0]=0;replace(&x->latest_ids,NULL);err(x,"latest_timeout");}
    clock_delay(x->clock,10);
}
static json_t *symbols(int argc,t_atom *argv,size_t max)
{
    if (argc<0||(size_t)argc>max) return NULL;
    json_t *a=json_array();if(!a)return NULL;
    for (int i=0;i<argc;i++) {
        if (argv[i].a_type!=A_SYMBOL) {json_decref(a);return NULL;}
        json_t *v=json_string(atom_getsymbol(argv+i)->s_name);
        if (!v) {json_decref(a);return NULL;}
        int present=0;
        for(size_t j=0;j<json_array_size(a);j++)if(json_equal(json_array_get(a,j),v))present=1;
        if (present) json_decref(v);
        else if(json_array_append_new(a,v)) {json_decref(a);return NULL;}
    }
    return a;
}

enum { QUERY_NONE, QUERY_HISTORY, QUERY_LATEST, QUERY_MANIFEST };
static void query_err(t_nc *x,const char *s){symbol(x,"query_error",s);}
static void query_clear(t_nc *x)
{
    x->query_id[0]=0;x->query_kind=QUERY_NONE;x->query_ticks=0;
    replace(&x->query_ids,NULL);replace(&x->query_channels,NULL);
}
static void query_reset(t_nc *x)
{
    query_clear(x);replace(&x->query_manifest,NULL);
}
static int query_ensure(t_nc *x)
{
    if(x->query_client)return 1;
    wsj_schema schema={.outlets=1,.document=1};
    x->query_client=wsj_new(&schema);
    if(!x->query_client||wsj_set_protocol(x->query_client,NC_QUERY_PROTOCOL)!=1||
       !wsj_server(x->query_client,NC_QUERY_URL)){
        wsj_destroy(x->query_client);x->query_client=NULL;query_err(x,"initialization_failed");return 0;
    }
    x->query_phase=x->query_enabled=-1;
    return 1;
}
static int query_send(t_nc *x,json_t *obj)
{
    if(!obj){query_err(x,"out_of_memory");return 0;}
    char *text=json_dumps(obj,JSON_COMPACT);json_decref(obj);
    if(!text){query_err(x,"json_encode");return 0;}
    int rc=wsj_send(x->query_client,text,strlen(text));free(text);
    if(rc!=1){query_err(x,rc==-1?"not_connected":rc==-2?"send_queue_full":"send_failed");return 0;}
    return 1;
}
static void query_connect(t_nc *x)
{if(query_ensure(x)&&!wsj_connect(x->query_client,NULL))query_err(x,"invalid_url");}
static void query_disconnect(t_nc *x)
{
    if(x->query_client)wsj_disconnect(x->query_client);
    query_reset(x);x->query_phase=WSJ_DISCONNECTING;number(x,"query_connected",0);
}
static void query_toggle(t_nc *x,t_float f)
{if(f==1)query_connect(x);else if(f==0)query_disconnect(x);else query_err(x,"invalid_toggle");}
static void query_server(t_nc *x,t_symbol *s)
{
    wsj_url u;
    if(!wsj_parse_url(s->s_name,&u)){query_err(x,"invalid_url");return;}
    if(!query_ensure(x))return;
    if(!wsj_server(x->query_client,s->s_name))query_err(x,"invalid_url");
    else{query_reset(x);x->query_phase=-1;x->query_connection=0;}
}
static void query_retry(t_nc *x,t_float f)
{
    if(!isfinite(f)||f<0.1||f>3600){query_err(x,"invalid_retry");return;}
    if(query_ensure(x))wsj_retry_ms(x->query_client,(unsigned)(f*1000));
}
static void query_reconnect(t_nc *x,t_float f){if(query_ensure(x))wsj_reconnect(x->query_client,f!=0);}
static void query_debug(t_nc *x,t_float f){if(query_ensure(x))wsj_debug(x->query_client,f!=0);}
static void query_cafile(t_nc *x,t_symbol *s)
{if(query_ensure(x)&&wsj_set_cafile(x->query_client,s->s_name)!=1)query_err(x,"cafile_requires_disconnect");}
static int query_available(t_nc *x)
{
    if(!x->query_client||x->query_phase!=WSJ_CONNECTED){query_err(x,"not_connected");return 0;}
    if(x->query_kind!=QUERY_NONE||x->query_manifest){query_err(x,"request_pending");return 0;}
    return 1;
}
/* history LIMIT wind|heartbeat|both ID [ID ...] */
static void history_method(t_nc *x,t_symbol *s,int argc,t_atom *argv)
{
    (void)s;
    if(argc<3||argv[0].a_type!=A_FLOAT||argv[1].a_type!=A_SYMBOL){
        query_err(x,"invalid_history_arguments");return;
    }
    double limit=atom_getfloat(argv);
    if(!isfinite(limit)||limit<1||limit>NC_MAX_HISTORY_LIMIT||floor(limit)!=limit){
        query_err(x,"invalid_history_limit");return;
    }
    const char *channel=atom_getsymbol(argv+1)->s_name;
    json_t *channels=NULL;
    if(!strcmp(channel,"both"))channels=json_pack("[s,s]","wind","heartbeat");
    else if(!strcmp(channel,"wind")||!strcmp(channel,"heartbeat"))channels=json_pack("[s]",channel);
    else{query_err(x,"invalid_history_channels");return;}
    json_t *ids=symbols(argc-2,argv+2,NC_MAX_HISTORY_SENSORS);
    if(!ids||!json_array_size(ids)||!nc_sensors_ok(ids,NC_MAX_HISTORY_SENSORS,0)||!channels){
        if(ids)json_decref(ids);
        if(channels)json_decref(channels);
        query_err(x,"invalid_history_sensors");return;
    }
    if(!query_available(x)){json_decref(ids);json_decref(channels);return;}
    next(x,x->query_id,"hist");
    if(query_send(x,nc_history_request(x->query_id,ids,channels,(int)limit))){
        x->query_kind=QUERY_HISTORY;x->query_limit=(int)limit;x->query_ticks=0;
        replace(&x->query_ids,ids);replace(&x->query_channels,channels);
    }else{x->query_id[0]=0;json_decref(ids);json_decref(channels);}
}
static void query_latest_method(t_nc *x,t_symbol *s,int argc,t_atom *argv)
{
    (void)s;json_t *ids=symbols(argc,argv,NC_MAX_LATEST);
    if(!ids||!json_array_size(ids)||!nc_sensors_ok(ids,NC_MAX_LATEST,0)){
        if(ids)json_decref(ids);
        query_err(x,"invalid_latest_sensors");return;
    }
    if(!query_available(x)){json_decref(ids);return;}
    next(x,x->query_id,"qlatest");
    if(query_send(x,nc_request("latest",x->query_id,ids))){
        x->query_kind=QUERY_LATEST;x->query_ticks=0;replace(&x->query_ids,ids);
    }else{x->query_id[0]=0;json_decref(ids);}
}
static void query_manifest_method(t_nc *x)
{
    if(!query_available(x))return;
    next(x,x->query_id,"qmanifest");
    if(query_send(x,nc_request("manifest",x->query_id,NULL))){
        x->query_kind=QUERY_MANIFEST;x->query_ticks=0;
    }else x->query_id[0]=0;
}
static void history_rows(t_nc *x,const json_t *m)
{
    /* One bounded full-data message and one atomic compact strike message
       per sensor. Neither reaches any live event outlet. */
    const json_t *rows=json_object_get(m,"readings");
    for(size_t i=0;i<json_array_size(rows);i++){
        const json_t *r=json_array_get(rows,i),*obs=json_object_get(r,"observations");
        const char *id=str(json_object_get(r,"sensor_id")),*stamp="--";
        t_atom full[2+7*NC_MAX_HISTORY_LIMIT],strikes[3+NC_MAX_HISTORY_LIMIT];
        int n=(int)json_array_size(obs),nw=0;
        sym(full,id);SETFLOAT(full+1,n);sym(strikes,id);
        for(int j=0;j<n;j++){
            const json_t *o=json_array_get(obs,j),*data=json_object_get(o,"data");
            t_atom *a=full+2+7*j;
            sym(a,str(json_object_get(o,"kind")));
            for(int k=1;k<6;k++)scalar(a+k,json_array_get(data,k));
            sym(a+6,str(json_object_get(o,"received_at")));
            if(nc_event(o)==NC_WIND){
                scalar(strikes+3+nw++,json_array_get(data,1));
                stamp=str(json_object_get(o,"received_at"));
            }
        }
        sym(strikes+1,stamp);SETFLOAT(strikes+2,nw);
        out(x,"history",2+7*n,full);
        out(x,"history_strikes",3+nw,strikes);
    }
    out(x,"history_end",0,NULL);
}
static void query_latest_rows(t_nc *x,const json_t *m)
{
    const json_t *rows=json_object_get(m,"readings");
    for(size_t i=0;i<json_array_size(rows);i++){
        const json_t *r=json_array_get(rows,i),*o=json_object_get(r,"observation");
        t_atom a[8];sym(a,str(json_object_get(r,"sensor_id")));
        if(json_is_null(o)){sym(a+1,"none");out(x,"query_latest",2,a);continue;}
        sym(a+1,str(json_object_get(o,"kind")));
        const json_t *data=json_object_get(o,"data");
        for(int j=1;j<6;j++)scalar(a+j+1,json_array_get(data,j));
        sym(a+7,str(json_object_get(o,"received_at")));out(x,"query_latest",8,a);
    }
}
static void query_manifest_step(t_nc *x)
{
    if(!x->query_manifest)return;
    json_t *snap=json_incref(x->query_manifest);
    const json_t *s=json_object_get(snap,"sensors"),*c=json_object_get(snap,"collections");
    for(int j=0;j<16&&x->query_manifest==snap;j++){
        t_atom a[4];
        if(x->query_sensor<json_array_size(s)){
            const json_t *v=json_array_get(s,x->query_sensor++);
            sym(a,str(json_object_get(v,"id")));sym(a+1,str(json_object_get(v,"name")));
            scalar(a+2,json_object_get(v,"latitude"));scalar(a+3,json_object_get(v,"longitude"));
            out(x,"query_sensor",4,a);
        }else if(x->query_collection<json_array_size(c)){
            const json_t *v=json_array_get(c,x->query_collection),*members=json_object_get(v,"members");
            sym(a,str(json_object_get(v,"id")));
            if(!x->query_header){sym(a+1,str(json_object_get(v,"name")));sym(a+2,str(json_object_get(v,"category")));
                x->query_header=1;out(x,"query_collection",3,a);
            }else if(x->query_member<json_array_size(members)){
                sym(a+1,str(json_array_get(members,x->query_member++)));out(x,"query_member",2,a);
            }else{x->query_collection++;x->query_member=0;x->query_header=0;}
        }else{replace(&x->query_manifest,NULL);out(x,"query_manifest_end",0,NULL);break;}
    }
    json_decref(snap);
}
static void query_receive(t_nc *x,const json_t *m)
{
    const json_t *rid=json_object_get(m,"request_id"),*type=json_object_get(m,"type");
    if(!x->query_id[0]||!eq(rid,x->query_id))return;
    if(eq(type,"error")){
        const json_t *code=json_object_get(m,"code");query_clear(x);
        query_err(x,nc_string(code,64)?str(code):"server_error");return;
    }
    int kind=x->query_kind;
    int valid=kind==QUERY_HISTORY?nc_history_ok(m,x->query_ids,x->query_channels,x->query_limit):
        kind==QUERY_LATEST?nc_latest_ok(m,x->query_ids):kind==QUERY_MANIFEST?nc_manifest_ok(m):0;
    query_clear(x);
    if(!valid){query_err(x,"invalid_query_reply");return;}
    if(kind==QUERY_HISTORY)history_rows(x,m);
    else if(kind==QUERY_LATEST)query_latest_rows(x,m);
    else{
        replace(&x->query_manifest,json_incref((json_t*)m));
        x->query_sensor=x->query_collection=x->query_member=0;x->query_header=0;
        t_atom a[3];SETFLOAT(a,(t_float)json_integer_value(json_object_get(m,"version")));
        SETFLOAT(a+1,(t_float)json_array_size(json_object_get(m,"sensors")));
        SETFLOAT(a+2,(t_float)json_array_size(json_object_get(m,"collections")));
        out(x,"query_manifest",3,a);
    }
}
static void query_poll(t_nc *x,int force)
{
    if(!x->query_client){if(force)number(x,"query_connected",0);return;}
    wsj_status s;wsj_get_status(x->query_client,&s);
    int fresh=s.phase==WSJ_CONNECTED&&x->query_connection!=s.connection_serial;
    if(fresh)x->query_connection=s.connection_serial;
    if(fresh||(x->query_phase==WSJ_CONNECTED&&s.phase!=WSJ_CONNECTED))query_reset(x);
    if(force||x->query_enabled!=s.enabled){x->query_enabled=s.enabled;number(x,"query_enabled",s.enabled);}
    if(force||fresh||x->query_phase!=(int)s.phase){
        x->query_phase=s.phase;symbol(x,"query_state",wsj_phase_name(s.phase));
        number(x,"query_connected",s.phase==WSJ_CONNECTED);
    }
    if(x->query_error_serial!=s.error_serial){x->query_error_serial=s.error_serial;query_err(x,s.error);}
    if(force){number(x,"query_received",(t_float)s.received);number(x,"query_dropped",(t_float)s.dropped);}
}
static void query_status(t_nc *x){query_poll(x,1);}
static void query_tick(t_nc *x)
{
    if(!x->query_client)return;
    query_poll(x,0);
    for(int i=0;i<4;i++){
        wsj_event *e=wsj_pop(x->query_client);if(!e)break;
        if(e->error)query_err(x,e->error);
        else if(e->root&&x->query_phase==WSJ_CONNECTED)query_receive(x,e->root);
        if(e->raw)post("netchimes query: %s %lu bytes %s",e->outbound?"sent":"received",
            (unsigned long)e->raw_len,e->root?str(json_object_get(e->root,"type")):"");
        wsj_event_free(e);
    }
    query_manifest_step(x);
    if(x->query_id[0]&&++x->query_ticks>=500){query_clear(x);query_err(x,"query_timeout");}
}
static void subscribe_method(t_nc *x,t_symbol *s,int argc,t_atom *argv)
{
    (void)s;json_t *a=symbols(argc,argv,NC_MAX_SENSORS);
    if (!a||!nc_sensors_ok(a,NC_MAX_SENSORS,1)) {if(a)json_decref(a);err(x,"invalid_sensors");return;}
    x->collection[0]=0;replace(&x->sensors,a);subscribe(x,1);
}
static void collection_method(t_nc *x,t_symbol *s)
{
    size_t n=strlen(s->s_name);
    if(!n||n>64){err(x,"invalid_collection");return;}
    strcpy(x->collection,s->s_name);
    ready(x,0);subscribe(x,1);
}
static void channels_method(t_nc *x,t_symbol *s,int argc,t_atom *argv)
{
    (void)s;json_t *a=symbols(argc,argv,3);
    if(!a||!nc_channels_ok(a)){if(a)json_decref(a);err(x,"invalid_channels");return;}
    replace(&x->channels,a);subscribe(x,1);
}
static void manifest_method(t_nc *x)
{
    if(x->phase!=WSJ_CONNECTED){err(x,"not_connected");return;}
    x->dump_requested=1;request_manifest(x);
}
static void latest_method(t_nc *x,t_symbol *s,int argc,t_atom *argv)
{
    (void)s;json_t *a=symbols(argc,argv,NC_MAX_LATEST);
    if(!a||!json_array_size(a)||!nc_sensors_ok(a,NC_MAX_LATEST,0)){
        if(a)json_decref(a);
        err(x,"invalid_latest_sensors");return;}
    if(x->phase!=WSJ_CONNECTED){json_decref(a);err(x,"not_connected");return;}
    if(x->latest_id[0]){json_decref(a);err(x,"latest_pending");return;}
    next(x,x->latest_id,"latest");
    if(send_request(x,nc_request("latest",x->latest_id,a))) {replace(&x->latest_ids,a);x->latest_ticks=0;}
    else {x->latest_id[0]=0;json_decref(a);}
}
static void connection_on(t_nc *x) {if(!wsj_connect(x->client,NULL))err(x,"invalid_url");}
static void connection_off(t_nc *x) {wsj_disconnect(x->client);reset_session(x);x->phase=WSJ_DISCONNECTING;number(x,"connected",0);}
static void toggle(t_nc *x,t_float f) {if(f==1)connection_on(x);else if(f==0)connection_off(x);else err(x,"invalid_toggle");}
static void server(t_nc *x,t_symbol *s)
{
    wsj_url url;
    if(!wsj_parse_url(s->s_name,&url)||!wsj_server(x->client,s->s_name))err(x,"invalid_url");
    else {reset_session(x);x->phase=-1; /* refresh transport at next poll */ x->connection=0;}
}
static void retry(t_nc *x,t_float f)
{if(!isfinite(f)||f<0.1||f>3600)err(x,"invalid_retry");else wsj_retry_ms(x->client,(unsigned)(f*1000));}
static void reconnect(t_nc *x,t_float f) {wsj_reconnect(x->client,f!=0);}
static void debug(t_nc *x,t_float f) {wsj_debug(x->client,f!=0);}
static void timestamps(t_nc *x,t_float f) {x->timestamps=f!=0;}
static void cafile(t_nc *x,t_symbol *s) {if(wsj_set_cafile(x->client,s->s_name)!=1)err(x,"cafile_requires_disconnect");}
static void status(t_nc *x) {poll(x,1);}
static void destroy(t_nc *x)
{
    if(x->clock){clock_unset(x->clock);clock_free(x->clock);}
    wsj_destroy(x->client);wsj_destroy(x->query_client);
    query_reset(x);
    json_t *values[]={x->sensors,x->channels,x->manifest,x->sent_sensors,x->sent_channels,x->latest_ids};
    for(size_t i=0;i<sizeof(values)/sizeof(values[0]);i++)if(values[i])json_decref(values[i]);
}
void *nc_pd_new(void)
{
    t_nc *x=(t_nc *)pd_new(nc_class);
    /* Explicitly initialize the adapter fields, independently of Pd allocator. */
    memset((char *)x+sizeof(t_object),0,sizeof(*x)-sizeof(t_object));
    wsj_schema schema={.outlets=1,.document=1};
    x->client=wsj_new(&schema);
    x->sensors=json_pack("[s]","*");x->channels=json_pack("[s,s,s]","wind","heartbeat","serendipity");
    if(!x->client||!x->sensors||!x->channels||wsj_set_protocol(x->client,NC_PROTOCOL)!=1||
       !wsj_server(x->client,NC_URL)){pd_error(x,"netchimes: initialization failed");pd_free((t_pd *)x);return NULL;}
    x->wind=outlet_new(&x->object,&s_list);x->heartbeat=outlet_new(&x->object,&s_list);
    x->serendipity=outlet_new(&x->object,&s_anything);x->status=outlet_new(&x->object,&s_anything);
    x->phase=x->enabled=-1;x->announced=-1;x->clock=clock_new(x,(t_method)tick);
    clock_delay(x->clock,10);return x;
}
void nc_pd_setup(void)
{
    nc_class=class_new(gensym("wsjson_netchimes"),(t_newmethod)nc_pd_new,(t_method)destroy,
        sizeof(t_nc),CLASS_DEFAULT,0);
    class_addfloat(nc_class,(t_method)toggle);
    class_addmethod(nc_class,(t_method)connection_on,gensym("connect"),0);
    class_addmethod(nc_class,(t_method)connection_off,gensym("disconnect"),0);
    class_addmethod(nc_class,(t_method)server,gensym("server"),A_SYMBOL,0);
    class_addmethod(nc_class,(t_method)subscribe_method,gensym("subscribe"),A_GIMME,0);
    class_addmethod(nc_class,(t_method)collection_method,gensym("collection"),A_SYMBOL,0);
    class_addmethod(nc_class,(t_method)channels_method,gensym("channels"),A_GIMME,0);
    class_addmethod(nc_class,(t_method)manifest_method,gensym("manifest"),0);
    class_addmethod(nc_class,(t_method)latest_method,gensym("latest"),A_GIMME,0);
    class_addmethod(nc_class,(t_method)status,gensym("status"),0);
    class_addmethod(nc_class,(t_method)debug,gensym("debug"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)timestamps,gensym("timestamps"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)retry,gensym("reconnectrate"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)retry,gensym("retry"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)reconnect,gensym("reconnect"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)cafile,gensym("cafile"),A_DEFSYM,0);
    class_addmethod(nc_class,(t_method)query_connect,gensym("queryconnect"),0);
    class_addmethod(nc_class,(t_method)query_disconnect,gensym("querydisconnect"),0);
    class_addmethod(nc_class,(t_method)query_toggle,gensym("query"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)query_server,gensym("queryserver"),A_SYMBOL,0);
    class_addmethod(nc_class,(t_method)history_method,gensym("history"),A_GIMME,0);
    class_addmethod(nc_class,(t_method)query_latest_method,gensym("querylatest"),A_GIMME,0);
    class_addmethod(nc_class,(t_method)query_manifest_method,gensym("querymanifest"),0);
    class_addmethod(nc_class,(t_method)query_status,gensym("querystatus"),0);
    class_addmethod(nc_class,(t_method)query_retry,gensym("queryreconnectrate"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)query_reconnect,gensym("queryreconnect"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)query_debug,gensym("querydebug"),A_FLOAT,0);
    class_addmethod(nc_class,(t_method)query_cafile,gensym("querycafile"),A_DEFSYM,0);
}
