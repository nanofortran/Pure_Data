#ifndef WSJSON_CLIENT_H
#define WSJSON_CLIENT_H
#include <jansson.h>
#include <stdint.h>
#include <stddef.h>

#define WSJ_MAX_OUTLETS 64
#define WSJ_MAX_LIST 64
#define WSJ_MAX_KEY 127
#define WSJ_MAX_STRING 2048
#define WSJ_MAX_MESSAGE (512u * 1024u)
#define WSJ_MAX_SEND (64u * 1024u)
#define WSJ_QUEUE_BYTES (4u * 1024u * 1024u)
#define WSJ_MAX_PROTOCOL 127
#define WSJ_MAX_URL 2048
#define WSJ_QUEUE 128
#define WSJ_SEND_QUEUE 64
#define WSJ_DEFAULT_RETRY_MS 10000u

typedef struct wsj_client wsj_client;
typedef enum { WSJ_IDLE, WSJ_CONNECTING, WSJ_CONNECTED,
               WSJ_RECONNECTING, WSJ_DISCONNECTING, WSJ_ERROR } wsj_phase;
typedef enum { WSJ_SCALAR, WSJ_ARRAY, WSJ_INDEX, WSJ_LIST } wsj_mode;

typedef struct {
    char key[WSJ_MAX_KEY + 1];
    wsj_mode mode;
    unsigned number, first, width;
} wsj_selector;

typedef struct {
    wsj_selector selectors[WSJ_MAX_OUTLETS];
    unsigned count, outlets;
    int document; /* internal protocol adapter: deliver a parsed root */
} wsj_schema;

typedef struct {
    /* Sole owner of root. values point into root (borrowed). */
    json_t *root;
    const json_t *values[WSJ_MAX_OUTLETS];
    unsigned matched;
    const char *error; /* static category */
    int error_selector; /* index of declaration, or -1 */
    char *raw;          /* only captured when debug is enabled */
    size_t raw_len, wire_len;
    int outbound;
} wsj_event;

typedef struct {
    wsj_phase phase;
    int enabled, reconnect, debug;
    unsigned retry_ms;
    uint64_t received, matched, ignored, malformed, dropped, sent, send_dropped;
    unsigned queued, send_queued, error_serial, connection_serial;
    char error[64], detail[256];
} wsj_status;

typedef struct {
    char address[WSJ_MAX_URL], authority[WSJ_MAX_URL], path[WSJ_MAX_URL];
    int port, tls;
} wsj_url;

/* Parse a ws:// or wss:// URL (was:// is an alias for wss://). */
int wsj_parse_url(const char *url, wsj_url *out);

/* Add a creation argument: key, key:N, key[index], key:list. */
int wsj_add_selector(wsj_schema *schema, const char *arg);
wsj_event *wsj_decode(const char *text, size_t length, const wsj_schema *schema,
                      int debug);
void wsj_event_free(wsj_event *event);

wsj_client *wsj_new(const wsj_schema *schema);
void wsj_destroy(wsj_client *c);
int wsj_server(wsj_client *c, const char *url);
int wsj_connect(wsj_client *c, const char *url);
void wsj_disconnect(wsj_client *c);
void wsj_reconnect(wsj_client *c, int enabled);
void wsj_retry_ms(wsj_client *c, unsigned milliseconds);
void wsj_debug(wsj_client *c, int enabled);
int wsj_send(wsj_client *c, const char *text, size_t length);
int wsj_valid_protocol(const char *token);
int wsj_set_protocol(wsj_client *c, const char *token);
int wsj_set_cafile(wsj_client *c, const char *path);
void wsj_get_status(wsj_client *c, wsj_status *out);
wsj_event *wsj_pop(wsj_client *c);
const char *wsj_phase_name(wsj_phase phase);
#endif
