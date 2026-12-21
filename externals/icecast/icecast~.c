/* icecast~ - native Icecast source for Pd Vanilla, MP3 and Ogg Vorbis. */
#include "m_pd.h"
#include "stream.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

static t_class *icecast_class;

typedef struct {
    t_object object;
    t_float signal_scalar;
    t_inlet *right;
    t_outlet *out;
    t_clock *clock;
    ic_stream *stream;
    int channels;
    int last_phase;
    unsigned last_error;
} t_icecast;

static float clip_sample(t_sample v)
{
    if (!(v == v)) return 0; /* NaN */
    if (v > 1) return 1;
    if (v < -1) return -1;
    return (float)v;
}

static t_int *icecast_perform(t_int *w)
{
    ic_stream *s = (ic_stream *)w[1];
    int n = (int)w[2];
    const t_sample *left = (const t_sample *)w[3];
    const t_sample *right = (const t_sample *)w[4];
    if (!atomic_load_explicit(&s->capture, memory_order_acquire)) return w + 5;
    ic_ring *q = &s->ring;
    uint32_t h = atomic_load_explicit(&q->head, memory_order_relaxed);
    uint32_t t = atomic_load_explicit(&q->tail, memory_order_acquire);
    uint32_t free_frames = IC_RING_CAPACITY - (h - t);
    uint32_t frames = (uint32_t)n;
    if (frames > free_frames) {
        frames = free_frames;
        atomic_fetch_add_explicit(&q->dropped, (uint32_t)n - frames, memory_order_relaxed);
    }
    for (uint32_t i = 0; i < frames; ++i) {
        q->pcm[(h + i) & IC_RING_MASK][0] = clip_sample(left[i]);
        q->pcm[(h + i) & IC_RING_MASK][1] = s->channels == 2 ? clip_sample(right[i]) : 0;
    }
    atomic_store_explicit(&q->head, h + frames, memory_order_release);
    return w + 5;
}

static void icecast_dsp(t_icecast *x, t_signal **sp)
{
    if (!x->stream) return;
    atomic_store(&x->stream->rate, (int)sp[0]->s_sr);
    t_int args[4] = {(t_int)x->stream, (t_int)sp[0]->s_n,
        (t_int)sp[0]->s_vec, (t_int)(x->channels == 2 ? sp[1]->s_vec : sp[0]->s_vec)};
    dsp_addv(icecast_perform, 4, args);
}

static void out_float(t_icecast *x, const char *selector, t_float n)
{
    t_atom atom;
    SETFLOAT(&atom, n);
    outlet_anything(x->out, gensym(selector), 1, &atom);
}

static void out_symbol(t_icecast *x, const char *selector, const char *str)
{
    t_atom atom;
    SETSYMBOL(&atom, gensym(str));
    outlet_anything(x->out, gensym(selector), 1, &atom);
}

static void out_error(t_icecast *x, const ic_status *s)
{
    t_atom a[2];
    SETSYMBOL(a, gensym(s->error ? s->error : "unknown"));
    SETFLOAT(a + 1, s->error_code);
    outlet_anything(x->out, gensym("error"), 2, a);
}

static void icecast_poll(t_icecast *x, int force)
{
    ic_status s;
    ic_stream_status(x->stream, &s);
    if (force || x->last_phase != (int)s.phase) {
        x->last_phase = (int)s.phase;
        out_symbol(x, "state", ic_phase_name(s.phase));
        out_float(x, "connected", s.phase == IC_STREAMING);
    }
    if (s.error_serial != x->last_error) {
        x->last_error = s.error_serial;
        out_error(x, &s);
    }
    if (force) {
        ic_config c;
        pthread_mutex_lock(&x->stream->mutex);
        c = x->stream->config;
        pthread_mutex_unlock(&x->stream->mutex);
        out_symbol(x, "format", c.format == IC_OGG ? "ogg" : "mp3");
        out_symbol(x, "host", c.host);
        out_float(x, "port", c.port);
        out_symbol(x, "mount", ic_mount(&c));
        out_symbol(x, "name", c.name);
        out_float(x, "public", c.public_stream);
        out_float(x, "channels", x->channels);
        out_float(x, "samplerate", s.rate);
        if (c.format == IC_OGG) out_float(x, "quality", c.quality);
        else out_float(x, "bitrate", c.bitrate);
        out_float(x, "tls", c.tls);
        out_float(x, "reconnect", c.reconnect);
        out_float(x, "buffer_frames", (t_float)s.buffered);
        out_float(x, "dropped_frames", (t_float)s.dropped);
        out_float(x, "bytes_queued", (t_float)s.bytes_queued);
    }
}

static void icecast_tick(t_icecast *x)
{
    if (!x->stream) return;
    icecast_poll(x, 0);
    clock_delay(x->clock, 100);
}

static void icecast_status(t_icecast *x)
{
    if (x->stream) icecast_poll(x, 1);
}

static void icecast_connect(t_icecast *x)
{
    if (!x->stream) return;
    pthread_mutex_lock(&x->stream->mutex);
    int has_password = x->stream->config.password[0] != 0;
    pthread_mutex_unlock(&x->stream->mutex);
    if (!has_password) {
        pd_error(x, "icecast~: set a source password before connecting");
        return;
    }
    ic_stream_start(x->stream);
}

static void icecast_disconnect(t_icecast *x)
{
    if (x->stream) ic_stream_stop(x->stream);
}

/* Configuration edits are accepted only while no connection is requested.
   This includes reconnect backoff. Disconnect first to change settings. */
static int edit_begin(t_icecast *x)
{
    if (!x->stream) return 0;
    pthread_mutex_lock(&x->stream->mutex);
    if (!atomic_load(&x->stream->wanted)) return 1;
    pthread_mutex_unlock(&x->stream->mutex);
    pd_error(x, "icecast~: disconnect before changing configuration");
    return 0;
}
static void edit_end(t_icecast *x)
{
    pthread_mutex_unlock(&x->stream->mutex);
}

/* Reassemble Pd atoms as space-separated text. Reject control characters
   so no setting can inject extra HTTP headers. */
static int atoms_to_text(int argc, t_atom *argv, char *dest, size_t cap)
{
    size_t used = 0;
    dest[0] = 0;
    for (int i = 0; i < argc; ++i) {
        char scratch[IC_TEXT];
        const char *part;
        if (argv[i].a_type == A_SYMBOL) part = atom_getsymbol(argv + i)->s_name;
        else if (argv[i].a_type == A_FLOAT) {
            atom_string(argv + i, scratch, sizeof(scratch));
            part = scratch;
        } else return 0;
        size_t len = strlen(part);
        if (len + used + (i != 0) >= cap) return 0;
        for (size_t j = 0; j < len; ++j) {
            unsigned char ch = (unsigned char)part[j];
            if (ch < 32 || ch == 127) return 0;
        }
        if (i) dest[used++] = ' ';
        memcpy(dest + used, part, len);
        used += len;
        dest[used] = 0;
    }
    return 1;
}

static void icecast_text(t_icecast *x, t_symbol *sel, int argc, t_atom *argv)
{
    char text[IC_TEXT];
    const char *key = sel->s_name;
    if (!atoms_to_text(argc, argv, text, sizeof(text))) {
        pd_error(x, "icecast~: invalid or too-long %s (max %d bytes)", key, IC_TEXT - 1);
        return;
    }
    int single = !strcmp(key, "host") || !strcmp(key, "mount") ||
                 !strcmp(key, "username") || !strcmp(key, "url") ||
                 !strcmp(key, "password") || !strcmp(key, "cafile");
    if (single && argc > 1 && strcmp(key, "password") && strcmp(key, "cafile")) {
        pd_error(x, "icecast~: %s expects one atom", key);
        return;
    }
    if ((!strcmp(key, "host") || !strcmp(key, "username")) && !*text) {
        pd_error(x, "icecast~: %s must not be empty", key);
        return;
    }
    if (!strcmp(key, "host") && (strchr(text, '/') || strchr(text, ' '))) {
        pd_error(x, "icecast~: host must be a hostname or IP, without URL scheme or port");
        return;
    }
    if (!strcmp(key, "mount")) {
        if (!strcmp(text, "auto")) text[0] = 0;
        if (*text && (*text != '/' || text[1] == 0 || strchr(text, ' ') ||
                      strchr(text, '?') || strchr(text, '#'))) {
            pd_error(x, "icecast~: mount must be /path or auto");
            return;
        }
    }
    if (!edit_begin(x)) return;
    ic_config *c = &x->stream->config;
    char *field = !strcmp(key, "host") ? c->host :
        !strcmp(key, "mount") ? c->mount :
        !strcmp(key, "username") ? c->user :
        !strcmp(key, "password") ? c->password :
        !strcmp(key, "name") ? c->name :
        !strcmp(key, "description") ? c->description :
        !strcmp(key, "genre") ? c->genre :
        !strcmp(key, "url") ? c->url : c->cafile;
    memset(field, 0, IC_TEXT);
    memcpy(field, text, strlen(text) + 1);
    edit_end(x);
}

static void icecast_format(t_icecast *x, t_symbol *s)
{
    ic_format f;
    if (s == gensym("mp3")) f = IC_MP3;
    else if (s == gensym("ogg") || s == gensym("vorbis")) f = IC_OGG;
    else { pd_error(x, "icecast~: format must be mp3 or ogg"); return; }
    if (!edit_begin(x)) return;
    x->stream->config.format = f;
    edit_end(x);
}

static void icecast_number(t_icecast *x, t_symbol *sel, int argc, t_atom *argv)
{
    const char *key = sel->s_name;
    if (argc != 1 || argv[0].a_type != A_FLOAT) {
        pd_error(x, "icecast~: %s requires one number", key); return;
    }
    t_float f = atom_getfloat(argv);
    int valid = 0;
    if (!strcmp(key, "port")) valid = f >= 1 && f <= 65535 && f == (int)f;
    else if (!strcmp(key, "bitrate")) {
        const int rates[] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
        for (size_t i = 0; i < sizeof(rates)/sizeof(rates[0]); ++i)
            if (f == rates[i]) valid = 1;
    } else if (!strcmp(key, "quality")) valid = f >= -0.1f && f <= 1;
    else valid = f == 0 || f == 1;
    if (!valid) {
        pd_error(x, "icecast~: invalid %s value; see help patch", key);
        return;
    }
    if (!edit_begin(x)) return;
    ic_config *c = &x->stream->config;
    if (!strcmp(key, "port")) c->port = (int)f;
    else if (!strcmp(key, "bitrate")) c->bitrate = (int)f;
    else if (!strcmp(key, "quality")) c->quality = (float)f;
    else if (!strcmp(key, "tls")) c->tls = (int)f;
    else if (!strcmp(key, "public")) c->public_stream = (int)f;
    else c->reconnect = (int)f;
    edit_end(x);
}

static void icecast_free(t_icecast *x)
{
    if (x->clock) { clock_unset(x->clock); clock_free(x->clock); }
    if (x->right) inlet_free(x->right);
    ic_stream_destroy(x->stream);
}

static void *icecast_new(t_symbol *sel, int argc, t_atom *argv)
{
    (void)sel;
    int channels = 2;
    if (argc) {
        if (argc != 1 || argv[0].a_type != A_FLOAT ||
            (atom_getfloat(argv) != 1 && atom_getfloat(argv) != 2)) {
            pd_error(NULL, "icecast~: creation argument must be 1 or 2 channels");
            return NULL;
        }
        channels = (int)atom_getfloat(argv);
    }
    t_icecast *x = (t_icecast *)pd_new(icecast_class);
    x->channels = channels;
    x->last_phase = -1;
    x->last_error = 0;
    x->right = NULL;
    x->clock = NULL;
    x->stream = ic_stream_new(channels);
    if (!x->stream) {
        pd_error(x, "icecast~: could not initialize stream worker or lock-free buffer");
        pd_free((t_pd *)x);
        return NULL;
    }
    if (channels == 2) x->right = signalinlet_new(&x->object, 0);
    x->out = outlet_new(&x->object, &s_anything);
    x->clock = clock_new(x, (t_method)icecast_tick);
    clock_delay(x->clock, 100);
    return x;
}

void icecast_tilde_setup(void)
{
    ic_library_init();
    icecast_class = class_new(gensym("icecast~"), (t_newmethod)icecast_new,
        (t_method)icecast_free, sizeof(t_icecast), CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(icecast_class, t_icecast, signal_scalar);
    class_addmethod(icecast_class, (t_method)icecast_dsp, gensym("dsp"), A_CANT, 0);
    class_addmethod(icecast_class, (t_method)icecast_connect, gensym("connect"), 0);
    class_addmethod(icecast_class, (t_method)icecast_disconnect, gensym("disconnect"), 0);
    class_addmethod(icecast_class, (t_method)icecast_status, gensym("status"), 0);
    class_addmethod(icecast_class, (t_method)icecast_format, gensym("format"), A_SYMBOL, 0);
    const char *text[] = {"host", "mount", "username", "password", "name",
        "description", "genre", "url", "cafile"};
    for (size_t i = 0; i < sizeof(text)/sizeof(text[0]); ++i)
        class_addmethod(icecast_class, (t_method)icecast_text,
            gensym(text[i]), A_GIMME, 0);
    const char *numbers[] = {"port", "bitrate", "quality", "tls", "public", "reconnect"};
    for (size_t i = 0; i < sizeof(numbers)/sizeof(numbers[0]); ++i)
        class_addmethod(icecast_class, (t_method)icecast_number,
            gensym(numbers[i]), A_GIMME, 0);
    post("icecast~ 0.1.0: MP3 / Ogg Vorbis source client");
}
