/* OpenSSL 1.0.0 is only thread-safe if the program installs a locking callback.
   Moonlight does not, so parallel HTTPS requests corrupt the error-state hash. */
#include <pthread.h>
extern int CRYPTO_num_locks(void);
extern void (*CRYPTO_get_locking_callback(void))(int, int, const char *, int);
extern void CRYPTO_set_locking_callback(void (*)(int, int, const char *, int));
#define MAX 256
static pthread_mutex_t m[MAX];
static void cb(int mode, int n, const char *f, int l) {
    (void)f; (void)l;
    if (n < 0 || n >= MAX) return;
    if (mode & 1) pthread_mutex_lock(&m[n]); else pthread_mutex_unlock(&m[n]);
}
__attribute__((constructor)) static void init(void) {
    if (CRYPTO_get_locking_callback()) return;
    for (int i = 0; i < MAX; i++) pthread_mutex_init(&m[i], 0);
    CRYPTO_set_locking_callback(cb);
}
