#include "ws_client.h"
#include <libwebsockets.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#define WSJ_CONNECT_TIMEOUT 12000
#define WSJ_POLL_US 10000

typedef struct {
    char url[WSJ_MAX_URL], cafile[WSJ_MAX_URL], protocol[WSJ_MAX_PROTOCOL+1];
} wsj_config;

typedef struct {
    unsigned char *buffer; /* LWS_PRE bytes followed by payload */
    size_t length;
} outgoing;

struct wsj_client {
    pthread_mutex_t lock;
    wsj_config cfg;
    wsj_status status;
    _Atomic unsigned refs, generation;
    _Atomic int wanted, quit, reconnect, debug;
    _Atomic unsigned retry_ms;
    wsj_schema schema;
    wsj_event *queue[WSJ_QUEUE];
    unsigned read, count;
    size_t queued_bytes;
    outgoing send_queue[WSJ_SEND_QUEUE];
    unsigned send_read, send_count;
};

typedef struct {
    wsj_client *client;
    unsigned gen;
    wsj_config cfg;
    wsj_url url;
    struct lws_context *ctx;
    struct lws *wsi;
    lws_sorted_usec_list_t tick;
    uint64_t deadline, connected_at;
    int connected, done, discard, binary;
    size_t used;
    char *message;
    const char *failure;
    char detail[256];
} session;

static uint64_t millis(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static void nap(unsigned ms)
{
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

static int pending(wsj_client *c, unsigned g)
{
    return !atomic_load(&c->quit) && atomic_load(&c->wanted) &&
           atomic_load(&c->generation) == g;
}

/* All callers hold lock; transferred JSON ownership is exclusive. */
static void clear_queue(wsj_client *c)
{
    for (unsigned i = 0; i < c->count; ++i) {
        unsigned k = (c->read + i) % WSJ_QUEUE;
        wsj_event_free(c->queue[k]);
        c->queue[k] = NULL;
    }
    c->read = c->count = 0;
    c->queued_bytes=0;
}

/* No outgoing command survives a disconnected or replaced session. */
static void clear_sends(wsj_client *c, int count_dropped)
{
    for (unsigned i = 0; i < c->send_count; ++i) {
        unsigned k = (c->send_read + i) % WSJ_SEND_QUEUE;
        free(c->send_queue[k].buffer);
        c->send_queue[k].buffer = NULL;
    }
    if (count_dropped) c->status.send_dropped += c->send_count;
    c->send_read = c->send_count = 0;
}

static void release(wsj_client *c)
{
    if (atomic_fetch_sub(&c->refs, 1) == 1) {
        clear_queue(c);
        clear_sends(c, 0);
        pthread_mutex_destroy(&c->lock);
        free(c);
    }
}

static void set_error_locked(wsj_client *c, const char *error, const char *detail)
{
    snprintf(c->status.error, sizeof(c->status.error), "%s", error);
    snprintf(c->status.detail, sizeof(c->status.detail), "%s", detail ? detail : "");
    ++c->status.error_serial;
}

static void update(wsj_client *c, unsigned g, wsj_phase phase,
                   const char *error, const char *detail, int stop)
{
    pthread_mutex_lock(&c->lock);
    if (pending(c, g)) {
        c->status.phase = phase;
        if (error) set_error_locked(c, error, detail);
        if (stop) atomic_store(&c->wanted, 0);
    }
    pthread_mutex_unlock(&c->lock);
}

static void enqueue(session *s, wsj_event *ev, int text_message)
{
    wsj_client *c = s->client;
    pthread_mutex_lock(&c->lock);
    if (pending(c, s->gen)) {
        if (text_message) ++c->status.received;
        if (!ev) {
            ++c->status.dropped;
            set_error_locked(c, "out_of_memory", NULL);
        } else {
            if (ev->matched) ++c->status.matched;
            if (ev->error) ++c->status.malformed;
            if (!ev->matched && !ev->error) ++c->status.ignored;
            if (ev->raw || ev->error || ev->matched) {
                if (c->count == WSJ_QUEUE || ev->wire_len > WSJ_QUEUE_BYTES - c->queued_bytes) {
                    ++c->status.dropped;
                } else {
                    unsigned k = (c->read + c->count) % WSJ_QUEUE;
                    c->queue[k] = ev;
                    c->queued_bytes += ev->wire_len;
                    ++c->count;
                    ev = NULL;
                }
            }
        }
    }
    pthread_mutex_unlock(&c->lock);
    wsj_event_free(ev);
}

static void complete_message(session *s)
{
    wsj_event *ev;
    if (s->discard || s->binary) {
        ev = calloc(1, sizeof(*ev));
        if (ev) {
            ev->error = s->binary ? "binary_message" : "message_too_large";
            ev->error_selector = -1;
        }
    } else {
        ev = wsj_decode(s->message, s->used, &s->client->schema,
                         atomic_load(&s->client->debug));
    }
    enqueue(s, ev, !s->binary);
    s->used = 0;
    s->discard = 0;
    s->binary = 0;
}

static void fail_session(session *s, const char *code, const void *detail, size_t len)
{
    if (s->done) return;
    s->failure = code;
    if (detail && len) {
        if (len >= sizeof(s->detail)) len = sizeof(s->detail) - 1;
        memcpy(s->detail, detail, len);
        s->detail[len] = 0;
        /* No newlines or terminal escapes from a remote server. */
        for (size_t i = 0; i < len; ++i)
            if ((unsigned char)s->detail[i] < 32 ||
                (unsigned char)s->detail[i] == 127) s->detail[i] = ' ';
    }
    s->done = 1;
}

static int has_sends(session *s)
{
    wsj_client *c = s->client;
    pthread_mutex_lock(&c->lock);
    int ready = pending(c, s->gen) && c->send_count != 0;
    pthread_mutex_unlock(&c->lock);
    return ready;
}

static void record_sent(session *s, char *raw, size_t length)
{
    wsj_event *ev = NULL;
    if (raw) {
        ev = calloc(1, sizeof(*ev));
        if (ev) {
            ev->raw = raw;
            ev->raw_len = length; ev->wire_len=length;
            ev->outbound = 1;
        } else free(raw);
    }
    wsj_client *c = s->client;
    pthread_mutex_lock(&c->lock);
    ++c->status.sent;
    if (ev && pending(c, s->gen)) {
        if (c->count == WSJ_QUEUE || ev->wire_len > WSJ_QUEUE_BYTES-c->queued_bytes) ++c->status.dropped;
        else {
            unsigned k = (c->read + c->count) % WSJ_QUEUE;
            c->queue[k] = ev;
            c->queued_bytes += ev->wire_len;
            ++c->count;
            ev = NULL;
        }
    }
    pthread_mutex_unlock(&c->lock);
    wsj_event_free(ev);
}

static int writable(session *s, struct lws *wsi)
{
    wsj_client *c = s->client;
    outgoing item = {0};
    pthread_mutex_lock(&c->lock);
    if (pending(c, s->gen) && c->send_count) {
        item = c->send_queue[c->send_read];
        c->send_queue[c->send_read].buffer = NULL;
        c->send_read = (c->send_read + 1) % WSJ_SEND_QUEUE;
        --c->send_count;
    }
    pthread_mutex_unlock(&c->lock);
    if (!item.buffer) return 0;

    /* lws_write is allowed only inside this callback. lws internally
       buffers truncated OS writes; a short API return is an error. */
    if (!pending(c, s->gen)) {
        pthread_mutex_lock(&c->lock);
        ++c->status.send_dropped;
        pthread_mutex_unlock(&c->lock);
        free(item.buffer);
        return -1;
    }
    /* Client masking may mutate the write buffer. For debugging, copy
       the original payload before passing it to libwebsockets. */
    char *raw = NULL;
    if (atomic_load(&c->debug)) {
        raw = malloc(item.length + 1);
        if (raw) {
            memcpy(raw, item.buffer + LWS_PRE, item.length);
            raw[item.length] = 0;
        }
    }
    int rc = lws_write(wsi, item.buffer + LWS_PRE, item.length, LWS_WRITE_TEXT);
    if (rc < 0 || (size_t)rc != item.length) {
        pthread_mutex_lock(&c->lock);
        ++c->status.send_dropped;
        pthread_mutex_unlock(&c->lock);
        free(item.buffer);
        free(raw);
        fail_session(s, "send_error", NULL, 0);
        return -1;
    }
    record_sent(s, raw, item.length);
    free(item.buffer);
    if (has_sends(s)) lws_callback_on_writable(wsi);
    return 0;
}

static int callback(struct lws *wsi, enum lws_callback_reasons reason,
                    void *user, void *in, size_t len)
{
    (void)user;
    if (!wsi) return 0;
    session *s = lws_context_user(lws_get_context(wsi));
    if (!s) return 0;
    switch (reason) {
    case LWS_CALLBACK_CLIENT_FILTER_PRE_ESTABLISH:
        if (s->cfg.protocol[0]) {
            char selected[WSJ_MAX_PROTOCOL+1]={0};
            int n=lws_hdr_copy(wsi,selected,sizeof(selected),WSI_TOKEN_PROTOCOL);
            if (n<=0 || strcmp(selected,s->cfg.protocol)) {
                fail_session(s,"subprotocol_mismatch",NULL,0);
                return -1;
            }
        }
        break;
    case LWS_CALLBACK_CLIENT_ESTABLISHED:
        if (!pending(s->client, s->gen)) return -1;
        s->wsi = wsi;
        s->connected = 1;
        s->connected_at = millis();
        pthread_mutex_lock(&s->client->lock);
        if (pending(s->client,s->gen)) {
            clear_queue(s->client);
            ++s->client->status.connection_serial;
            s->client->status.phase=WSJ_CONNECTED;
        }
        pthread_mutex_unlock(&s->client->lock);
        break;
    case LWS_CALLBACK_CLIENT_RECEIVE:
        if (!pending(s->client, s->gen)) return -1;
        /* No compression extensions are requested. Accumulate all fragments
           and chunks up to a fixed message size before parsing. */
        if (lws_frame_is_binary(wsi)) s->binary = 1;
        if (len > WSJ_MAX_MESSAGE - s->used) s->discard = 1;
        if (!s->discard && !s->binary && len) {
            memcpy(s->message + s->used, in, len);
            s->used += len;
        }
        if (lws_is_final_fragment(wsi) && lws_remaining_packet_payload(wsi) == 0)
            complete_message(s);
        break;
    case LWS_CALLBACK_CLIENT_WRITEABLE:
        return writable(s, wsi);
    case LWS_CALLBACK_CLIENT_CONNECTION_ERROR:
        s->wsi = NULL;
        fail_session(s, "connection_error", in, len);
        break;
    case LWS_CALLBACK_CLIENT_CLOSED:
        s->wsi = NULL;
        fail_session(s, "connection_closed", NULL, 0);
        break;
    default:
        break;
    }
    return 0;
}

static const struct lws_protocols protocols[] = {
    {.name = "wsjson", .callback = callback, .rx_buffer_size = 4096},
    {0}
};

static const lws_retry_bo_t idle_policy = {
    .secs_since_valid_ping = 30,
    .secs_since_valid_hangup = 60
};

/* Modern libwebsockets ignores the service timeout argument. A scheduled
   wakeup makes cancellation observable even when the remote server is idle. */
static void timer_cb(lws_sorted_usec_list_t *sul)
{
    session *s = (session *)((char *)sul - offsetof(session, tick));
    if (!pending(s->client, s->gen)) {
        s->done = 1;
        return;
    }
    if (!s->connected && millis() >= s->deadline) {
        fail_session(s, "connection_timeout", NULL, 0);
        return;
    }
    if (s->connected && s->wsi && has_sends(s))
        lws_callback_on_writable(s->wsi);
    if (!s->done)
        lws_sul_schedule(s->ctx, 0, &s->tick, timer_cb, WSJ_POLL_US);
}

static void run_session(session *s)
{
    if (!wsj_parse_url(s->cfg.url, &s->url)) {
        fail_session(s, "invalid_url", NULL, 0);
        return;
    }
    struct lws_context_creation_info info;
    memset(&info, 0, sizeof(info));
    info.port = CONTEXT_PORT_NO_LISTEN;
    info.protocols = protocols;
    info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;
    info.user = s;
    info.timeout_secs = 12;
    info.connect_timeout_secs = 12;
    info.ka_time = 30;
    info.ka_probes = 3;
    info.ka_interval = 10;
    if (s->cfg.cafile[0]) info.client_ssl_ca_filepath = s->cfg.cafile;
    s->ctx = lws_create_context(&info);
    if (!s->ctx) {
        fail_session(s, "context_error", NULL, 0);
        return;
    }
    if (!pending(s->client, s->gen)) goto done;
    struct lws_client_connect_info cc;
    memset(&cc, 0, sizeof(cc));
    cc.context = s->ctx;
    cc.address = s->url.address;
    cc.host = s->url.authority;
    cc.port = s->url.port;
    cc.path = s->url.path;
    /* The local callback protocol is independent of the requested token. */
    cc.local_protocol_name = "wsjson";
    cc.protocol = s->cfg.protocol[0] ? s->cfg.protocol : NULL;
    cc.ssl_connection = LCCSCF_HTTP_NO_FOLLOW_REDIRECT |
                        (s->url.tls ? LCCSCF_USE_SSL : 0);
    cc.retry_and_idle_policy = &idle_policy;
    s->deadline = millis() + WSJ_CONNECT_TIMEOUT;
    lws_sul_schedule(s->ctx, 0, &s->tick, timer_cb, WSJ_POLL_US);
    if (!lws_client_connect_via_info(&cc) && !s->done)
        fail_session(s, "connection_error", NULL, 0);
    while (!s->done && pending(s->client, s->gen)) {
        if (lws_service(s->ctx, 0) < 0) {
            fail_session(s, "service_error", NULL, 0);
            break;
        }
    }
done:
    lws_sul_cancel(&s->tick);
    lws_context_destroy(s->ctx);
    s->ctx = NULL;
}

static void *worker(void *arg)
{
    wsj_client *c = arg;
    while (!atomic_load(&c->quit)) {
        session s;
        memset(&s, 0, sizeof(s));
        pthread_mutex_lock(&c->lock);
        int wanted = atomic_load(&c->wanted);
        s.gen = atomic_load(&c->generation);
        if (wanted) s.cfg = c->cfg;
        else if (c->status.phase == WSJ_DISCONNECTING) c->status.phase = WSJ_IDLE;
        pthread_mutex_unlock(&c->lock);
        if (!wanted) {
            nap(20);
            continue;
        }
        s.client = c;
        update(c, s.gen, WSJ_CONNECTING, NULL, NULL, 0);
        s.message=malloc(WSJ_MAX_MESSAGE);
        if (s.message) {
            run_session(&s);
            free(s.message);
        } else fail_session(&s,"out_of_memory",NULL,0);
        if (!pending(c, s.gen)) continue;
        int stop = !atomic_load(&c->reconnect) ||
                   (s.failure && (!strcmp(s.failure, "invalid_url") ||
                                  !strcmp(s.failure, "context_error")));
        pthread_mutex_lock(&c->lock);
        if (pending(c, s.gen)) {
            clear_sends(c, 1);
            if (c->schema.document) clear_queue(c);
            c->status.phase = stop ? WSJ_ERROR : WSJ_RECONNECTING;
            set_error_locked(c, s.failure ? s.failure : "connection_closed", s.detail);
            if (stop) atomic_store(&c->wanted, 0);
        }
        pthread_mutex_unlock(&c->lock);
        if (stop) continue;
        uint64_t failed_at = millis();
        while (pending(c, s.gen) && millis() - failed_at < atomic_load(&c->retry_ms)) {
            if (!atomic_load(&c->reconnect)) {
                update(c, s.gen, WSJ_ERROR, NULL, NULL, 1);
                break;
            }
            nap(20);
        }
    }
    release(c);
    return NULL;
}

wsj_client *wsj_new(const wsj_schema *schema)
{
    if (!schema || !schema->outlets || schema->outlets > WSJ_MAX_OUTLETS) return NULL;
    wsj_client *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    if (pthread_mutex_init(&c->lock, NULL)) { free(c); return NULL; }
    c->schema = *schema;
    c->status.phase = WSJ_IDLE;
    atomic_init(&c->refs, 2);
    atomic_init(&c->generation, 0);
    atomic_init(&c->wanted, 0);
    atomic_init(&c->quit, 0);
    atomic_init(&c->reconnect, 1);
    atomic_init(&c->debug, 0);
    atomic_init(&c->retry_ms, WSJ_DEFAULT_RETRY_MS);
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) goto fail;
    if (pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED)) {
        pthread_attr_destroy(&attr);
        goto fail;
    }
    pthread_t thread;
    int rc = pthread_create(&thread, &attr, worker, c);
    pthread_attr_destroy(&attr);
    if (rc) goto fail;
    return c;
fail:
    pthread_mutex_destroy(&c->lock);
    free(c);
    return NULL;
}

void wsj_destroy(wsj_client *c)
{
    if (!c) return;
    atomic_store(&c->wanted, 0);
    atomic_store(&c->quit, 1);
    /* The worker has no pointer to the Pd object. A blocked OS resolver
       therefore cannot cause the Pd scheduler to wait during object deletion. */
    release(c);
}

int wsj_server(wsj_client *c, const char *url)
{
    wsj_url parsed;
    if (!wsj_parse_url(url, &parsed)) return 0;
    pthread_mutex_lock(&c->lock);
    if (strcmp(url, c->cfg.url)) {
        strcpy(c->cfg.url, url);
        clear_queue(c);
        clear_sends(c, 1);
        if (atomic_load(&c->wanted)) {
            /* Cancel the previous session (and its retry timer) and
               request a new connection immediately. */
            atomic_fetch_add(&c->generation, 1);
            c->status.phase = WSJ_CONNECTING;
        } else if (c->status.phase == WSJ_ERROR) {
            c->status.phase = WSJ_IDLE;
        }
    }
    pthread_mutex_unlock(&c->lock);
    return 1;
}

int wsj_connect(wsj_client *c, const char *url)
{
    if (url && *url && !wsj_server(c, url)) return 0;
    pthread_mutex_lock(&c->lock);
    if (!c->cfg.url[0]) {
        pthread_mutex_unlock(&c->lock);
        return 0;
    }
    if (!atomic_load(&c->wanted)) {
        clear_queue(c);
        c->status.phase = WSJ_CONNECTING;
        atomic_fetch_add(&c->generation, 1);
        atomic_store(&c->wanted, 1);
    }
    pthread_mutex_unlock(&c->lock);
    return 1;
}

void wsj_disconnect(wsj_client *c)
{
    pthread_mutex_lock(&c->lock);
    if (atomic_load(&c->wanted)) {
        atomic_store(&c->wanted, 0);
        atomic_fetch_add(&c->generation, 1);
        c->status.phase = WSJ_DISCONNECTING;
    } else if (c->status.phase == WSJ_ERROR) {
        c->status.phase = WSJ_IDLE;
    }
    clear_queue(c);
    clear_sends(c, 1);
    pthread_mutex_unlock(&c->lock);
}

void wsj_reconnect(wsj_client *c, int enabled)
{
    atomic_store(&c->reconnect, !!enabled);
}

void wsj_retry_ms(wsj_client *c, unsigned milliseconds)
{
    if (milliseconds >= 100 && milliseconds <= 3600000)
        atomic_store(&c->retry_ms, milliseconds);
}

void wsj_debug(wsj_client *c, int enabled)
{
    atomic_store(&c->debug, !!enabled);
}

int wsj_send(wsj_client *c, const char *text, size_t length)
{
    if (!text || length > WSJ_MAX_SEND) return 0;
    unsigned char *buffer = malloc(LWS_PRE + length + 1);
    if (!buffer) return -3;
    memcpy(buffer + LWS_PRE, text, length);
    buffer[LWS_PRE + length] = 0;
    pthread_mutex_lock(&c->lock);
    if (c->status.phase != WSJ_CONNECTED || !atomic_load(&c->wanted)) {
        ++c->status.send_dropped;
        pthread_mutex_unlock(&c->lock);
        free(buffer);
        return -1;
    }
    if (c->send_count == WSJ_SEND_QUEUE) {
        ++c->status.send_dropped;
        pthread_mutex_unlock(&c->lock);
        free(buffer);
        return -2;
    }
    unsigned k = (c->send_read + c->send_count) % WSJ_SEND_QUEUE;
    c->send_queue[k] = (outgoing){buffer, length};
    ++c->send_count;
    pthread_mutex_unlock(&c->lock);
    return 1;
}

static int set_text(wsj_client *c, char *target, size_t capacity, const char *value)
{
    if (!value || strlen(value) >= capacity) return 0;
    pthread_mutex_lock(&c->lock);
    if (atomic_load(&c->wanted)) {
        pthread_mutex_unlock(&c->lock);
        return -1;
    }
    strcpy(target, value);
    pthread_mutex_unlock(&c->lock);
    return 1;
}

int wsj_set_protocol(wsj_client *c, const char *token)
{
    if (!wsj_valid_protocol(token)) return 0;
    return set_text(c,c->cfg.protocol,sizeof(c->cfg.protocol),token);
}

int wsj_set_cafile(wsj_client *c, const char *path)
{
    return set_text(c, c->cfg.cafile, sizeof(c->cfg.cafile), path);
}

void wsj_get_status(wsj_client *c, wsj_status *out)
{
    pthread_mutex_lock(&c->lock);
    *out = c->status;
    out->enabled = atomic_load(&c->wanted);
    out->reconnect = atomic_load(&c->reconnect);
    out->debug = atomic_load(&c->debug);
    out->retry_ms = atomic_load(&c->retry_ms);
    out->queued = c->count;
    out->send_queued = c->send_count;
    pthread_mutex_unlock(&c->lock);
}

wsj_event *wsj_pop(wsj_client *c)
{
    wsj_event *value = NULL;
    pthread_mutex_lock(&c->lock);
    if (c->count) {
        value = c->queue[c->read];
        c->queued_bytes-=value->wire_len;
        c->queue[c->read] = NULL;
        c->read = (c->read + 1) % WSJ_QUEUE;
        --c->count;
    }
    pthread_mutex_unlock(&c->lock);
    return value;
}

const char *wsj_phase_name(wsj_phase phase)
{
    static const char *names[] = {"idle", "connecting", "connected", "reconnecting",
                                   "disconnecting", "error"};
    return names[phase < WSJ_IDLE || phase > WSJ_ERROR ? WSJ_ERROR : phase];
}
