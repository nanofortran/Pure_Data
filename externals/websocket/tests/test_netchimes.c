#include "netchimes_protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static json_t *parse(const char *s) { json_t *v=json_loads(s,0,NULL);assert(v);return v; }
int main(void)
{
    json_t *m=parse("{\"type\":\"manifest\",\"protocol\":\"2.0\",\"version\":1,\"sensors\":[{\"id\":\"nrf52840:0123456789abcdef\",\"name\":\"Buffalo\",\"latitude\":42.88,\"longitude\":-78.87}],\"collections\":[{\"id\":\"buffalo\",\"name\":\"Buffalo\",\"category\":\"place\",\"members\":[\"nrf52840:0123456789abcdef\"]}]}");
    assert(nc_manifest_ok(m));
    const json_t *ids=nc_members(m,"buffalo");assert(ids&&json_array_size(ids)==1);
    assert(!nc_members(m,"unknown"));
    json_t *ch=parse("[\"wind\",\"heartbeat\"]");
    assert(nc_channels_ok(ch)&&nc_sensors_ok(ids,512,1));
    json_t *s=nc_subscribe("s1",ids,ch);
    assert(json_equal(json_object_get(s,"sensors"),ids)&&json_equal(json_object_get(s,"channels"),ch));
    assert(!strcmp(json_string_value(json_object_get(s,"mode")),"set"));
    json_decref(s);json_decref(ch);
    json_t *w=parse("{\"type\":\"event\",\"kind\":\"wind\",\"received_at\":\"2026-12-26T17:30:00.000Z\",\"data\":[\"nrf52840:0123456789abcdef\",3,9.2,79,97.22,3.84]}");
    assert(nc_event(w)==NC_WIND);
    json_t *h=json_deep_copy(w);
    json_object_set_new(h,"kind",json_string("heartbeat"));
    json_array_set_new(json_object_get(h,"data"),1,json_null());
    assert(nc_event(h)==NC_HEARTBEAT);
    json_t *latest=json_pack("{s:s,s:[{s:s,s:O}]}","type","latest","readings",
        "sensor_id","nrf52840:0123456789abcdef","observation",w);
    assert(nc_latest_ok(latest,ids));
    assert(nc_event(latest)==NC_INVALID);
    json_array_set_new(json_object_get(w,"data"),1,json_integer(7));
    assert(nc_event(w)==NC_INVALID&&!nc_latest_ok(latest,ids));
    json_array_set_new(json_object_get(w,"data"),1,json_integer(3));
    json_t *channels=parse("[\"wind\",\"heartbeat\"]");
    json_t *request=nc_history_request("h1",ids,channels,100);
    assert(request&&json_integer_value(json_object_get(request,"limit"))==100);
    assert(!nc_history_request("h1",ids,channels,101));
    json_t *hist=json_pack("{s:s,s:i,s:O,s:[{s:s,s:[O,O]}]}", "type","history","limit",100,
        "channels",channels,"readings","sensor_id","nrf52840:0123456789abcdef","observations",w,h);
    assert(nc_history_ok(hist,ids,channels,100));assert(nc_event(hist)==NC_INVALID);
    json_t *windonly=parse("[\"wind\"]");
    assert(!nc_history_ok(hist,ids,windonly,100));
    json_object_set_new(w,"received_at",json_string("2027-01-01T00:00:00.000Z"));
    assert(!nc_history_ok(hist,ids,channels,100)); /* chronological validation */
    json_decref(windonly);json_decref(hist);json_decref(request);json_decref(channels);
    json_decref(latest);json_decref(w);json_decref(h);
    json_t *no=parse("[\"*\",\"nrf52840:0123456789abcdef\"]");
    assert(!nc_sensors_ok(no,512,1));json_decref(no);
    json_decref(m);
    puts("netChimes manifest, subscription construction, validated events and historical isolation passed.");
}
