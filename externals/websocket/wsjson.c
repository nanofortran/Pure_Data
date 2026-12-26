/* wsjson - native bidirectional WebSocket / JSON interface for Pd Vanilla. */
#include "m_pd.h"
#include "ws_client.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <float.h>

static t_class *wsjson_class;
void nc_pd_setup(void);
void *nc_pd_new(void);
typedef struct {
    t_object object;
    wsj_client *client;
    t_clock *clock;
    t_outlet *out[WSJ_MAX_OUTLETS], *status_out;
    t_symbol *args[WSJ_MAX_OUTLETS];
    unsigned argc, count;
    int last_phase, last_enabled;
    unsigned last_error, last_connection;
} t_wsjson;

static void status_float(t_wsjson *x, const char *selector, t_float value)
{
    t_atom a;
    SETFLOAT(&a, value);
    outlet_anything(x->status_out, gensym(selector), 1, &a);
}

static void status_symbol(t_wsjson *x, const char *selector, const char *value)
{
    t_atom a;
    SETSYMBOL(&a, gensym(value));
    outlet_anything(x->status_out, gensym(selector), 1, &a);
}

/* Keep integers outside the exact Pd float integer range as decimal
   symbols, preserving timestamps and large identifiers. */
static void scalar(t_atom *a, const json_t *v)
{
    if (json_is_integer(v)) {
        json_int_t n = json_integer_value(v);
        const json_int_t limit = sizeof(t_float) == sizeof(float)
                               ? 16777216LL : 9007199254740992LL;
        if (n < -limit || n > limit) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%lld", (long long)n);
            SETSYMBOL(a, gensym(buf));
        } else SETFLOAT(a, (t_float)n);
    } else if (json_is_real(v)) {
        double n = json_real_value(v);
        if (sizeof(t_float) == sizeof(float) && (n > FLT_MAX || n < -FLT_MAX)) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%.17g", n);
            SETSYMBOL(a, gensym(buf));
        } else SETFLOAT(a, (t_float)n);
    } else if (json_is_boolean(v)) {
        SETFLOAT(a, json_is_true(v) ? 1 : 0);
    } else if (json_is_string(v)) {
        SETSYMBOL(a, gensym(json_string_value(v)));
    } else {
        SETSYMBOL(a, gensym("null"));
    }
}

static void emit_value(t_outlet *out, const json_t *v)
{
    if (json_is_array(v)) {
        t_atom a[WSJ_MAX_LIST];
        int n = (int)json_array_size(v);
        for (int i = 0; i < n; ++i) scalar(a + i, json_array_get(v, (size_t)i));
        outlet_list(out, &s_list, n, a);
    } else {
        t_atom a;
        scalar(&a, v);
        if (a.a_type == A_FLOAT) outlet_float(out, atom_getfloat(&a));
        else outlet_symbol(out, atom_getsymbol(&a));
    }
}

static void wsjson_poll(t_wsjson *x, int force)
{
    wsj_status status;
    wsj_get_status(x->client, &status);
    if (force || x->last_enabled != status.enabled) {
        x->last_enabled = status.enabled;
        status_float(x, "enabled", status.enabled);
    }
    if (force || x->last_phase != (int)status.phase || x->last_connection != status.connection_serial) {
        x->last_connection=status.connection_serial;
        x->last_phase = status.phase;
        status_symbol(x, "state", wsj_phase_name(status.phase));
        status_float(x, "connected", status.phase == WSJ_CONNECTED);
    }
    if (status.error_serial != x->last_error) {
        x->last_error = status.error_serial;
        status_symbol(x, "error", status.error);
        if (status.detail[0]) post("wsjson: %s", status.detail);
    }
    if (force) {
        status_float(x, "received", (t_float)status.received);
        status_float(x, "matched", (t_float)status.matched);
        status_float(x, "ignored", (t_float)status.ignored);
        status_float(x, "malformed", (t_float)status.malformed);
        status_float(x, "dropped", (t_float)status.dropped);
        status_float(x, "queued", (t_float)status.queued);
        status_float(x, "sent", (t_float)status.sent);
        status_float(x, "send_dropped", (t_float)status.send_dropped);
        status_float(x, "send_queued", (t_float)status.send_queued);
        status_float(x, "reconnect", status.reconnect);
        status_float(x, "reconnectrate", (t_float)status.retry_ms / 1000);
        status_float(x, "debug", status.debug);
        status_float(x, "outlets", x->count);
        t_atom a[WSJ_MAX_OUTLETS];
        for (unsigned i = 0; i < x->argc; ++i) SETSYMBOL(a + i, x->args[i]);
        outlet_anything(x->status_out, gensym("fields"), (int)x->argc, a);
    }
}

/* Long messages are split for Pd's console length limit; preserve the
   original text bytes for ordinary JSON, without treating them as a
   printf format. Display unexpected embedded NUL as backslash-zero. */
static void print_raw(const wsj_event *ev)
{
    const char *dir = ev->outbound ? "sent" : "received";
    if (!ev->raw_len) { post("wsjson %s: ", dir); return; }
    size_t offset = 0;
    unsigned part = 0;
    while (offset < ev->raw_len) {
        size_t n = ev->raw_len - offset;
        if (n > 400) n = 400;
        while (n > 0 && offset+n < ev->raw_len &&
               ((unsigned char)ev->raw[offset+n] & 0xc0) == 0x80) --n;
        if (!n) n = ev->raw_len - offset > 400 ? 400 : ev->raw_len - offset;
        char chunk[801];
        size_t k = 0;
        for (size_t j = 0; j < n; ++j) {
            if (!ev->raw[offset+j]) { chunk[k++] = '\\'; chunk[k++] = '0'; }
            else chunk[k++] = ev->raw[offset+j];
        }
        chunk[k] = 0;
        if (ev->raw_len <= 400) post("wsjson %s: %s", dir, chunk);
        else post("wsjson %s [part %u]: %s", dir, ++part, chunk);
        offset += n;
    }
}

static void event_error(t_wsjson *x, const wsj_event *ev)
{
    t_atom a[2];
    SETSYMBOL(a, gensym(ev->error));
    int n = 1;
    if (ev->error_selector >= 0 && (unsigned)ev->error_selector < x->argc) {
        SETSYMBOL(a + 1, x->args[ev->error_selector]);
        n = 2;
    }
    outlet_anything(x->status_out, gensym("error"), n, a);
}

static void wsjson_tick(t_wsjson *x)
{
    wsjson_poll(x, 0);
    /* At most sixteen queued events per 10 ms scheduler tick; no network I/O. */
    for (int i = 0; i < 16; ++i) {
        wsj_event *ev = wsj_pop(x->client);
        if (!ev) break;
        if (ev->raw) print_raw(ev);
        if (ev->error) event_error(x, ev);
        for (unsigned out = x->count; out > 0; --out)
            if (ev->values[out - 1]) emit_value(x->out[out - 1], ev->values[out - 1]);
        wsj_event_free(ev);
    }
    clock_delay(x->clock, 10);
}

static void wsjson_server_method(t_wsjson *x, t_symbol *url)
{
    if (!wsj_server(x->client, url->s_name))
        pd_error(x, "wsjson: server expects ws:// or wss:// URL");
}

static void wsjson_connect_method(t_wsjson *x, t_symbol *sel, int argc, t_atom *argv)
{
    (void)sel;
    if (argc > 1 || (argc == 1 && argv[0].a_type != A_SYMBOL)) {
        pd_error(x, "wsjson: connect expects an optional WebSocket URL");
        return;
    }
    if (!wsj_connect(x->client, argc ? atom_getsymbol(argv)->s_name : NULL))
        pd_error(x, "wsjson: invalid or missing WebSocket URL; set server first");
}

static void wsjson_disconnect_method(t_wsjson *x)
{
    wsj_disconnect(x->client);
}

static void wsjson_toggle(t_wsjson *x, t_float f)
{
    if (f == 0) wsj_disconnect(x->client);
    else if (f == 1) {
        if (!wsj_connect(x->client, NULL)) {
            pd_error(x, "wsjson: set server before enabling connection");
            status_float(x, "enabled", 0);
        }
    } else pd_error(x, "wsjson: connection toggle expects 0 or 1");
}

static void wsjson_reconnect_method(t_wsjson *x, t_float f)
{
    if (f != 0 && f != 1) { pd_error(x, "wsjson: reconnect requires 0 or 1"); return; }
    wsj_reconnect(x->client, (int)f);
}

static void wsjson_retry_method(t_wsjson *x, t_float f)
{
    if (!(f >= 0.1 && f <= 3600)) {
        pd_error(x, "wsjson: reconnectrate expects seconds from 0.1 to 3600");
        return;
    }
    wsj_retry_ms(x->client, (unsigned)(1000.0 * (double)f + 0.5));
}

static void wsjson_debug_method(t_wsjson *x, t_float f)
{
    if (f != 0 && f != 1) { pd_error(x, "wsjson: debug requires 0 or 1"); return; }
    wsj_debug(x->client, (int)f);
}

static void wsjson_cafile(t_wsjson *x, t_symbol *path)
{
    int rc = wsj_set_cafile(x->client, path->s_name);
    if (rc < 0) pd_error(x, "wsjson: turn connection off before changing CA file");
    else if (!rc) pd_error(x, "wsjson: invalid CA file path");
}

static void wsjson_subprotocol(t_wsjson *x, t_symbol *protocol)
{
    int rc=wsj_set_protocol(x->client,protocol->s_name);
    if (rc<0) pd_error(x,"wsjson: turn connection off before changing subprotocol");
    else if (!rc) pd_error(x,"wsjson: expected a single valid WebSocket subprotocol token");
}

static void wsjson_status_method(t_wsjson *x)
{
    wsjson_poll(x, 1);
}

/* Encode Pd floats as JSON numbers and symbols as JSON strings. */
static json_t *json_atom(const t_atom *a)
{
    if (a->a_type == A_SYMBOL) return json_string(atom_getsymbol(a)->s_name);
    if (a->a_type == A_FLOAT) {
        double f = atom_getfloat(a);
        if (!isfinite(f)) return NULL;
        if (f >= -9007199254740992.0 && f <= 9007199254740992.0 && trunc(f) == f)
            return json_integer((json_int_t)f);
        return json_real(f);
    }
    return NULL;
}

static json_t *json_list(int argc, t_atom *argv)
{
    if (argc > 1024) return NULL;
    json_t *arr = json_array();
    if (!arr) return NULL;
    for (int i = 0; i < argc; ++i) {
        json_t *value = json_atom(argv + i);
        if (!value || json_array_append_new(arr, value)) {
            json_decref(arr);
            return NULL;
        }
    }
    return arr;
}

static void send_bytes(t_wsjson *x, const char *text, size_t length)
{
    int rc = wsj_send(x->client, text, length);
    if (rc == 1) return;
    const char *error = rc == -1 ? "send_not_connected" :
                        rc == -2 ? "send_queue_full" :
                        rc == -3 ? "out_of_memory" : "send_message_too_large";
    status_symbol(x, "error", error);
    pd_error(x, "wsjson: %s", error);
}

static void send_json(t_wsjson *x, json_t *value)
{
    if (!value) { pd_error(x, "wsjson: invalid JSON arguments or allocation failure"); return; }
    char *text = json_dumps(value, JSON_COMPACT | JSON_ENCODE_ANY);
    json_decref(value);
    if (!text) { pd_error(x, "wsjson: JSON encoding failed"); return; }
    send_bytes(x, text, strlen(text));
    free(text);
}

static void wsjson_send(t_wsjson *x, t_symbol *s, int argc, t_atom *argv)
{
    (void)s;
    send_json(x, json_list(argc, argv));
}

static void wsjson_send_named(t_wsjson *x, t_symbol *s, int argc, t_atom *argv)
{
    int array = s == gensym("sendarray");
    if (!argc || argv[0].a_type != A_SYMBOL || (!array && argc != 2)) {
        pd_error(x, "wsjson: sendarray key [values...] or sendvalue key value");
        return;
    }
    json_t *v = array ? json_list(argc - 1, argv + 1) : json_atom(argv + 1);
    if (!v) { pd_error(x, "wsjson: invalid JSON arguments"); return; }
    json_t *object = json_object();
    if (!object) { json_decref(v); pd_error(x, "wsjson: allocation failure"); return; }
    if (json_object_set_new(object, atom_getsymbol(argv)->s_name, v)) {
        json_decref(object);
        pd_error(x, "wsjson: invalid JSON key");
        return;
    }
    send_json(x, object);
}

static void wsjson_sendtext(t_wsjson *x, t_symbol *sel, int argc, t_atom *argv)
{
    if (argc > 1024) { pd_error(x, "wsjson: too many text arguments"); return; }
    char *text = malloc(WSJ_MAX_SEND + 1);
    if (!text) { pd_error(x, "wsjson: allocation failure"); return; }
    size_t used = 0;
    for (int i = 0; i < argc; ++i) {
        char tmp[128];
        const char *part;
        if (argv[i].a_type == A_SYMBOL) part = atom_getsymbol(argv + i)->s_name;
        else if (argv[i].a_type == A_FLOAT) {
            atom_string(argv + i, tmp, sizeof(tmp));
            part = tmp;
        } else {
            free(text);
            pd_error(x, "wsjson: sendtext accepts only floats and symbols");
            return;
        }
        size_t n = strlen(part);
        if (n + (i != 0) > WSJ_MAX_SEND - used) {
            free(text);
            pd_error(x, "wsjson: outgoing message too large");
            return;
        }
        if (i) text[used++] = ' ';
        memcpy(text + used, part, n);
        used += n;
    }
    text[used] = 0;
    if (sel==gensym("sendjson")) {
        json_error_t error;
        json_t *parsed=json_loadb(text,used,JSON_REJECT_DUPLICATES|JSON_DECODE_ANY,&error);
        if (!parsed) { pd_error(x,"wsjson: sendjson requires valid JSON"); free(text); return; }
        json_decref(parsed);
    }
    send_bytes(x, text, used);
    free(text);
}

static void wsjson_free(t_wsjson *x)
{
    if (x->clock) { clock_unset(x->clock); clock_free(x->clock); }
    wsj_destroy(x->client);
}

static void *wsjson_new(t_symbol *sel, int argc, t_atom *argv)
{
    (void)sel;
    if (argc==1 && argv[0].a_type==A_SYMBOL &&
        atom_getsymbol(argv)==gensym("@netchimes")) return nc_pd_new();
    wsj_schema schema = {0};
    if (argc < 1 || argc > WSJ_MAX_OUTLETS) {
        pd_error(NULL, "wsjson: supply selectors (key, key:N, key[index], key:list)");
        return NULL;
    }
    for (int i = 0; i < argc; ++i) {
        if (argv[i].a_type != A_SYMBOL || !wsj_add_selector(&schema, atom_getsymbol(argv+i)->s_name)) {
            pd_error(NULL, "wsjson: invalid selector or more than %d data outlets", WSJ_MAX_OUTLETS);
            return NULL;
        }
    }
    t_wsjson *x = (t_wsjson *)pd_new(wsjson_class);
    x->client = NULL;
    x->clock = NULL;
    x->argc = (unsigned)argc;
    x->count = schema.outlets;
    x->last_phase = x->last_enabled = -1;
    x->last_error = x->last_connection = 0;
    x->client = wsj_new(&schema);
    if (!x->client) {
        pd_error(x, "wsjson: could not launch receiver worker");
        pd_free((t_pd *)x);
        return NULL;
    }
    for (unsigned i = 0; i < x->argc; ++i) x->args[i] = atom_getsymbol(argv+i);
    for (unsigned i = 0; i < x->count; ++i) x->out[i] = outlet_new(&x->object, &s_anything);
    x->status_out = outlet_new(&x->object, &s_anything);
    x->clock = clock_new(x, (t_method)wsjson_tick);
    clock_delay(x->clock, 10);
    return x;
}

void wsjson_setup(void)
{
    nc_pd_setup();
    wsjson_class = class_new(gensym("wsjson"), (t_newmethod)wsjson_new,
        (t_method)wsjson_free, sizeof(t_wsjson), CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(wsjson_class, (t_method)wsjson_toggle);
    class_addmethod(wsjson_class, (t_method)wsjson_server_method, gensym("server"), A_SYMBOL, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_connect_method, gensym("connect"), A_GIMME, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_disconnect_method, gensym("disconnect"), 0);
    class_addmethod(wsjson_class, (t_method)wsjson_reconnect_method, gensym("reconnect"), A_FLOAT, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_retry_method, gensym("reconnectrate"), A_FLOAT, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_retry_method, gensym("retry"), A_FLOAT, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_debug_method, gensym("debug"), A_FLOAT, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_cafile, gensym("cafile"), A_DEFSYM, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_subprotocol, gensym("subprotocol"), A_DEFSYM, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_status_method, gensym("status"), 0);
    class_addmethod(wsjson_class, (t_method)wsjson_send, gensym("send"), A_GIMME, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_send_named, gensym("sendarray"), A_GIMME, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_send_named, gensym("sendvalue"), A_GIMME, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_sendtext, gensym("sendtext"), A_GIMME, 0);
    class_addmethod(wsjson_class, (t_method)wsjson_sendtext, gensym("sendjson"), A_GIMME, 0);
    post("wsjson 0.2.0: bidirectional WebSocket / JSON interface");
}
