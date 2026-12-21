#include "stream.h"
#include <shout/shout.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>

#define IC_CONNECT_TIMEOUT_MS 12000
#define IC_IDLE_TIMEOUT_MS 5000
#define IC_QUEUE_LIMIT (128u * 1024u)

typedef struct {
    ic_stream *stream;
    shout_t *shout;
    int error;
} ic_network;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static void wait_ms(unsigned ms)
{
    struct timespec ts = { ms / 1000u, (long)(ms % 1000u) * 1000000L };
    nanosleep(&ts, NULL);
}

static int pending(ic_stream *s, unsigned g)
{
    return !atomic_load(&s->quit) && atomic_load(&s->wanted) &&
           atomic_load(&s->generation) == g;
}

static void update(ic_stream *s, unsigned g, ic_phase phase,
                   const char *error, int code, int stop)
{
    pthread_mutex_lock(&s->mutex);
    if (atomic_load(&s->generation) == g && !atomic_load(&s->quit)) {
        s->phase = phase;
        if (error) {
            s->error = error;
            s->error_code = code;
            ++s->error_serial;
        }
        if (stop) atomic_store(&s->wanted, 0);
    }
    pthread_mutex_unlock(&s->mutex);
}

const char *ic_mount(const ic_config *c)
{
    return c->mount[0] ? c->mount : (c->format == IC_OGG ? "/stream.ogg" : "/stream.mp3");
}

const char *ic_phase_name(ic_phase p)
{
    static const char *names[] = {"idle", "waiting_dsp", "connecting",
        "streaming", "reconnecting", "disconnecting", "error"};
    return names[(unsigned)p < sizeof(names)/sizeof(names[0]) ? p : IC_ERROR];
}

static void defaults(ic_config *c)
{
    memset(c, 0, sizeof(*c));
    strcpy(c->host, "localhost");
    strcpy(c->user, "source");
    strcpy(c->name, "Pure Data stream");
    c->port = 8000;
    c->format = IC_MP3;
    c->bitrate = 128;
    c->quality = 0.4f;
    c->reconnect = 1;
    c->tls = 1;
}

void ic_library_init(void)
{
    /* Process lifetime: a deleted Pd object must not shut down libshout
       while another object (or another external) is using it. */
    shout_init();
}

static int busy(int rc)
{
    return rc == SHOUTERR_BUSY || rc == SHOUTERR_RETRY;
}

static const char *network_error(int rc)
{
    switch (rc) {
    case SHOUTERR_NOLOGIN: return "authentication_or_mount_rejected";
    case SHOUTERR_TLSBADCERT: return "tls_certificate_rejected";
    case SHOUTERR_NOTLS: return "tls_unavailable";
    case SHOUTERR_UNSUPPORTED: return "unsupported_configuration";
    case SHOUTERR_NOCONNECT: return "connection_failed";
    case SHOUTERR_MALLOC: return "out_of_memory";
    default: return "network_error";
    }
}

static int fatal_network(int rc)
{
    return rc == SHOUTERR_NOLOGIN || rc == SHOUTERR_TLSBADCERT ||
           rc == SHOUTERR_NOTLS || rc == SHOUTERR_UNSUPPORTED ||
           rc == SHOUTERR_MALLOC || rc == SHOUTERR_INSANE;
}

/* Configure every source connection independently. No Pd function here. */
static int configure(shout_t *sh, const ic_config *c, int channels, int rate)
{
    int rc;
    char info[32];
#define IC_SET(expr) do { rc = (expr); if (rc != SHOUTERR_SUCCESS) return rc; } while (0)
    IC_SET(shout_set_host(sh, c->host));
    IC_SET(shout_set_port(sh, (unsigned short)c->port));
    IC_SET(shout_set_user(sh, c->user));
    IC_SET(shout_set_password(sh, c->password));
    IC_SET(shout_set_mount(sh, ic_mount(c)));
    IC_SET(shout_set_protocol(sh, SHOUT_PROTOCOL_HTTP));
    IC_SET(shout_set_content_format(sh,
        c->format == IC_OGG ? SHOUT_FORMAT_OGG : SHOUT_FORMAT_MP3,
        SHOUT_USAGE_AUDIO, NULL));
    IC_SET(shout_set_tls(sh, c->tls ? SHOUT_TLS_RFC2818 : SHOUT_TLS_DISABLED));
    if (c->tls && c->cafile[0]) IC_SET(shout_set_ca_file(sh, c->cafile));
    IC_SET(shout_set_nonblocking(sh, 1));
    IC_SET(shout_set_public(sh, (unsigned)c->public_stream));
    IC_SET(shout_set_agent(sh, "Pd icecast~/0.1.0"));
    IC_SET(shout_set_meta(sh, SHOUT_META_NAME, c->name));
    if (c->description[0]) IC_SET(shout_set_meta(sh, SHOUT_META_DESCRIPTION, c->description));
    if (c->genre[0]) IC_SET(shout_set_meta(sh, SHOUT_META_GENRE, c->genre));
    if (c->url[0]) IC_SET(shout_set_meta(sh, SHOUT_META_URL, c->url));
    snprintf(info, sizeof(info), "%d", channels);
    IC_SET(shout_set_audio_info(sh, SHOUT_AI_CHANNELS, info));
    snprintf(info, sizeof(info), "%d", rate);
    IC_SET(shout_set_audio_info(sh, SHOUT_AI_SAMPLERATE, info));
    if (c->format == IC_MP3) {
        snprintf(info, sizeof(info), "%d", c->bitrate);
        IC_SET(shout_set_audio_info(sh, SHOUT_AI_BITRATE, info));
    } else {
        snprintf(info, sizeof(info), "%.1f", (double)c->quality * 10);
        IC_SET(shout_set_audio_info(sh, SHOUT_AI_QUALITY, info));
    }
#undef IC_SET
    return SHOUTERR_SUCCESS;
}

static int queue_bytes(void *context, const unsigned char *data, size_t size)
{
    ic_network *net = context;
    if (!size) return 1;
    ssize_t q = shout_queuelen(net->shout);
    if (q < 0 || (size_t)q + size > IC_QUEUE_LIMIT) {
        net->error = SHOUTERR_SOCKET;
        return 0;
    }
    /* The encoder outputs complete valid stream bytes. Our source clock is
       Pd DSP, so no libshout parser/timing loop is required. */
    ssize_t sent = shout_send_raw(net->shout, data, size);
    if (sent != (ssize_t)size) {
        net->error = shout_get_errno(net->shout);
        if (net->error == SHOUTERR_SUCCESS) net->error = SHOUTERR_SOCKET;
        return 0;
    }
    atomic_fetch_add_explicit(&net->stream->bytes_queued, size, memory_order_relaxed);
    return 1;
}

static int flush_queue(ic_network *net)
{
    int rc = shout_send(net->shout, NULL, 0);
    if (rc == SHOUTERR_SUCCESS || busy(rc)) return 1;
    net->error = rc;
    return 0;
}

static void release(ic_stream *s)
{
    if (atomic_fetch_sub(&s->refs, 1) == 1) {
        pthread_mutex_destroy(&s->mutex);
        memset(s->config.password, 0, sizeof(s->config.password));
        free(s);
    }
}

static void retry_wait(ic_stream *s, unsigned g, unsigned ms)
{
    uint64_t until = now_ms() + ms;
    while (pending(s, g) && now_ms() < until) wait_ms(20);
}

static void *worker(void *arg)
{
    ic_stream *s = arg;
    unsigned last_generation = 0;
    unsigned retry_ms = 1000;
    while (!atomic_load(&s->quit)) {
        ic_config cfg;
        unsigned g;
        pthread_mutex_lock(&s->mutex);
        g = atomic_load(&s->generation);
        int wanted = atomic_load(&s->wanted);
        if (wanted) cfg = s->config;
        else if (s->phase == IC_DISCONNECTING) s->phase = IC_IDLE;
        pthread_mutex_unlock(&s->mutex);
        if (!wanted) {
            wait_ms(20);
            continue;
        }
        if (g != last_generation) {
            retry_ms = 1000;
            last_generation = g;
        }

        int rate = atomic_load(&s->rate);
        if (!rate) {
            update(s, g, IC_WAITING_DSP, NULL, 0, 0);
            wait_ms(50);
            continue;
        }
        if (rate != 32000 && rate != 44100 && rate != 48000) {
            update(s, g, IC_ERROR, "unsupported_sample_rate", rate, 1);
            continue;
        }

        const char *error = NULL;
        int error_code = 0, fatal = 0, connected = 0, rate_changed = 0;
        shout_t *sh = NULL;
        ic_encoder *enc = NULL;
        ic_network net = {s, NULL, 0};
        uint64_t connected_at = 0;

        atomic_store(&s->capture, 0);
        ic_ring_discard(&s->ring);
        update(s, g, IC_CONNECTING, NULL, 0, 0);
        enc = ic_encoder_new(cfg.format, s->channels, rate, cfg.bitrate,
                             cfg.quality, cfg.name, cfg.description, cfg.genre);
        if (!enc) { error = "encoder_init_failed"; fatal = 1; goto end; }
        sh = shout_new();
        if (!sh) { error = "out_of_memory"; fatal = 1; goto end; }
        net.shout = sh;
        int rc = configure(sh, &cfg, s->channels, rate);
        if (rc != SHOUTERR_SUCCESS) {
            error = "connection_configuration_failed";
            error_code = rc;
            fatal = 1;
            goto end;
        }
        if (!pending(s, g)) goto end;
        uint64_t deadline = now_ms() + IC_CONNECT_TIMEOUT_MS;
        rc = shout_open(sh);
        if (rc == SHOUTERR_SUCCESS) rc = SHOUTERR_CONNECTED;
        while (busy(rc) && pending(s, g) && now_ms() < deadline) {
            wait_ms(10);
            rc = shout_get_connected(sh);
        }
        if (!pending(s, g)) goto end;
        if (rc != SHOUTERR_CONNECTED) {
            error = busy(rc) ? "connection_timeout" : network_error(rc);
            error_code = rc;
            fatal = fatal_network(rc);
            goto end;
        }
        connected = 1;
        connected_at = now_ms();

        if (!ic_encoder_headers(enc, queue_bytes, &net)) {
            error = net.error ? network_error(net.error) : "encoder_header_failed";
            error_code = net.error;
            goto end;
        }
        if (!pending(s, g)) goto end;
        ic_ring_discard(&s->ring);
        atomic_store(&s->capture, 1);
        update(s, g, IC_STREAMING, NULL, 0, 0);
        float left[IC_CHUNK], right[IC_CHUNK];
        uint64_t last_audio = now_ms();
        uint64_t next_block = last_audio;
        while (pending(s, g)) {
            if (atomic_load(&s->rate) != rate) {
                rate_changed = 1;
                break;
            }
            if (!flush_queue(&net)) {
                error = network_error(net.error);
                error_code = net.error;
                break;
            }
            uint64_t now = now_ms();
            /* DSP controls the stream clock. A modest catch-up allowance
               handles short scheduler jitter without sending an offline render
               to Icecast at unlimited speed. */
            if (ic_ring_count(&s->ring) >= IC_CHUNK && now + 50 >= next_block) {
                uint32_t n = ic_ring_read(&s->ring, left, right, IC_CHUNK);
                if (!ic_encoder_write(enc, left, right, (int)n, queue_bytes, &net)) {
                    error = net.error ? network_error(net.error) : "encoder_write_failed";
                    error_code = net.error;
                    break;
                }
                last_audio = now;
                if (now > next_block + 100) next_block = now;
                next_block += (1000u * IC_CHUNK) / (unsigned)rate;
            } else {
                if (now - last_audio > IC_IDLE_TIMEOUT_MS) {
                    error = "no_dsp_audio";
                    break;
                }
                wait_ms(3);
            }
        }
end:
        atomic_store(&s->capture, 0);
        /* A deliberate disconnect or rate change gets a short, best-effort
           encoder flush, including the Vorbis EOS. Network failures don't. */
        if (connected && !error && !atomic_load(&s->quit)) {
            if (ic_encoder_finish(enc, queue_bytes, &net)) {
                uint64_t until = now_ms() + 250;
                while (shout_queuelen(sh) > 0 && now_ms() < until &&
                       !atomic_load(&s->quit)) {
                    if (!flush_queue(&net)) break;
                    wait_ms(5);
                }
            }
        }
        if (sh) {
            shout_close(sh);
            shout_free(sh);
        }
        ic_encoder_free(enc);
        ic_ring_discard(&s->ring);
        if (!pending(s, g)) continue;
        if (rate_changed) {
            /* New stream headers are necessary for a new sample rate. */
            update(s, g, IC_RETRYING, "sample_rate_changed", 0, 0);
            retry_wait(s, g, 250);
            continue;
        }
        if (error) {
            if (!cfg.reconnect || fatal) {
                update(s, g, IC_ERROR, error, error_code, 1);
                continue;
            }
            if (connected_at && now_ms() - connected_at >= 10000) retry_ms = 1000;
            update(s, g, IC_RETRYING, error, error_code, 0);
            retry_wait(s, g, retry_ms);
            if (retry_ms < 30000) retry_ms = retry_ms > 15000 ? 30000 : retry_ms * 2;
        }
    }
    release(s);
    return NULL;
}

ic_stream *ic_stream_new(int channels)
{
    ic_stream *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    if (pthread_mutex_init(&s->mutex, NULL)) { free(s); return NULL; }
    defaults(&s->config);
    s->channels = channels;
    s->phase = IC_IDLE;
    atomic_init(&s->refs, 2);
    atomic_init(&s->generation, 0);
    atomic_init(&s->wanted, 0);
    atomic_init(&s->quit, 0);
    atomic_init(&s->capture, 0);
    atomic_init(&s->rate, 0);
    atomic_init(&s->bytes_queued, 0);
    ic_ring_init(&s->ring);
    /* Reject platforms that would silently put locks into the DSP routine. */
    if (!atomic_is_lock_free(&s->capture) || !atomic_is_lock_free(&s->rate) ||
        !atomic_is_lock_free(&s->ring.head) || !atomic_is_lock_free(&s->ring.tail) ||
        !atomic_is_lock_free(&s->ring.dropped)) {
        pthread_mutex_destroy(&s->mutex);
        free(s);
        return NULL;
    }
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) goto fail;
    if (pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED)) {
        pthread_attr_destroy(&attr);
        goto fail;
    }
    pthread_t thread;
    int rc = pthread_create(&thread, &attr, worker, s);
    pthread_attr_destroy(&attr);
    if (rc) goto fail;
    return s;
fail:
    pthread_mutex_destroy(&s->mutex);
    free(s);
    return NULL;
}

void ic_stream_start(ic_stream *s)
{
    pthread_mutex_lock(&s->mutex);
    if (!atomic_load(&s->wanted)) {
        s->phase = IC_CONNECTING;
        atomic_fetch_add(&s->generation, 1);
        atomic_store(&s->wanted, 1);
    }
    pthread_mutex_unlock(&s->mutex);
}

void ic_stream_stop(ic_stream *s)
{
    pthread_mutex_lock(&s->mutex);
    if (atomic_load(&s->wanted)) {
        atomic_store(&s->capture, 0);
        atomic_store(&s->wanted, 0);
        atomic_fetch_add(&s->generation, 1);
        s->phase = IC_DISCONNECTING;
    } else if (s->phase == IC_ERROR) {
        s->phase = IC_IDLE;
    }
    pthread_mutex_unlock(&s->mutex);
}

void ic_stream_destroy(ic_stream *s)
{
    if (!s) return;
    atomic_store(&s->capture, 0);
    atomic_store(&s->quit, 1);
    /* Detached worker owns its independent state until it exits. Deleting an
       object cannot block Pd in DNS or TLS teardown. No Pd pointer is retained. */
    release(s);
}

void ic_stream_status(ic_stream *s, ic_status *status)
{
    pthread_mutex_lock(&s->mutex);
    status->phase = s->phase;
    status->error = s->error;
    status->error_code = s->error_code;
    status->error_serial = s->error_serial;
    status->wanted = atomic_load(&s->wanted);
    pthread_mutex_unlock(&s->mutex);
    status->rate = atomic_load(&s->rate);
    status->buffered = ic_ring_count(&s->ring);
    status->dropped = atomic_load(&s->ring.dropped);
    status->bytes_queued = atomic_load(&s->bytes_queued);
}
