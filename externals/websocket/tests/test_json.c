#include "ws_client.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static wsj_event *decode(const char *text, wsj_schema *schema, int debug)
{
    wsj_event *ev = wsj_decode(text, strlen(text), schema, debug);
    assert(ev);
    return ev;
}

int main(void)
{
    wsj_url url;
    assert(wsj_parse_url("wss://example.org:7777", &url));
    assert(url.tls == 1 && url.port == 7777 && !strcmp(url.path, "/") &&
           !strcmp(url.address, "example.org"));
    assert(wsj_parse_url("was://host:7777", &url) && url.tls);
    assert(wsj_parse_url("ws://127.0.0.1:8765/stream?device=1", &url));
    assert(!url.tls && url.port == 8765 && !strcmp(url.path, "/stream?device=1"));
    assert(wsj_parse_url("wss://localhost?test=1", &url));
    assert(url.port == 443 && !strcmp(url.path, "/?test=1"));
    assert(wsj_parse_url("ws://[::1]:8080/", &url));
    assert(!strcmp(url.address, "::1"));
    assert(!wsj_parse_url("http://host:7777", &url));
    assert(!wsj_parse_url("ws://name:secret@localhost/", &url));
    assert(!wsj_parse_url("wss://host:65536/", &url));
    assert(!wsj_parse_url("ws://host/path#fragment", &url));
    assert(!wsj_parse_url("ws://host/path\r\n", &url));

    wsj_schema s = {0};
    assert(wsj_add_selector(&s, "data:7"));
    assert(wsj_add_selector(&s, "temperature"));
    assert(wsj_add_selector(&s, "data[3]"));
    assert(wsj_add_selector(&s, "data:list"));
    assert(wsj_add_selector(&s, "humidity"));
    assert(s.outlets == 11 && s.count == 5);
    assert(!wsj_add_selector(&s, "invalid:0"));
    assert(!wsj_add_selector(&s, "invalid[3"));
    assert(!wsj_add_selector(&s, "invalid[]"));
    assert(!wsj_add_selector(&s, "invalid:64"));
    const char *msg = "{\"data\":[1,2,3,4,5,6,7],\"temperature\":22.4}";
    wsj_event *ev = decode(msg, &s, 1);
    assert(ev->matched == 10 && !ev->error && !strcmp(ev->raw, msg));
    for (int i = 0; i < 7; ++i) assert(json_integer_value(ev->values[i]) == i + 1);
    assert(json_real_value(ev->values[7]) == 22.4);
    assert(json_integer_value(ev->values[8]) == 4);
    assert(json_array_size(ev->values[9]) == 7 && !ev->values[10]);
    wsj_event_free(ev);

    ev = decode("{\"data\":[1,2],\"humidity\":61}", &s, 0);
    assert(ev->matched == 2 && ev->error && !strcmp(ev->error, "array_length_mismatch"));
    assert(!ev->values[0] && !ev->values[8] && json_array_size(ev->values[9]) == 2);
    assert(json_integer_value(ev->values[10]) == 61 && !ev->raw);
    wsj_event_free(ev);

    ev = decode("{\"unrelated\":123}", &s, 1);
    assert(!ev->matched && !ev->error && ev->raw);
    wsj_event_free(ev);
    ev = decode("bad JSON", &s, 1);
    assert(!ev->matched && !strcmp(ev->error, "invalid_json") && !strcmp(ev->raw, "bad JSON"));
    wsj_event_free(ev);
    ev = decode("{\"data\":[1],\"data\":[2]}", &s, 0);
    assert(!ev->matched && !strcmp(ev->error, "invalid_json"));
    wsj_event_free(ev);

    wsj_schema root = {0};
    assert(wsj_add_selector(&root, "@root:3"));
    ev = decode("[true,\"abc\",null]", &root, 0);
    assert(ev->matched == 3 && json_is_true(ev->values[0]) && json_is_string(ev->values[1]) &&
           json_is_null(ev->values[2]));
    wsj_event_free(ev);
    assert(wsj_valid_protocol("netchimes.v2"));
    assert(wsj_valid_protocol(""));
    assert(!wsj_valid_protocol("a,b"));
    assert(!wsj_valid_protocol("a b"));
    assert(!wsj_valid_protocol("a\r\n"));
    wsj_schema nested={0};
    assert(wsj_add_selector(&nested,"@path/sensors/0/id"));
    assert(wsj_add_selector(&nested,"@path/a~1b/0:list"));
    ev=decode("{\"sensors\":[{\"id\":\"nrf52840:0123456789abcdef\"}],\"a/b\":[[1,2]]}",&nested,0);
    assert(!ev->error&&ev->matched==2);
    assert(!strcmp(json_string_value(ev->values[0]),"nrf52840:0123456789abcdef"));
    assert(json_array_size(ev->values[1])==2);
    wsj_event_free(ev);
    char large[100000];
    memset(large,' ',sizeof(large));
    large[0]='{';large[1]='}';
    wsj_schema document={.outlets=1,.document=1};
    ev=wsj_decode(large,sizeof(large),&document,0);
    assert(ev&&ev->matched==1&&ev->wire_len==sizeof(large)&&json_is_object(ev->root));
    wsj_event_free(ev);
    puts("JSON selector grammar, field mapping, debug capture and URL parsing passed.");
    return 0;
}
