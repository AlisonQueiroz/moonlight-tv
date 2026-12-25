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
   v = (refresh time - time of the latest fed frame) in 0.1 ms, modulo one 60 Hz refresh. */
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
static void *phase_thread(void *a) {
    (void) a; unsigned shown = 0, ticks = 0, freezes = 0, n = 0; double last = 0; int v[6];
    for (;;) {
        unsigned w, fn; double f;
        pthread_mutex_lock(&pm);
        while (!refclk) { shown = 0; n = 0; last = 0; pthread_cond_wait(&pc, &pm); }
        w = *(volatile unsigned *) (refclk + 0x1c); f = fed_at; fn = fed_n; pthread_mutex_unlock(&pm);
        double t = ph_now();
        if (w == shown || !w) { usleep(last && t - last < 100 ? 500 : 20000); continue; }
        shown = w; ticks++;
        if (last && t - last > 25 && t - last < 1000) freezes++;
        last = t;
        double d = t - f; if (f > 0 && d >= 0 && d < 200) { while (d >= REFRESH) d -= REFRESH; v[n++] = (int) (d * 10); }
        if (n == 6) { char b[128]; int k = snprintf(b, sizeof b, "TVP1 %u %u %u %d %d %d %d %d %d", fn, ticks, freezes, v[0], v[1], v[2], v[3], v[4], v[5]); n = 0;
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
    hr_on = w <= 4096 && h <= 2304 && w * h > 1920 * 1088 && ndl_hires(); hr_w = w; hr_h = h; hr_dec = 0; hr_sent = 0;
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
    phase_fed();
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
