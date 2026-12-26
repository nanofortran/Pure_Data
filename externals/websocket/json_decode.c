#include "ws_client.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>

/* Do not trust network text as HTTP header fields. Only printable bytes;
   whitespace must be percent-encoded. URL fragments are not transmitted. */
int wsj_parse_url(const char *url, wsj_url *out)
{
    if (!url || !out) return 0;
    size_t total = strlen(url);
    if (!total || total >= WSJ_MAX_URL) return 0;
    for (size_t i = 0; i < total; ++i) {
        unsigned char ch = (unsigned char)url[i];
        if (ch <= 32 || ch >= 127 || ch == '#' || ch == '\\') return 0;
    }
    memset(out, 0, sizeof(*out));
    const char *p;
    if (!strncmp(url, "wss://", 6) || !strncmp(url, "was://", 6)) {
        p = url + 6; out->tls = 1; out->port = 443;
    } else if (!strncmp(url, "ws://", 5)) {
        p = url + 5; out->port = 80;
    } else return 0;
    const char *end = p + strcspn(p, "/?");
    size_t len = (size_t)(end - p);
    if (len == 0 || len >= sizeof(out->authority) ||
        memchr(p, '@', len)) return 0;
    memcpy(out->authority, p, len);
    const char *host_begin = p, *host_end = end, *port_begin = NULL;
    if (*p == '[') {
        host_begin = p + 1;
        host_end = memchr(host_begin, ']', (size_t)(end - host_begin));
        if (!host_end) return 0;
        if (host_end + 1 < end) {
            if (host_end[1] != ':') return 0;
            port_begin = host_end + 2;
        }
    } else {
        const char *colon = memchr(p, ':', len);
        if (colon) { host_end = colon; port_begin = colon + 1; }
    }
    len = (size_t)(host_end - host_begin);
    if (!len || len >= sizeof(out->address)) return 0;
    memcpy(out->address, host_begin, len);
    if (port_begin) {
        if (port_begin == end) return 0;
        int port = 0;
        for (const char *q = port_begin; q < end; ++q) {
            if (*q < '0' || *q > '9') return 0;
            port = port * 10 + (*q - '0');
            if (port > 65535) return 0;
        }
        if (!port) return 0;
        out->port = port;
    }
    if (*end == '/') {
        if (strlen(end) >= sizeof(out->path)) return 0;
        strcpy(out->path, end);
    } else {
        if (strlen(end) + 1 >= sizeof(out->path)) return 0;
        out->path[0] = '/';
        strcpy(out->path + 1, end);
    }
    return 1;
}

/* One RFC 6455 token, or empty to disable negotiation. */
int wsj_valid_protocol(const char *token)
{
    if (!token || strlen(token)>WSJ_MAX_PROTOCOL) return 0;
    for (const unsigned char *p=(const unsigned char *)token; *p; ++p)
        if (*p<=32 || *p>=127 || strchr("()<>@,;:" "\"/[]?={}\\", *p)) return 0;
    return 1;
}

/* Explicit @path/... selectors traverse objects and arrays, with JSON
   Pointer escaping. Existing top-level selectors keep their semantics. */
static const json_t *path_value(const json_t *root, const char *path)
{
    const json_t *v=root;
    while (*path=='/') {
        char key[WSJ_MAX_KEY+1]; size_t n=0;
        ++path;
        while (*path && *path!='/') {
            char ch=*path++;
            if (ch=='~') {
                if (*path=='0') ch='~';
                else if (*path=='1') ch='/';
                else return NULL;
                ++path;
            }
            if (n>=WSJ_MAX_KEY) return NULL;
            key[n++]=ch;
        }
        key[n]=0;
        if (json_is_object(v)) v=json_object_get(v,key);
        else if (json_is_array(v)) {
            if (!n || (n>1 && key[0]=='0')) return NULL;
            size_t index=0;
            for (size_t i=0;i<n;i++) {
                if (key[i]<'0'||key[i]>'9'||index>WSJ_MAX_MESSAGE) return NULL;
                index=index*10+(size_t)(key[i]-'0');
            }
            v=json_array_get(v,index);
        } else return NULL;
        if (!v) return NULL;
    }
    return v;
}

/* Digits only (not signs, floats or whitespace); bound before multiply. */
static int number(const char *begin, const char *end, unsigned *out)
{
    unsigned n = 0;
    if (begin == end) return 0;
    for (const char *p = begin; p < end; ++p) {
        if (*p < '0' || *p > '9') return 0;
        n = n * 10 + (unsigned)(*p - '0');
        if (n > 65535) return 0;
    }
    *out = n;
    return 1;
}

int wsj_add_selector(wsj_schema *schema, const char *arg)
{
    if (!schema || !arg || schema->count >= WSJ_MAX_OUTLETS) return 0;
    wsj_selector sel = {0};
    const char *suffix = arg + strcspn(arg, ":[]");
    size_t len = (size_t)(suffix - arg);
    if (!len || len > WSJ_MAX_KEY) return 0;
    memcpy(sel.key, arg, len);
    sel.width = 1;
    if (!*suffix) {
        sel.mode = WSJ_SCALAR;
    } else if (*suffix == ':') {
        const char *after = suffix + 1;
        if (!strcmp(after, "list")) {
            sel.mode = WSJ_LIST;
        } else {
            if (!number(after, after + strlen(after), &sel.number) ||
                !sel.number || sel.number > WSJ_MAX_OUTLETS) return 0;
            sel.mode = WSJ_ARRAY;
            sel.width = sel.number;
        }
    } else if (*suffix == '[') {
        const char *end = strchr(suffix + 1, ']');
        if (!end || end[1] || !number(suffix + 1, end, &sel.number)) return 0;
        sel.mode = WSJ_INDEX;
    } else return 0;
    if (schema->outlets + sel.width > WSJ_MAX_OUTLETS) return 0;
    sel.first = schema->outlets;
    schema->selectors[schema->count++] = sel;
    schema->outlets += sel.width;
    return 1;
}

static int scalar_ok(const json_t *v)
{
    if (json_is_string(v)) {
        size_t n = json_string_length(v);
        return n <= WSJ_MAX_STRING && n == strlen(json_string_value(v));
    }
    return json_is_integer(v) || (json_is_real(v) && isfinite(json_real_value(v))) ||
           json_is_boolean(v) || json_is_null(v);
}

static int list_ok(const json_t *v)
{
    if (!json_is_array(v) || json_array_size(v) > WSJ_MAX_LIST) return 0;
    for (size_t i = 0; i < json_array_size(v); ++i)
        if (!scalar_ok(json_array_get(v, i))) return 0;
    return 1;
}

static int value_ok(const json_t *v)
{
    return scalar_ok(v) || list_ok(v);
}

static void fail(wsj_event *ev, const char *code, int which)
{
    /* Report the first malformed *selected* group per message. */
    if (!ev->error) {
        ev->error = code;
        ev->error_selector = which;
    }
}

void wsj_event_free(wsj_event *ev)
{
    if (!ev) return;
    if (ev->root) json_decref(ev->root);
    free(ev->raw);
    free(ev);
}

wsj_event *wsj_decode(const char *text, size_t length, const wsj_schema *schema,
                      int debug)
{
    wsj_event *ev = calloc(1, sizeof(*ev));
    if (!ev) return NULL;
    ev->error_selector = -1;
    ev->wire_len=length;
    if (debug && text && length <= WSJ_MAX_MESSAGE) {
        ev->raw = malloc(length + 1);
        if (!ev->raw) { wsj_event_free(ev); return NULL; }
        memcpy(ev->raw, text, length);
        ev->raw[length] = 0;
        ev->raw_len = length;
    }
    if (!text || !length || length > WSJ_MAX_MESSAGE) {
        fail(ev, "invalid_message", -1);
        return ev;
    }
    if (!schema || !schema->outlets) { fail(ev, "invalid_schema", -1); return ev; }
    json_error_t error;
    /* Parsing happens off the Pd thread, but the raw text is retained
       unmodified before parsing if debugging was enabled on receipt. */
    ev->root = json_loadb(text, length, JSON_REJECT_DUPLICATES | JSON_DECODE_ANY, &error);
    if (!ev->root) { fail(ev, "invalid_json", -1); return ev; }
    if (schema->document) { ev->matched=1; return ev; }
    for (unsigned k = 0; k < schema->count; ++k) {
        const wsj_selector *sel = &schema->selectors[k];
        const json_t *v = !strcmp(sel->key, "@root") ? ev->root :
                          !strncmp(sel->key,"@path/",6) ? path_value(ev->root,sel->key+5) :
                          json_object_get(ev->root, sel->key);
        if (!v) continue; /* absent keys are deliberately silent */
        const char *group_error = NULL;
        if (sel->mode == WSJ_SCALAR) {
            if (!scalar_ok(v)) group_error = "expected_scalar";
            else ev->values[sel->first] = v;
        } else if (sel->mode == WSJ_LIST) {
            if (!list_ok(v)) group_error = "expected_flat_list";
            else ev->values[sel->first] = v;
        } else if (sel->mode == WSJ_INDEX) {
            if (!json_is_array(v)) group_error = "expected_array";
            else if (sel->number >= json_array_size(v)) group_error = "index_out_of_range";
            else {
                const json_t *element = json_array_get(v, sel->number);
                if (!value_ok(element)) group_error = "unsupported_value";
                else ev->values[sel->first] = element;
            }
        } else {
            if (!json_is_array(v)) group_error = "expected_array";
            else if (json_array_size(v) != sel->number) group_error = "array_length_mismatch";
            else {
                for (unsigned j = 0; j < sel->width; ++j)
                    if (!value_ok(json_array_get(v, j))) { group_error = "unsupported_value"; break; }
                if (!group_error)
                    for (unsigned j = 0; j < sel->width; ++j)
                        ev->values[sel->first+j] = json_array_get(v, j);
            }
        }
        if (group_error) fail(ev, group_error, (int)k);
        else ev->matched += sel->width;
    }
    return ev;
}
