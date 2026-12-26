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
    wsj_client *client;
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
    wsj_destroy(x->client);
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
}
