#include "../compat.h"

#if defined(__linux__) || defined(__BSD__)

#include <stdio.h>
#include <stdbool.h>
#include <pulse/pulseaudio.h>

#include "macros.h"
#include "audio_api.h"

static struct {
    pa_mainloop *mainloop;
    pa_context *context;
    pa_stream *stream;
    pa_buffer_attr attr;
} pas;

static void pas_context_state_cb(pa_context *c, void *userdata) {
    switch (pa_context_get_state(c)) {
        case PA_CONTEXT_READY:
        case PA_CONTEXT_TERMINATED:
        case PA_CONTEXT_FAILED:
            *((bool *)userdata) = true;
            break;
        default:
            break;
    }
}

static void pas_stream_state_cb(pa_stream *s, void *userdata) {
    switch (pa_stream_get_state(s)) {
        case PA_STREAM_READY:
        case PA_STREAM_FAILED:
        case PA_STREAM_TERMINATED:
            *((bool *)userdata) = true;
            break;
        default:
            break;
    }
}

static bool audio_pulse_init(void) {
    // Create mainloop
    pas.mainloop = pa_mainloop_new();
    if (pas.mainloop == NULL) {
        return false;
    }
    
    // Create context and connect
    pas.context = pa_context_new(pa_mainloop_get_api(pas.mainloop), "Super Mario 64");
    if (pas.context == NULL) {
        goto fail;
    }
    
    bool done = false;
    pa_context_set_state_callback(pas.context, pas_context_state_cb, &done);
    
    if (pa_context_connect(pas.context, NULL, 0, NULL) < 0) {
        goto fail;
    }
    
    while (!done) {
        pa_mainloop_iterate(pas.mainloop, true, NULL);
    }
    pa_context_set_state_callback(pas.context, NULL, NULL);
    if (pa_context_get_state(pas.context) != PA_CONTEXT_READY) {
        goto fail;
    }
    
    // Create stream
    pa_sample_spec ss;
    ss.format = PA_SAMPLE_S16LE;
    ss.rate = 32000;
    ss.channels = 2;
    
    pa_buffer_attr attr;
    attr.maxlength = (1600 + 544 + 528 + 1600) * 4;
    attr.tlength = (528*2 + 544) * 4;
    attr.prebuf = 1500 * 4;
    attr.minreq = 161 * 4;
    attr.fragsize = (uint32_t)-1;
    
    pas.stream = pa_stream_new(pas.context, "mario", &ss, NULL);
    if (pas.stream == NULL) {
        goto fail;
    }
    
    done = false;
    pa_stream_set_state_callback(pas.stream, pas_stream_state_cb, &done);
    if (pa_stream_connect_playback(pas.stream, NULL, &attr, PA_STREAM_ADJUST_LATENCY, NULL, NULL) < 0) {
        goto fail;
    }
    
    while (!done) {
        pa_mainloop_iterate(pas.mainloop, true, NULL);
    }
    pa_stream_set_state_callback(pas.stream, NULL, NULL);
    if (pa_stream_get_state(pas.stream) != PA_STREAM_READY) {
        goto fail;
    }
    
    const pa_buffer_attr *applied_attr = pa_stream_get_buffer_attr(pas.stream);
    printf("maxlength: %u\ntlength: %u\nprebuf: %u\nminreq: %u\nfragsize: %u\n",
           applied_attr->maxlength, applied_attr->tlength, applied_attr->prebuf, applied_attr->minreq, applied_attr->fragsize);
    pas.attr = *applied_attr;
    
    return true;

fail:
    if (pas.stream != NULL) {
        pa_stream_unref(pas.stream);
        pas.stream = NULL;
    }
    if (pas.context != NULL) {
        pa_context_disconnect(pas.context);
        pa_context_unref(pas.context);
        pas.context = NULL;
    }
    if (pas.mainloop != NULL) {
        pa_mainloop_free(pas.mainloop);
        pas.mainloop = NULL;
    }
    return false;
}

// Audio shares the game thread. Service pending events without waiting for the server.
static size_t pas_writable(void) {
    for (int i = 0; i < 8; i++) {
        int dispatched = pa_mainloop_iterate(pas.mainloop, false, NULL);
        if (dispatched < 0 || pa_stream_get_state(pas.stream) != PA_STREAM_READY) {
            return 0;
        }
        if (dispatched == 0) {
            break;
        }
    }

    size_t writable = pa_stream_writable_size(pas.stream);
    return writable == (size_t)-1 ? 0 : writable;
}

static int audio_pulse_buffered(void) {
    size_t writable = pas_writable();
    return writable < pas.attr.tlength ? (pas.attr.tlength - writable) / 4 : 0;
}

static int audio_pulse_get_desired_buffered(void) {
    // The server can negotiate a smaller target. Leave room for the
    // sample-count controller to switch back to shorter audio frames.
    unsigned int half_target = pas.attr.tlength / (2 * 4);
    return half_target < 1100 ? half_target : 1100;
}

static void audio_pulse_play(const uint8_t *buf, size_t len) {
    size_t writable = pas_writable();
    if (writable == 0 || len == 0) {
        return;
    }

    // A request can be smaller than one game frame. Allow the full frame
    // when it fits in the stream buffer, even if it exceeds the target latency.
    size_t buffered = writable < pas.attr.tlength ? pas.attr.tlength - writable : 0;
    if (buffered >= pas.attr.maxlength) {
        return;
    }
    if (len > pas.attr.maxlength - buffered) {
        len = (pas.attr.maxlength - buffered) / 4 * 4;
    }

    // NULL makes PulseAudio copy the stack buffer before this frame returns.
    if (len && pa_stream_write(pas.stream, buf, len, NULL, 0, PA_SEEK_RELATIVE) < 0) {
        fprintf(stderr, "pa_stream_write failed\n");
    }
    pa_mainloop_iterate(pas.mainloop, false, NULL);
}

struct AudioAPI audio_pulse = {
    audio_pulse_init,
    audio_pulse_buffered,
    audio_pulse_get_desired_buffered,
    audio_pulse_play
};

#endif
