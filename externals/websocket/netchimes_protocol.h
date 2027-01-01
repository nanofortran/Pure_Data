#ifndef NETCHIMES_PROTOCOL_H
#define NETCHIMES_PROTOCOL_H
#include <jansson.h>

#define NC_MAX_SENSORS 512
#define NC_MAX_LATEST 16
#define NC_MAX_HISTORY_SENSORS 4
#define NC_MAX_HISTORY_LIMIT 100
#define NC_MAX_COLLECTIONS 512
#define NC_MAX_REGISTRY 4096
#define NC_PROTOCOL "netchimes.v2"
#define NC_URL "wss://mediatedspaces.net:7778/"
#define NC_QUERY_PROTOCOL "netchimes.query.v2"
#define NC_QUERY_URL "wss://mediatedspaces.net:7779/"

typedef enum { NC_INVALID, NC_WIND, NC_HEARTBEAT, NC_SERENDIPITY } nc_event_kind;
int nc_string(const json_t *v, size_t max);
int nc_sensor_id(const json_t *v);
int nc_channels_ok(const json_t *a);
int nc_sensors_ok(const json_t *a, size_t max, int wildcard);
int nc_manifest_ok(const json_t *m);
const json_t *nc_members(const json_t *manifest, const char *collection);
json_t *nc_request(const char *request, const char *id, const json_t *sensors);
json_t *nc_subscribe(const char *id, const json_t *sensors, const json_t *channels);
nc_event_kind nc_event(const json_t *m);
int nc_latest_ok(const json_t *m, const json_t *ids);
int nc_history_channels_ok(const json_t *a);
json_t *nc_history_request(const char *id,const json_t *sensors,const json_t *channels,int limit);
int nc_history_ok(const json_t *m,const json_t *ids,const json_t *channels,int limit);
#endif
