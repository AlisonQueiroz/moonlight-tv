/* moonlight-tv (ss4s ndl-webos4) holds its lock while NDL_DirectVideoClose() joins the decoder's
   callback thread, and that callback takes the same lock: deadlock on disconnect.
   Here the decoder thread only queues the token; a thread of ours runs the real callback. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
typedef void (*cb_t)(unsigned long long);
static pthread_mutex_t qm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qc = PTHREAD_COND_INITIALIZER;
static unsigned long long q[64];
static unsigned head, tail;
static cb_t real_cb;
static int started;
static void *sym(const char *n) {
    void *h = dlopen("libNDL_directmedia.so.1", RTLD_NOW | RTLD_NOLOAD);
    return h ? dlsym(h, n) : 0;
}
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* Tells the PC how much slack each frame has before the TV's next refresh, so it can align its own screen.
   Off unless cache/phase.host holds the PC's address. Datagram: "TVP1 <frames fed> <refreshes> <freezes> <v v v...>",
   v = (refresh time - time of the latest fed frame) in 0.1 ms, modulo one 60 Hz refresh. On the SMP route the frame on screen is
   known, so v is its whole time from the feed to the screen, and the datagram starts with TVP2. The last field is the size of the video. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <time.h>
#define HOST_FILE "/media/developer/apps/usr/palm/applications/com.limelight.webos/cache/phase.host"
#define REFRESH (1000.0 / 60)
static pthread_mutex_t pm = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t pc = PTHREAD_COND_INITIALIZER;
static void *refbase;
static volatile unsigned char *refclk;      /* 224-byte block shared with the video chip; word 0x1c = picture on screen */
static void *vo_ring;                      /* SMP: handle of the ring shared with the video output; guarded by pm, like refclk */
static volatile unsigned vid_w, vid_h;     /* size of the video being decoded */
static volatile int lat_smp;               /* route of the latest fed frame */
static double lat_age(unsigned raw, double now);
static double fed_at; static unsigned fed_n; static int ph_sock = -1, ph_started; static struct sockaddr_in ph_to;
static double ph_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void *kad(const char *s) { static void *k; if (!k) k = dlopen("libkadaptor.so", RTLD_NOW | RTLD_NOLOAD); return k ? dlsym(k, s) : dlsym(RTLD_NEXT, s); }
void *pli_allocContinuousMemoryMesg(const char *n, unsigned size, void **nc, unsigned *ph) {
    static void *(*r)(const char *, unsigned, void **, unsigned *);
    if (!r) r = (void *(*)(const char *, unsigned, void **, unsigned *)) kad("pli_allocContinuousMemoryMesg");
    void *v = r ? r(n, size, nc, ph) : 0;
    if (size == 224 && v && nc) { pthread_mutex_lock(&pm); refbase = v; refclk = *nc; pthread_cond_signal(&pc); pthread_mutex_unlock(&pm); }
    return v;
}
/* The TV may close the decoder on its own (another app takes it), so the block is dropped where it is freed too. */
void pli_freeContinuousMemoryMesg(const char *n, void *p) {
    static void (*r)(const char *, void *);
    if (!r) r = (void (*)(const char *, void *)) kad("pli_freeContinuousMemoryMesg");
    pthread_mutex_lock(&pm); if (p && (p == refbase || p == (void *) refclk)) { refclk = 0; refbase = 0; } pthread_mutex_unlock(&pm);
    if (r) r(n, p);
}
static void phase_fed(void) { if (ph_sock < 0) return; double t = ph_now(); pthread_mutex_lock(&pm); fed_at = t; fed_n++; pthread_mutex_unlock(&pm); }
static void phase_closing(void) { pthread_mutex_lock(&pm); refclk = 0; pthread_mutex_unlock(&pm); }
/* raw PTS word of the picture on screen, 0 = none. Called with pm held. */
static unsigned screen_pts(int smp) {
    unsigned char *q = !smp ? (unsigned char *) refclk : vo_ring ? *(unsigned char **) ((char *) vo_ring + 8) : 0;
    return q ? *(volatile unsigned *) (q + (smp ? 0x4c : 0x1c)) : 0;
}
static void *phase_thread(void *a) {
    (void) a; unsigned shown = 0, ticks = 0, freezes = 0, n = 0; double last = 0; int v[6], was = 0;
    for (;;) {
        unsigned w, fn; double f;
        pthread_mutex_lock(&pm);
        while (!(lat_smp ? vo_ring != 0 : refclk != 0)) { shown = 0; n = 0; last = 0; pthread_cond_wait(&pc, &pm); }
        int smp = lat_smp; w = screen_pts(smp); f = fed_at; fn = fed_n; pthread_mutex_unlock(&pm);
        if (smp != was) { was = smp; shown = 0; n = 0; last = 0; }
        double t = ph_now();
        if (w == shown || !w) { usleep(last && t - last < 100 ? 500 : 20000); continue; }
        shown = w; ticks++;
        if (last && t - last > 25 && t - last < 1000) freezes++;
        last = t;
        double d = smp ? lat_age(w, t) : t - f; if (f > 0 && d >= 0 && d < 200) { while (!smp && d >= REFRESH) d -= REFRESH; v[n++] = (int) (d * 10); }
        if (n == 6) { char b[128]; int k = snprintf(b, sizeof b, "TVP%d %u %u %u %d %d %d %d %d %d %ux%u", smp ? 2 : 1, fn, ticks, freezes, v[0], v[1], v[2], v[3], v[4], v[5], vid_w, vid_h); n = 0;
            sendto(ph_sock, b, k, MSG_DONTWAIT | MSG_NOSIGNAL, (struct sockaddr *) &ph_to, sizeof ph_to); }
        usleep(13000);
    }
    return 0;
}
static void phase_start(void) {
    if (ph_started) return;
    char b[40] = ""; FILE *f = fopen(HOST_FILE, "r"); if (!f) return;
    if (fgets(b, sizeof b, f)) b[strcspn(b, "\r\n ")] = 0;
    fclose(f);
    ph_to.sin_family = AF_INET; ph_to.sin_port = htons(47666); if (!inet_aton(b, &ph_to.sin_addr)) return;
    ph_sock = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0); if (ph_sock < 0) return;
    pthread_t t; if (pthread_create(&t, 0, phase_thread, 0)) { close(ph_sock); ph_sock = -1; return; }
    pthread_detach(t); ph_started = 1;
}
/* Time from handing a frame to the decoder until the chip reports its picture on screen, for the app's statistics.
   NDL: word 0x1c of the 224-byte block is the PTS on screen, and the PTS is the userdata of the frame; a frame that lost its own
   PTS shows the previous one plus one frame. SMP: the ring header of the video output holds the PTS on screen in 90 kHz.
   Nothing is sampled unless the app keeps asking (statistics on screen). What the panel does afterwards is not visible here. */
#define LAT_N 64
#define LAT_AGE 1000.0
static pthread_mutex_t lm = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t lc = PTHREAD_COND_INITIALIZER;
static struct { unsigned pts; int ok; double t; } lat_f[LAT_N];
static unsigned lat_n, lat_cnt; static int lat_up; static double lat_sum, lat_asked;
static void *rpcc(const char *s) { static void *k; if (!k) k = dlopen("librpccore.so", RTLD_NOW | RTLD_NOLOAD); return k ? dlsym(k, s) : dlsym(RTLD_NEXT, s); }
int DirectVoUpdateWriteIndex(void *h, unsigned i) {
    static int (*r)(void *, unsigned); if (!r) r = (int (*)(void *, unsigned)) rpcc("DirectVoUpdateWriteIndex");
    pthread_mutex_lock(&pm); vo_ring = h; pthread_cond_signal(&pc); pthread_mutex_unlock(&pm); return r ? r(h, i) : -1;
}
/* h is the address of the handle here, not the handle. The ring is unmapped by the real call, so drop it first in any case. */
int DirectVoRelease(void *h) {
    static int (*r)(void *); if (!r) r = (int (*)(void *)) rpcc("DirectVoRelease");
    pthread_mutex_lock(&pm); vo_ring = 0; pthread_mutex_unlock(&pm); return r ? r(h) : -1;
}
static void lat_fed(unsigned pts, int ok, int smp) {
    double t = ph_now(); pthread_mutex_lock(&lm); int moved = smp != lat_smp;
    if (moved) { lat_n = 0; lat_smp = smp; }
    lat_f[lat_n % LAT_N].pts = pts; lat_f[lat_n % LAT_N].ok = ok; lat_f[lat_n % LAT_N].t = t; lat_n++; pthread_mutex_unlock(&lm);
    if (moved) { pthread_mutex_lock(&pm); pthread_cond_signal(&pc); pthread_mutex_unlock(&pm); }   /* phase_thread waits for the other source */
}
/* called by the SMP module right before each video frame, with the PTS it sends */
void ss4s_video_fed(unsigned long long pts_ns, int w, int h) {
    vid_w = w; vid_h = h;
    static int asked; if (!asked) { asked = 1; phase_start(); }
    phase_fed(); lat_fed((unsigned) (pts_ns * 9 / 100000), 1, 1);
}
/* index + 1 of the frame on screen, 0 = unknown. Called with lm held. */
static unsigned lat_match(unsigned raw, double now) {
    static const unsigned step[] = { 0, 1500, 3000, 750, 1800 };   /* own PTS, then one frame at 60, 30, 120, 50 fps */
    unsigned n = lat_n < LAT_N ? lat_n : LAT_N, best = 0; int bd = 3000;
    if (lat_smp) {
        for (unsigned k = 1; k <= n; k++) { unsigned i = lat_n - k; if (now - lat_f[i % LAT_N].t > LAT_AGE) break;
            int d = (int) (raw - lat_f[i % LAT_N].pts); if (d < 0) d = -d; if (d < bd) { bd = d; best = i + 1; } }
        return best;
    }
    for (unsigned s = 0; s < sizeof step / sizeof *step; s++)
        for (unsigned k = s ? 2 : 1; k <= n; k++) { unsigned i = lat_n - k; if (now - lat_f[i % LAT_N].t > LAT_AGE) break;
            if (lat_f[i % LAT_N].ok && raw - lat_f[i % LAT_N].pts == step[s]) return i + 1 + (s ? 1 : 0); }
    return 0;
}
static double lat_age(unsigned raw, double now) {
    pthread_mutex_lock(&lm); unsigned x = lat_match(__builtin_bswap32(raw), now); double r = x ? now - lat_f[(x - 1) % LAT_N].t : -1; pthread_mutex_unlock(&lm); return r;
}
static unsigned lat_screen(int smp) { pthread_mutex_lock(&pm); unsigned w = screen_pts(smp); pthread_mutex_unlock(&pm); return __builtin_bswap32(w); }
static void *lat_thread(void *a) {
    (void) a; unsigned last = 0;
    for (;;) {
        pthread_mutex_lock(&lm);
        while (ph_now() - lat_asked > 3000) { last = 0; pthread_cond_wait(&lc, &lm); }
        int smp = lat_smp; pthread_mutex_unlock(&lm);
        unsigned raw = lat_screen(smp); double t = ph_now();
        if (!raw || raw == last) { usleep(raw ? 700 : 20000); continue; }
        if (last) {   /* the first change seen may be an old one */
            pthread_mutex_lock(&lm); unsigned x = lat_match(raw, t);
            if (x && lat_smp == smp) { lat_sum += t - lat_f[(x - 1) % LAT_N].t; lat_cnt++; } pthread_mutex_unlock(&lm);
        }
        last = raw; usleep(3000);
    }
    return 0;
}
/* average since the last call in microseconds, -1 = not known (yet) */
int ss4s_screen_latency_us(void) {
    double t = ph_now(); int r = -1; pthread_mutex_lock(&lm);
    if (t - lat_asked < 3000 && lat_cnt >= 5) r = (int) (lat_sum / lat_cnt * 1000);
    lat_sum = 0; lat_cnt = 0; lat_asked = t;
    if (!lat_up) { pthread_t h; if (!pthread_create(&h, 0, lat_thread, 0)) { pthread_detach(h); lat_up = 1; } }
    pthread_cond_signal(&lc); pthread_mutex_unlock(&lm); return r;
}
/* Lets the NDL route decode H.264 above 1080p (tested at 2560x1440) on the K5LP decoder.
   LG's HAL_VDEC_DIRECT_Open throws the picture size away, so the chip never reserves what a larger picture needs: it reads the
   commands and no video at all. The missing call is SetResourceInfo to the decoder, before the first Run (LG's other two routes send it).
   Measured 2026-12-25 from the PC's clock to the TV's final picture: 1440p H.264 the same as 1080p. HEVC also decodes this way, but
   comes out 55-95 ms later than on SMP, and 4K H.264 never works, so neither is offered.
   NEVER send SetResourceInfo to the video output (agent type 10): the firmware hangs and the TV reboots.
   Up to 1920x1088 nothing changes. Off switch: create cache/ndl-hires.off in the app folder and restart the app. */
#define HIRES_OFF "/media/developer/apps/usr/palm/applications/com.limelight.webos/cache/ndl-hires.off"
typedef struct { int ctrl, core, port, max_w, max_h; unsigned inst; int w, h, fps; } resinfo_t;   /* RPC 600 */
_Static_assert(sizeof(resinfo_t) == 36, "layout");
static unsigned hr_w, hr_h, hr_dec; static int hr_on, hr_sent;
int ndl_hires(void) { static int s = -1; if (s < 0) s = access(HIRES_OFF, F_OK) != 0; return s; }
/* 0 = accepted, -3 = the firmware did not answer in 100 s, others = refused or not sent. The answer is malloc'd by the RPC stub. */
static int hr_resinfo(void) {
    void (*prep)(void *, int, int, int) = (void (*)(void *, int, int, int)) kad("prepareCLNT");
    unsigned *(*call)(void *, void *) = (unsigned *(*)(void *, void *)) kad("VIDEO_RPC_ToAgent_SetResourceInfo_0"); if (!prep || !call) return -2;
    resinfo_t a = { 0, 4 /* both decoder cores */, 0, -1, -1, hr_dec, (int) hr_w, (int) hr_h, 60000 };
    unsigned c[4] = {0}; prep(c, 3, 100, 0); double t = ph_now(); unsigned *r = call(&a, c);
    if (!r || r == (unsigned *) -1) return ph_now() - t > 95000 ? -3 : -1;
    if (ph_now() - t > 95000) return -3;    /* a late answer may still be written there, so do not free it */
    unsigned v = *r; free(r); return v == 0x10000000u ? 0 : -4;
}
void *HAL_VDEC_DIRECT_Open(unsigned codec, unsigned w, unsigned h, unsigned d) {
    static void *(*r)(unsigned, unsigned, unsigned, unsigned);
    if (!r) { void *l = dlopen("libhal_vdec_direct.so.1", RTLD_NOW | RTLD_NOLOAD); r = (void *(*)(unsigned, unsigned, unsigned, unsigned)) (l ? dlsym(l, "HAL_VDEC_DIRECT_Open") : dlsym(RTLD_NEXT, "HAL_VDEC_DIRECT_Open")); }
    if (!r) return 0;
    hr_on = w <= 4096 && h <= 2304 && w * h > 1920 * 1088 && ndl_hires(); hr_w = vid_w = w; hr_h = vid_h = h; hr_dec = 0; hr_sent = 0;
    return r(codec, w, h, d);
}
unsigned rhal_vrpc_open(unsigned type) {
    static unsigned (*r)(unsigned); if (!r) r = (unsigned (*)(unsigned)) kad("rhal_vrpc_open"); if (!r) return 0;
    unsigned a = r(type); if (hr_on && type == 4) hr_dec = a; return a;
}
int rhal_vrpc_run(unsigned h) {
    static int (*r)(unsigned); if (!r) r = (int (*)(unsigned)) kad("rhal_vrpc_run"); if (!r) return -1;
    /* first Run of the session, whichever agent it is for; the call itself always goes to the decoder */
    if (hr_on && hr_dec && !hr_sent) { hr_sent = 1; if (hr_resinfo() == -3) hr_sent = -1; }
    return hr_on && hr_sent < 0 ? -1 : r(h);    /* do not wait another 100 s per call on a dead firmware */
}
/* The K5LP decoder only starts a picture once the next one arrives, which costs a whole frame (16.7 ms at 60 fps).
   An H.264 end-of-sequence NAL right after each frame makes it start at once (measured 2026-12-25: ~51 -> ~33 ms).
   AUD, filler, SEI and repeated SPS/PPS do not work. The ndl-webos4 module only feeds H.264.
   To turn it off without reinstalling, create cache/eos.off in the app folder and start a new stream. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define OFF_FILE "/media/developer/apps/usr/palm/applications/com.limelight.webos/cache/eos.off"
static volatile int eos_on = 1;
static void eos_check(void) { eos_on = access(OFF_FILE, F_OK) != 0; }
int NDL_DirectVideoPlayWithCallback(void *data, unsigned size, unsigned long long userdata) {
    static int (*real)(void *, unsigned, unsigned long long);
    static unsigned char *buf; static unsigned cap;
    static const unsigned char eos[5] = {0, 0, 0, 1, 10};
    if (!real) real = (int (*)(void *, unsigned, unsigned long long)) sym("NDL_DirectVideoPlayWithCallback");
    if (!real) return -1;
    phase_fed(); lat_fed((unsigned) userdata, (unsigned) userdata != 0xFFFFFFFFu, 0);
    if (!eos_on || !data || !size) return real(data, size, userdata);
    if (cap < size + sizeof eos) {
        unsigned want = size * 2 + 4096; unsigned char *n = realloc(buf, want);
        if (!n) return real(data, size, userdata);
        buf = n; cap = want;
    }
    memcpy(buf, data, size); memcpy(buf + size, eos, sizeof eos);
    return real(buf, size + sizeof eos, userdata);
}
static void *worker(void *a) {
    (void)a;
    pthread_mutex_lock(&qm);
    for (;;) {
        while (head == tail) pthread_cond_wait(&qc, &qm);
        unsigned long long v = q[tail++ % 64];
        cb_t cb = real_cb;
        pthread_mutex_unlock(&qm);
        if (cb) cb(v);               /* may wait for the app's lock; nobody joins this thread */
        pthread_mutex_lock(&qm);
    }
    return 0;
}
static void enqueue(unsigned long long v) {
    pthread_mutex_lock(&qm);
    if (head - tail < 64) { q[head++ % 64] = v; pthread_cond_signal(&qc); }
    pthread_mutex_unlock(&qm);
}
/* The decoder libraries leave threads behind; unloading them at exit makes those threads crash. */
static void pin(cb_t cb) {
    Dl_info i;
    dlopen("libNDL_directmedia.so.1", RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
    if (cb && dladdr((void *)cb, &i) && i.dli_fname) dlopen(i.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
}
int NDL_DirectVideoSetCallback(cb_t cb) {
    pin(cb); eos_check(); phase_start();
    int (*real)(cb_t) = (int (*)(cb_t))sym("NDL_DirectVideoSetCallback");
    if (!real) return -1;
    pthread_mutex_lock(&qm);
    real_cb = cb; tail = head;
    if (!started) { pthread_t t; if (!pthread_create(&t, 0, worker, 0)) { pthread_detach(t); started = 1; } }
    int ok = started;
    pthread_mutex_unlock(&qm);
    return real(cb && ok ? enqueue : cb);
}
int NDL_DirectVideoClose(void) {
    int (*real)(void) = (int (*)(void))sym("NDL_DirectVideoClose");
    phase_closing();
    int r = real ? real() : -1;
    pthread_mutex_lock(&qm); tail = head; pthread_mutex_unlock(&qm);
    return r;
}
