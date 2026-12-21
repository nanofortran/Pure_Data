#include "encoder.h"
#include <lame/lame.h>
#include <vorbis/vorbisenc.h>
#include <ogg/ogg.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <unistd.h>

struct ic_encoder {
    ic_format format;
    int channels;
    lame_t lame;
    unsigned char mp3[IC_CHUNK * 2 + 7200];
    vorbis_info vi;
    vorbis_comment vc;
    vorbis_dsp_state vd;
    vorbis_block vb;
    ogg_stream_state os;
    int vi_ok, vc_ok, vd_ok, vb_ok, os_ok;
};

static _Atomic unsigned serial_counter = 0;

void ic_encoder_free(ic_encoder *e)
{
    if (!e) return;
    if (e->lame) lame_close(e->lame);
    if (e->os_ok) ogg_stream_clear(&e->os);
    if (e->vb_ok) vorbis_block_clear(&e->vb);
    if (e->vd_ok) vorbis_dsp_clear(&e->vd);
    if (e->vc_ok) vorbis_comment_clear(&e->vc);
    if (e->vi_ok) vorbis_info_clear(&e->vi);
    free(e);
}

ic_encoder *ic_encoder_new(ic_format format, int channels, int rate,
                           int bitrate, float quality, const char *name,
                           const char *description, const char *genre)
{
    ic_encoder *e = calloc(1, sizeof(*e));
    if (!e) return NULL;
    e->format = format;
    e->channels = channels;
    if (format == IC_MP3) {
        e->lame = lame_init();
        if (!e->lame) goto fail;
        if (lame_set_num_channels(e->lame, channels) < 0 ||
            lame_set_in_samplerate(e->lame, rate) < 0 ||
            lame_set_out_samplerate(e->lame, rate) < 0 ||
            lame_set_mode(e->lame, channels == 1 ? MONO : JOINT_STEREO) < 0 ||
            lame_set_VBR(e->lame, vbr_off) < 0 ||
            lame_set_brate(e->lame, bitrate) < 0 ||
            lame_set_quality(e->lame, 3) < 0 ||
            lame_set_bWriteVbrTag(e->lame, 0) < 0) goto fail;
        lame_set_write_id3tag_automatic(e->lame, 0);
        if (lame_init_params(e->lame) < 0) goto fail;
        if (lame_get_out_samplerate(e->lame) != rate ||
            lame_get_brate(e->lame) != bitrate) goto fail;
    } else {
        vorbis_info_init(&e->vi);
        e->vi_ok = 1;
        if (vorbis_encode_init_vbr(&e->vi, channels, rate, quality)) goto fail;
        vorbis_comment_init(&e->vc);
        e->vc_ok = 1;
        vorbis_comment_add_tag(&e->vc, "ENCODER", "Pd icecast~");
        if (*name) vorbis_comment_add_tag(&e->vc, "TITLE", (char *)name);
        if (*description) vorbis_comment_add_tag(&e->vc, "DESCRIPTION", (char *)description);
        if (*genre) vorbis_comment_add_tag(&e->vc, "GENRE", (char *)genre);
        if (vorbis_analysis_init(&e->vd, &e->vi)) goto fail;
        e->vd_ok = 1;
        if (vorbis_block_init(&e->vd, &e->vb)) goto fail;
        e->vb_ok = 1;
        unsigned serial = (unsigned)getpid() * 2654435761u;
        serial += atomic_fetch_add(&serial_counter, 1);
        if (ogg_stream_init(&e->os, (int)(serial & 0x7fffffff))) goto fail;
        e->os_ok = 1;
    }
    return e;
fail:
    ic_encoder_free(e);
    return NULL;
}

static int ic_page(ogg_page *page, ic_sink sink, void *context)
{
    return sink(context, page->header, (size_t)page->header_len) &&
           sink(context, page->body, (size_t)page->body_len);
}

int ic_encoder_headers(ic_encoder *e, ic_sink sink, void *context)
{
    if (e->format == IC_MP3) return 1;
    ogg_packet header, comments, books;
    ogg_page page;
    if (vorbis_analysis_headerout(&e->vd, &e->vc, &header, &comments, &books) ||
        ogg_stream_packetin(&e->os, &header) ||
        ogg_stream_packetin(&e->os, &comments) ||
        ogg_stream_packetin(&e->os, &books)) return 0;
    while (ogg_stream_flush(&e->os, &page))
        if (!ic_page(&page, sink, context)) return 0;
    return 1;
}

static int ic_vorbis_drain(ic_encoder *e, ic_sink sink, void *context)
{
    ogg_packet packet;
    ogg_page page;
    int result;
    while ((result = vorbis_analysis_blockout(&e->vd, &e->vb)) == 1) {
        if (vorbis_analysis(&e->vb, NULL) || vorbis_bitrate_addblock(&e->vb))
            return 0;
        while ((result = vorbis_bitrate_flushpacket(&e->vd, &packet)) == 1) {
            if (ogg_stream_packetin(&e->os, &packet)) return 0;
            while (ogg_stream_pageout(&e->os, &page))
                if (!ic_page(&page, sink, context)) return 0;
        }
        if (result < 0) return 0;
    }
    return result == 0;
}

int ic_encoder_write(ic_encoder *e, const float *left, const float *right,
                     int n, ic_sink sink, void *context)
{
    if (n <= 0 || n > IC_CHUNK) return 0;
    if (e->format == IC_MP3) {
        int size = lame_encode_buffer_ieee_float(e->lame, left,
                          e->channels == 1 ? left : right, n,
                          e->mp3, sizeof(e->mp3));
        return size >= 0 && (size == 0 || sink(context, e->mp3, (size_t)size));
    }
    float **buffer = vorbis_analysis_buffer(&e->vd, n);
    if (!buffer) return 0;
    memcpy(buffer[0], left, n * sizeof(float));
    if (e->channels == 2) memcpy(buffer[1], right, n * sizeof(float));
    if (vorbis_analysis_wrote(&e->vd, n)) return 0;
    return ic_vorbis_drain(e, sink, context);
}

int ic_encoder_finish(ic_encoder *e, ic_sink sink, void *context)
{
    if (e->format == IC_MP3) {
        int size = lame_encode_flush(e->lame, e->mp3, sizeof(e->mp3));
        return size >= 0 && (size == 0 || sink(context, e->mp3, (size_t)size));
    }
    if (vorbis_analysis_wrote(&e->vd, 0) ||
        !ic_vorbis_drain(e, sink, context)) return 0;
    ogg_page page;
    while (ogg_stream_flush(&e->os, &page))
        if (!ic_page(&page, sink, context)) return 0;
    return 1;
}
