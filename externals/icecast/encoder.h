#ifndef ICECAST_ENCODER_H
#define ICECAST_ENCODER_H
#include <stddef.h>
typedef enum { IC_MP3, IC_OGG } ic_format;
typedef struct ic_encoder ic_encoder;
typedef int (*ic_sink)(void *context, const unsigned char *data, size_t size);
#define IC_CHUNK 1024

ic_encoder *ic_encoder_new(ic_format format, int channels, int rate,
                           int bitrate, float quality, const char *name,
                           const char *description, const char *genre);
int ic_encoder_headers(ic_encoder *enc, ic_sink sink, void *context);
int ic_encoder_write(ic_encoder *enc, const float *left, const float *right,
                     int n, ic_sink sink, void *context);
int ic_encoder_finish(ic_encoder *enc, ic_sink sink, void *context);
void ic_encoder_free(ic_encoder *enc);
#endif
