#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L
#include "clip.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Pre-scale video while loading. Keep no file descriptors, audio output devices or
 * external decoder processes. The largest retained clip is 23 MiB of RGB frames. */
#define MAX_VIDEO_FRAMES 135u
#define MAX_AUDIO_BYTES (16u * 1024u * 1024u)
#define MAX_VIDEO_BYTES (192u * 1024u * 1024u)

void lilt_track_clear(LiltTrack *t) {
    g_clear_pointer(&t->clip, g_bytes_unref);
    g_clear_pointer(&t->name, g_free);
    *t = (LiltTrack){0};
}

void lilt_track_set(LiltTrack *t, LiltKind mode) {
    g_return_if_fail(mode == LILT_TRACK_OFF || mode == LILT_BLUE ||
                     mode == LILT_DARK || mode == LILT_SILENT);
    lilt_track_clear(t);
    t->kind = mode;
    if (mode == LILT_SILENT) t->rate = 48000;
    if (mode == LILT_BLUE || mode == LILT_DARK) {
        t->w = LILT_VIDEO_WIDTH;
        t->h = LILT_VIDEO_HEIGHT;
    }
}

static gboolean fail(GError **err, const char *msg) {
    g_set_error_literal(err, G_FILE_ERROR, G_FILE_ERROR_INVAL, msg);
    return FALSE;
}

static guint32 le32(const guint8 *b) {
    return b[0] | ((guint32)b[1] << 8) | ((guint32)b[2] << 16) | ((guint32)b[3] << 24);
}
static guint16 le16(const guint8 *b) {
    return b[0] | ((guint16)b[1] << 8);
}

static gboolean parse_wav(FILE *f, LiltTrack *t, guint64 size, GError **err) {
    guint8 hdr[16];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) ||
        memcmp(hdr+8, "WAVE", 4) || (guint64)le32(hdr+4)+8 != size)
        return fail(err, "Choose a complete RIFF/WAVE file.");
    guint64 left = size - 12;
    for (int i = 0; i < 128 && left >= 8 && fread(hdr,1,8,f)==8; ++i) {
        guint32 bytes = le32(hdr+4);
        guint64 padded = (guint64)bytes + (bytes & 1);
        if (padded > left - 8) break;
        left -= padded + 8;
        if (!memcmp(hdr, "fmt ", 4)) {
            if (t->channels || bytes < 16 || fread(hdr,1,16,f) != 16) break;
            t->channels = le16(hdr+2);
            t->rate = le32(hdr+4);
            if (le16(hdr) != 1 || le16(hdr+14) != 16 ||
                !(t->channels == 1 || t->channels == 2) ||
                t->rate < 8000 || t->rate > 96000 ||
                le16(hdr+12) != 2 * t->channels ||
                le32(hdr+8) != t->rate * 2 * t->channels)
                return fail(err, "Use 16-bit PCM WAV, mono or stereo, at 8–96 kHz.");
            padded -= 16;
        } else if (!memcmp(hdr, "data", 4)) {
            if (!t->channels || !bytes || bytes % (2 * t->channels)) break;
            if (bytes > MAX_AUDIO_BYTES)
                return fail(err, "Select a WAV clip up to 16 MiB of PCM.");
            guint8 *pcm = g_try_malloc(bytes);
            if (!pcm) return fail(err, "Not enough memory to preview this track.");
            if (fread(pcm, 1, bytes, f) != bytes) { g_free(pcm); break; }
            t->clip = g_bytes_new_take(pcm, bytes);
            t->count = bytes / (2 * t->channels);
            return TRUE;
        }
        if (padded > G_MAXLONG || fseek(f, (long)padded, SEEK_CUR)) break;
    }
    return fail(err, "Missing or invalid WAV chunks.");
}

static guint8 byte(int v) {
    return CLAMP(v, 0, 255);
}

/* 8-bit planar YUV 4:2:0, BT.601 limited range. Preserve aspect in a dark canvas. */
static void fit420(const guint8 *y, guint w, guint h, guint8 *rgb) {
    const guint8 *u = y + w*h, *v = u + w*h/4;
    guint dw = MAX(1u, MIN(LILT_VIDEO_WIDTH, LILT_VIDEO_HEIGHT * w / h));
    guint dh = MAX(1u, MIN(LILT_VIDEO_HEIGHT, LILT_VIDEO_WIDTH * h / w));
    memset(rgb, 0, LILT_RGB_BYTES);
    for (guint j = 0; j < dh; j++) {
        guint row = j * h / dh;
        guint8 *p = rgb + 3 * ((j + (LILT_VIDEO_HEIGHT-dh)/2)*LILT_VIDEO_WIDTH +
                             (LILT_VIDEO_WIDTH-dw)/2);
        for (guint i = 0; i < dw; ++i) {
            guint col = i*w/dw, uv = (row/2)*(w/2) + col/2;
            int a = 298*(y[row*w+col]-16), b = u[uv]-128, c = v[uv]-128;
            *p++ = byte((a+409*c+128)/256);
            *p++ = byte((a-100*b-208*c+128)/256);
            *p++ = byte((a+516*b+128)/256);
        }
    }
}

static guint positive(const char *s) {
    if (!s || !g_ascii_isdigit(*s)) return 0;
    gchar *end = NULL;
    guint64 v = g_ascii_strtoull(s, &end, 10);
    return *end || v > 1000000 ? 0 : (guint)v;
}
static gboolean y4m_info(char *line, LiltTrack *t) {
    if (!g_str_has_prefix(line, "YUV4MPEG2 ") || !strchr(line,'\n')) return FALSE;
    char *save = NULL;
    for (char *p = strtok_r(line+10, " \r\n", &save); p; p = strtok_r(NULL," \r\n",&save)) {
        if (*p == 'W') t->w = positive(p+1);
        if (*p == 'H') t->h = positive(p+1);
        if (*p == 'F') {
            char *colon = strchr(p, ':');
            if (!colon) return FALSE;
            *colon = 0;
            t->fps_num = positive(p+1);
            t->fps_den = positive(colon+1);
        }
        if (*p == 'C' && strcmp(p, "C420") && strcmp(p, "C420jpeg") &&
            strcmp(p, "C420mpeg2") && strcmp(p, "C420paldv")) return FALSE;
        if (*p == 'I' && strcmp(p, "Ip") && strcmp(p, "I?")) return FALSE;
    }
    return t->w >= 2 && t->h >= 2 && t->w <= 1920 && t->h <= 1080 &&
           !(t->w % 2) && !(t->h % 2) && t->fps_den &&
           t->fps_num >= t->fps_den && t->fps_num <= t->fps_den * 60;
}

static gboolean parse_y4m(FILE *f, LiltTrack *t, guint64 size, GError **err) {
    char line[1024];
    if (size > MAX_VIDEO_BYTES) return fail(err, "Choose a short Y4M clip under 192 MiB.");
    if (!fgets(line, sizeof line, f) || !y4m_info(line, t))
        return fail(err, "Use progressive 8-bit 4:2:0 Y4M, up to 1080p and 1–60 fps.");
    guint step = t->w * t->h * 3 / 2;
    guint capacity = MIN((guint)(size / (step+6)), MAX_VIDEO_FRAMES);
    guint8 *src = g_try_malloc(step);
    guint8 *frames = g_try_malloc_n(capacity, LILT_RGB_BYTES);
    if (!capacity || !src || !frames) {
        g_free(src); g_free(frames);
        return fail(err, "Empty clip or insufficient memory.");
    }
    while (fgets(line, sizeof line, f)) {
        if (t->count == capacity || !g_str_has_prefix(line,"FRAME") ||
            (line[5] != ' ' && line[5] != '\n' && line[5] != '\r') ||
            !strchr(line, '\n') || fread(src,1,step,f) != step) {
            g_free(src); g_free(frames);
            return fail(err, "Invalid or oversized clip. Choose 1–135 complete Y4M frames.");
        }
        fit420(src, t->w, t->h, frames + t->count * LILT_RGB_BYTES);
        t->count++;
    }
    g_free(src);
    if (!t->count || ferror(f)) {
        g_free(frames);
        return fail(err, "No complete video available.");
    }
    t->clip = g_bytes_new_take(frames, t->count * LILT_RGB_BYTES);
    return TRUE;
}

gboolean lilt_track_load(LiltTrack *t, LiltKind kind, const char *path,
                         GCancellable *cancel, GError **err) {
    if (g_cancellable_set_error_if_cancelled(cancel, err)) return FALSE;
    if (!path || !g_path_is_absolute(path) || (kind != LILT_WAV && kind != LILT_Y4M))
        return fail(err, "Choose a local media file.");
    struct stat s;
    if (lstat(path, &s) || !S_ISREG(s.st_mode) || s.st_size < 12)
        return fail(err, "Choose a regular, nonempty local file.");
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) return fail(err, "Cannot open this file.");
    struct stat actual;
    if (fstat(fd, &actual) || !S_ISREG(actual.st_mode) ||
        actual.st_dev != s.st_dev || actual.st_ino != s.st_ino || actual.st_size != s.st_size) {
        close(fd);
        return fail(err, "The file changed; choose it again.");
    }
    FILE *f = fdopen(fd, "rb");
    if (!f) { close(fd); return fail(err, "File cannot be read."); }
    LiltTrack candidate = {.kind = kind};
    guint8 h[12];
    gboolean ok;
    if (fread(h,1,sizeof h,f) != sizeof h || fseek(f,0,SEEK_SET))
        ok = fail(err, "Cannot read a complete clip.");
    else if (kind == LILT_WAV && !memcmp(h, "RIFF", 4))
        ok = parse_wav(f,&candidate,actual.st_size,err);
    else if (kind == LILT_Y4M && !memcmp(h, "YUV4MPEG2 ", 10))
        ok = parse_y4m(f,&candidate,actual.st_size,err);
    else
        ok = lilt_clip_decode(f,actual.st_size,&candidate,cancel,err);
    fclose(f);
    if (ok && g_cancellable_set_error_if_cancelled(cancel, err)) {
        lilt_track_clear(&candidate);
        return FALSE;
    }
    if (ok) {
        candidate.name = g_filename_display_basename(path);
        lilt_track_clear(t);
        *t = candidate;
    }
    return ok;
}

gboolean lilt_track_file(LiltTrack *t, LiltKind kind, const char *path, GError **err) {
    return lilt_track_load(t, kind, path, NULL, err);
}

gboolean lilt_video_read(const LiltTrack *t, guint64 us, guint8 rgb[LILT_RGB_BYTES]) {
    if (t->kind == LILT_BLUE || t->kind == LILT_DARK) {
        memset(rgb, 0, LILT_RGB_BYTES);
        if (t->kind == LILT_BLUE)
            for (guint i = 2; i < LILT_RGB_BYTES; i += 3) rgb[i] = 255;
        return TRUE;
    }
    if (t->kind == LILT_Y4M && t->clip && t->count && t->fps_den) {
        guint64 period = (guint64)t->fps_den * G_USEC_PER_SEC * t->count;
        guint64 rem = us % period;
        guint frame = (guint)((rem / G_USEC_PER_SEC * t->fps_num +
                         (rem % G_USEC_PER_SEC) * t->fps_num / G_USEC_PER_SEC)
                         / t->fps_den % t->count);
        const guint8 *data = g_bytes_get_data(t->clip, NULL);
        memcpy(rgb, data + frame * LILT_RGB_BYTES, LILT_RGB_BYTES);
        return TRUE;
    }
    memset(rgb, 0, LILT_RGB_BYTES);
    return FALSE;
}

gboolean lilt_audio_read(const LiltTrack *t, guint64 start, gint16 *out, gsize n) {
    if (t->kind == LILT_WAV && t->clip && t->count) {
        const guint8 *pcm = g_bytes_get_data(t->clip,NULL);
        guint offset = start % t->count;
        for (gsize i = 0; i < n; ++i) {
            const guint8 *p = pcm + offset * t->channels * 2;
            int a = (gint16)le16(p);
            out[i] = t->channels == 2 ? (a + (gint16)le16(p+2))/2 : a;
            if (++offset == t->count) offset = 0;
        }
        return TRUE;
    }
    memset(out, 0, n * sizeof *out);
    return t->kind == LILT_SILENT;
}
