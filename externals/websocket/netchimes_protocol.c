#include "netchimes_protocol.h"
#include <string.h>
#include <math.h>

int nc_string(const json_t *v, size_t max)
{
    return json_is_string(v) && json_string_length(v)>0 &&
        json_string_length(v)<=max && json_string_length(v)==strlen(json_string_value(v));
}
static int lower(char c) { return c>='a' && c<='z'; }
static int digit(char c) { return c>='0' && c<='9'; }
static int alnum_ascii(char c) { return lower(c)||digit(c)||(c>='A'&&c<='Z'); }
int nc_sensor_id(const json_t *v)
{
    if (!nc_string(v,97)) return 0;
    const char *s=json_string_value(v), *colon=strchr(s,':');
    if (!colon || colon==s || colon-s>32 || !lower(*s)) return 0;
    if (colon-s==8 && !strncmp(s,"nrf52840",8)) {
        if (strlen(colon+1)!=16) return 0;
        for (const char *p=colon+1;*p;p++)
            if (!digit(*p)&&!(*p>='a'&&*p<='f')) return 0;
        return 1;
    }
    for (const char *p=s;p<colon;p++)
        if (!lower(*p)&&!digit(*p)&&*p!='_'&&*p!='-') return 0;
    if (!alnum_ascii(colon[1]) || strlen(colon+1)>64) return 0;
    for (const char *p=colon+1;*p;p++)
        if (!alnum_ascii(*p)&&*p!='.'&&*p!='_'&&*p!='-') return 0;
    return 1;
}
static int eq(const json_t *v, const char *str)
{
    return nc_string(v,128)&&!strcmp(json_string_value(v),str);
}
static int unique_array(const json_t *a)
{
    for (size_t i=0;i<json_array_size(a);i++)
        for (size_t j=0;j<i;j++)
            if (json_equal(json_array_get(a,i),json_array_get(a,j))) return 0;
    return 1;
}
int nc_channels_ok(const json_t *a)
{
    if (!json_is_array(a)||json_array_size(a)>3||!unique_array(a)) return 0;
    for (size_t i=0;i<json_array_size(a);i++) {
        const json_t *v=json_array_get(a,i);
        if (!eq(v,"wind")&&!eq(v,"heartbeat")&&!eq(v,"serendipity")) return 0;
    }
    return 1;
}
int nc_sensors_ok(const json_t *a, size_t max, int wildcard)
{
    if (!json_is_array(a)||json_array_size(a)>max) return 0;
    if (wildcard && json_array_size(a)==1 && eq(json_array_get(a,0),"*")) return 1;
    for (size_t i=0;i<json_array_size(a);i++)
        if (!nc_sensor_id(json_array_get(a,i))) return 0;
    return 1;
}
int nc_manifest_ok(const json_t *m)
{
    if (!json_is_object(m)||!eq(json_object_get(m,"type"),"manifest")||
        !eq(json_object_get(m,"protocol"),"2.0")||
        !json_is_integer(json_object_get(m,"version"))) return 0;
    const json_t *s=json_object_get(m,"sensors"), *c=json_object_get(m,"collections");
    if (!json_is_array(s)||json_array_size(s)>NC_MAX_REGISTRY||
        !json_is_array(c)||json_array_size(c)>NC_MAX_COLLECTIONS) return 0;
    for (size_t i=0;i<json_array_size(s);i++) {
        const json_t *v=json_array_get(s,i);
        if (!nc_sensor_id(json_object_get(v,"id"))||
            !nc_string(json_object_get(v,"name"),1024)) return 0;
        const json_t *lat=json_object_get(v,"latitude"),*lon=json_object_get(v,"longitude");
        if ((lat||lon) && (!json_is_number(lat)||!json_is_number(lon)||
            fabs(json_number_value(lat))>90||fabs(json_number_value(lon))>180)) return 0;
    }
    for (size_t i=0;i<json_array_size(c);i++) {
        const json_t *v=json_array_get(c,i);
        if (!nc_string(json_object_get(v,"id"),64)||
            !nc_string(json_object_get(v,"name"),1024)||
            !nc_string(json_object_get(v,"category"),1024)||
            !nc_sensors_ok(json_object_get(v,"members"),NC_MAX_REGISTRY,0)) return 0;
    }
    return 1;
}
const json_t *nc_members(const json_t *manifest, const char *collection)
{
    const json_t *c=json_object_get(manifest,"collections");
    for (size_t i=0;i<json_array_size(c);i++) {
        const json_t *v=json_array_get(c,i);
        if (eq(json_object_get(v,"id"),collection)) return json_object_get(v,"members");
    }
    return NULL;
}
json_t *nc_request(const char *request, const char *id, const json_t *sensors)
{
    if (sensors) return json_pack("{s:s,s:s,s:s,s:O}","type","request","request",request,
        "request_id",id,"sensors",sensors);
    return json_pack("{s:s,s:s,s:s}","type","request","request",request,"request_id",id);
}
json_t *nc_subscribe(const char *id, const json_t *sensors, const json_t *channels)
{
    return json_pack("{s:s,s:s,s:s,s:O,s:O}","type","subscribe","mode","set",
        "request_id",id,"sensors",sensors,"channels",channels);
}
nc_event_kind nc_event(const json_t *m)
{
    if (!json_is_object(m)||!nc_string(json_object_get(m,"received_at"),64)) return NC_INVALID;
    if (eq(json_object_get(m,"type"),"serendipity")) return NC_SERENDIPITY;
    if (!eq(json_object_get(m,"type"),"event")) return NC_INVALID;
    const json_t *a=json_object_get(m,"data");
    if (!json_is_array(a)||json_array_size(a)!=6||!nc_sensor_id(json_array_get(a,0))) return NC_INVALID;
    for (size_t i=2;i<6;i++)
        if (!json_is_number(json_array_get(a,i))||!isfinite(json_number_value(json_array_get(a,i)))) return NC_INVALID;
    const json_t *kind=json_object_get(m,"kind"),*chime=json_array_get(a,1);
    if (eq(kind,"heartbeat")&&json_is_null(chime)) return NC_HEARTBEAT;
    if (eq(kind,"wind")&&json_is_integer(chime)&&json_integer_value(chime)>=1&&json_integer_value(chime)<=6)
        return NC_WIND;
    return NC_INVALID;
}
int nc_latest_ok(const json_t *m, const json_t *ids)
{
    const json_t *rows=json_object_get(m,"readings");
    if (!eq(json_object_get(m,"type"),"latest")||!json_is_array(rows)||
        json_array_size(rows)!=json_array_size(ids)) return 0;
    for (size_t i=0;i<json_array_size(rows);i++) {
        const json_t *row=json_array_get(rows,i),*id=json_object_get(row,"sensor_id"),
            *o=json_object_get(row,"observation");
        if (!json_equal(id,json_array_get(ids,i))) return 0;
        if (json_is_null(o)) continue;
        nc_event_kind k=nc_event(o);
        if ((k!=NC_WIND&&k!=NC_HEARTBEAT)||
            !json_equal(id,json_array_get(json_object_get(o,"data"),0))) return 0;
    }
    return 1;
}

int nc_history_channels_ok(const json_t *a)
{
    if(!json_is_array(a)||json_array_size(a)<1||json_array_size(a)>2||!unique_array(a))return 0;
    for(size_t i=0;i<json_array_size(a);i++)
        if(!eq(json_array_get(a,i),"wind")&&!eq(json_array_get(a,i),"heartbeat"))return 0;
    return 1;
}
json_t *nc_history_request(const char *id,const json_t *sensors,const json_t *channels,int limit)
{
    if(!nc_sensors_ok(sensors,NC_MAX_HISTORY_SENSORS,0)||!json_array_size(sensors)||
        !unique_array(sensors)||!nc_history_channels_ok(channels)||limit<1||limit>NC_MAX_HISTORY_LIMIT)
        return NULL;
    return json_pack("{s:s,s:s,s:s,s:O,s:O,s:i}",
        "type","request","request","history","request_id",id,
        "sensors",sensors,"channels",channels,"limit",limit);
}
int nc_history_ok(const json_t *m,const json_t *ids,const json_t *channels,int limit)
{
    if(!eq(json_object_get(m,"type"),"history")||
        !json_is_integer(json_object_get(m,"limit"))||
        json_integer_value(json_object_get(m,"limit"))!=limit||
        !json_equal(json_object_get(m,"channels"),channels))return 0;
    const json_t *rows=json_object_get(m,"readings");
    if(!json_is_array(rows)||json_array_size(rows)!=json_array_size(ids))return 0;
    for(size_t i=0;i<json_array_size(rows);i++){
        const json_t *r=json_array_get(rows,i),*id=json_object_get(r,"sensor_id"),
            *obs=json_object_get(r,"observations");
        if(!json_equal(id,json_array_get(ids,i))||!json_is_array(obs)||json_array_size(obs)>(size_t)limit)return 0;
        const char *previous=NULL;
        for(size_t j=0;j<json_array_size(obs);j++){
            const json_t *o=json_array_get(obs,j),*data=json_object_get(o,"data");
            nc_event_kind k=nc_event(o);
            if((k!=NC_WIND&&k!=NC_HEARTBEAT)||!json_equal(id,json_array_get(data,0)))return 0;
            int allowed=0;
            for(size_t c=0;c<json_array_size(channels);c++)
                if(eq(json_array_get(channels,c),k==NC_WIND?"wind":"heartbeat"))allowed=1;
            if(!allowed)return 0;
            const char *stamp=json_string_value(json_object_get(o,"received_at"));
            if(previous&&strcmp(previous,stamp)>0)return 0;
            previous=stamp;
        }
    }
    return 1;
}
