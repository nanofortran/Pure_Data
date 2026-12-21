#ifndef ICECAST_STREAM_H
#define ICECAST_STREAM_H
#include "encoder.h"
#include "ring.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>

#define IC_TEXT 512

typedef struct {
    char host[IC_TEXT], mount[IC_TEXT], user[IC_TEXT], password[IC_TEXT];
    char name[IC_TEXT], description[IC_TEXT], genre[IC_TEXT], url[IC_TEXT];
    char cafile[IC_TEXT];
    int port, bitrate, tls, public_stream, reconnect;
    float quality;
    ic_format format;
} ic_config;

typedef enum {
    IC_IDLE, IC_WAITING_DSP, IC_CONNECTING, IC_STREAMING,
    IC_RETRYING, IC_DISCONNECTING, IC_ERROR
} ic_phase;

typedef struct {
    pthread_mutex_t mutex; /* config and status only; never acquired by DSP */
    ic_config config;
    ic_phase phase;
    const char *error;
    int error_code;
    unsigned error_serial;
    _Atomic unsigned refs, generation;
    _Atomic int wanted, quit, capture, rate;
    _Atomic uint64_t bytes_queued;
    int channels;
    ic_ring ring;
} ic_stream;

typedef struct {
    ic_phase phase;
    const char *error;
    int error_code;
    unsigned error_serial;
    int wanted;
    int rate;
    uint32_t buffered, dropped;
    uint64_t bytes_queued;
} ic_status;

void ic_library_init(void);
ic_stream *ic_stream_new(int channels);
void ic_stream_destroy(ic_stream *s);
void ic_stream_start(ic_stream *s);
void ic_stream_stop(ic_stream *s);
void ic_stream_status(ic_stream *s, ic_status *status);
const char *ic_phase_name(ic_phase phase);
const char *ic_mount(const ic_config *c);
#endif
