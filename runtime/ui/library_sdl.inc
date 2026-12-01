// Mod library on Linux / Android (TTT_SDL), included by ui/library_ui.h in place of its Win32 parts: HTTP and uploads with
// libcurl, SHA-256, the GitHub and library secrets in a private file, the clipboard and the browser through SDL,
// and the file pickers (Android's document picker; the result comes back on the window loop through lb_post).
#include <curl/curl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

#include "input/sdl_compat.h"   // GetTickCount, GetTickCount64
static void Sleep(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ---- SHA-256 (FIPS 180-4) behind the BCrypt names the shared code calls
struct LbSha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t b[64]; size_t n = 0; uint64_t len = 0;
    static uint32_t ror(uint32_t x, int r) { return x >> r | x << (32 - r); }
    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
            0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
            0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10));
        uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = hh + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i], t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = bb; bb = a; a = t1 + t2;
        }
        h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void update(const void* d, size_t k) {
        const uint8_t* p = (const uint8_t*)d;
        len += k;
        while (k) { size_t t = std::min(k, 64 - n); memcpy(b + n, p, t); n += t; p += t; k -= t; if (n == 64) { block(b); n = 0; } }
    }
    void final(uint8_t* o) {
        uint64_t bits = len * 8;
        uint8_t pad = 0x80, z = 0;
        update(&pad, 1);
        while (n != 56) update(&z, 1);
        uint8_t L[8];
        for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - i * 8));
        update(L, 8);
        for (int i = 0; i < 8; i++) { o[i * 4] = h[i] >> 24; o[i * 4 + 1] = h[i] >> 16; o[i * 4 + 2] = h[i] >> 8; o[i * 4 + 3] = h[i]; }
    }
};
typedef unsigned char* PUCHAR;
typedef unsigned long ULONG;
typedef LbSha256* BCRYPT_HASH_HANDLE;
static int BCryptHashData(BCRYPT_HASH_HANDLE h, const void* d, size_t n, int) { if (h) h->update(d, n); return 0; }
struct LbSha {
    LbSha256 c;
    BCRYPT_HASH_HANDLE h = &c;
    std::string hex() { if (!h) return ""; uint8_t o[32]; c.final(o); h = nullptr; return lb_hex(o, 32); }
};
static std::string lb_sha_hex(const std::string& s) { LbSha k; BCryptHashData(k.h, s.data(), s.size(), 0); return k.hex(); }

// ---- HTTP: the library's lb_http (redirects followed; the body of a 200 to a file with progress and hash)
static void lb_curl_common(CURL* c, const std::string& url) {
    static std::once_flag gi;
    std::call_once(gi, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "TTTRecomp");
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
#ifdef __ANDROID__
    static std::string ca;   // Android's system CA store, as in net/online_curl.inc
    static std::once_flag once;
    std::call_once(once, [] {
        for (const char* d : { "/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts" }) {
            DIR* dir = opendir(d);
            if (!dir) continue;
            while (dirent* e = readdir(dir)) {
                if (e->d_name[0] == '.') continue;
                if (FILE* f = fopen((std::string(d) + "/" + e->d_name).c_str(), "rb")) {
                    char b[4096]; size_t r;
                    while ((r = fread(b, 1, sizeof(b), f)) > 0) ca.append(b, r);
                    ca += "\n";
                    fclose(f);
                }
            }
            closedir(dir);
            if (!ca.empty()) break;
        }
    });
    if (!ca.empty()) { curl_blob b = { (void*)ca.data(), ca.size(), CURL_BLOB_NOCOPY }; curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &b); }
#endif
}
// "Name: value\r\n" lines, as WinHTTP takes them
static curl_slist* lb_curl_headers(const std::string& hdr) {
    curl_slist* h = nullptr;
    size_t p = 0;
    while (p < hdr.size()) {
        size_t e = hdr.find("\r\n", p);
        std::string l = hdr.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (!l.empty()) h = curl_slist_append(h, l.c_str());
        if (e == std::string::npos) break;
        p = e + 2;
    }
    return h;
}

struct LbXfer { CURL* c; LbResp* r; FILE* out; const LbProg* prog; BCRYPT_HASH_HANDLE hh; uint64_t done; bool to_file_err; };
static size_t lb_curl_write(char* p, size_t sz, size_t n, void* u) {
    LbXfer* x = (LbXfer*)u;
    size_t k = sz * n;
    long code = 0;
    curl_easy_getinfo(x->c, CURLINFO_RESPONSE_CODE, &code);
    if (code >= 300 && code < 400) return k;   // the body of a redirect
    if (x->out && code == 200) {
        if (fwrite(p, 1, k, x->out) != k) { x->to_file_err = true; return 0; }
        BCryptHashData(x->hh, p, k, 0);
    } else if (x->r->body.size() < (64u << 20)) x->r->body.append(p, k);
    x->done += k;
    return k;
}
static int lb_curl_prog(void* u, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    LbXfer* x = (LbXfer*)u;
    if (x->prog && *x->prog && dlnow > 0 && !(*x->prog)((uint64_t)dlnow, (uint64_t)dltotal)) return 1;
    return 0;
}

static LbResp lb_http(const char* method, const std::string& url, const std::string& hdr, const std::string& body, FILE* out = nullptr, const LbProg& prog = nullptr, BCRYPT_HASH_HANDLE hh = nullptr) {
    LbResp r;
    CURL* c = curl_easy_init();
    if (!c) return r;
    lb_curl_common(c, url);
    curl_slist* h = lb_curl_headers(hdr);
    if (h) curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    if (strcmp(method, "GET")) curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
    if (!body.empty() || !strcmp(method, "POST")) { curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.data()); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)body.size()); }
    LbXfer x = { c, &r, out, &prog, hh, 0, false };
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, lb_curl_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &x);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, lb_curl_prog);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &x);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    r.st = (int)code;
    if (rc == CURLE_ABORTED_BY_CALLBACK) r.st = -3;
    else if (x.to_file_err) r.st = -2;
    else if (rc != CURLE_OK) { r.st = code ? -1 : 0; printf("biblioteca: %s %s: %s\n", method, url.substr(0, url.find('?')).c_str(), curl_easy_strerror(rc)); }
    if (h) curl_slist_free_all(h);
    curl_easy_cleanup(c);
    return r;
}

// ---- secrets: a private file (the app's own storage on Android, next to online.cfg); one "name<TAB>value" per line
static std::string lb_cred_file() {
    const char* e = getenv("TTT_ONLINE_CFG");
    std::string p = e && *e ? e : "online.cfg";
    size_t s = p.find_last_of('/');
    return (s == std::string::npos ? std::string() : p.substr(0, s + 1)) + "library.cred";
}
static std::map<std::string, std::string> lb_cred_all() {
    std::map<std::string, std::string> m;
    if (FILE* f = fopen(lb_cred_file().c_str(), "r")) {
        char l[4096];
        while (fgets(l, sizeof(l), f)) {
            l[strcspn(l, "\r\n")] = 0;
            char* t = strchr(l, '\t');
            if (t) { *t = 0; m[l] = t + 1; }
        }
        fclose(f);
    }
    return m;
}
static void lb_cred_write(const std::map<std::string, std::string>& m) {
    std::string p = lb_cred_file();
    if (m.empty()) { remove(p.c_str()); return; }
    int fd = open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    std::string s;
    for (auto& kv : m) s += kv.first + "\t" + kv.second + "\n";
    if (write(fd, s.data(), s.size()) < 0) {}
    close(fd);
}
static bool lb_cred_get(const wchar_t* name, std::string& v) { auto m = lb_cred_all(); auto it = m.find(mw_u8(name)); if (it == m.end()) return false; v = it->second; return !v.empty(); }
static void lb_cred_set(const wchar_t* name, const std::string& v) { auto m = lb_cred_all(); m[mw_u8(name)] = v; lb_cred_write(m); }
static void lb_cred_del(const wchar_t* name) { auto m = lb_cred_all(); if (m.erase(mw_u8(name))) lb_cred_write(m); }

// ---- clipboard, browser, pickers
static std::atomic<int> lb_ext_wait{0};   // the player is in another app for the library (browser, picker): see lb_browser_wait
static void lb_clip_set(const std::string& s) { SDL_SetClipboardText(s.c_str()); }
static void lb_open_url(const std::string& u) {
    if (SDL_OpenURL(u.c_str()) != 0) printf("biblioteca: no se pudo abrir %s: %s\n", u.c_str(), SDL_GetError());
}
static void lb_post(std::function<void()> f);
static bool lb_image_ok(const std::string& p) {
    std::error_code ec;
    if (std::filesystem::file_size(std::filesystem::u8path(p), ec) > (10u << 20)) { lb_notice(L"Images can't be bigger than 10 MB."); return false; }
    return !p.empty();
}

// kind 0 a .mkpak, 1 an image. Android: TTTActivity.pickFile opens the system picker and copies the chosen document into the
// app's cache (content:// documents have no path); nativePicked hands the path (or null) back
static std::mutex lb_pick_m;
static std::function<void(const std::string&)> lb_pick_cb;
static void lb_picked(const char* path) {
    std::function<void(const std::string&)> cb;
    { std::lock_guard<std::mutex> g(lb_pick_m); cb.swap(lb_pick_cb); }
    lb_ext_wait = 0;
    std::string p = path ? path : "";
    printf("biblioteca: selector: %s\n", p.empty() ? "(nada)" : p.c_str());
    if (cb && !p.empty()) lb_post([cb, p] { cb(p); });
}
#if defined(TTT_APK) && defined(__ANDROID__)
#include <jni.h>
extern "C" JNIEXPORT void JNICALL Java_local_tttrecomp_port_TTTActivity_nativePicked(JNIEnv* env, jclass, jstring p) {
    const char* s = p ? env->GetStringUTFChars(p, nullptr) : nullptr;
    lb_picked(s);
    if (s) env->ReleaseStringUTFChars(p, s);
}
#endif
static void lb_pick(int kind, std::function<void(const std::string&)> cb) {
    { std::lock_guard<std::mutex> g(lb_pick_m); lb_pick_cb = std::move(cb); }
#if defined(TTT_APK) && defined(__ANDROID__)
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    jclass cls = env && act ? env->GetObjectClass(act) : nullptr;
    jmethodID m = cls ? env->GetMethodID(cls, "pickFile", "(I)V") : nullptr;
    if (m) { lb_ext_wait = 1; env->CallVoidMethod(act, m, (jint)kind); }
    if (env && env->ExceptionCheck()) { env->ExceptionClear(); m = nullptr; }
    if (cls) env->DeleteLocalRef(cls);
    if (act) env->DeleteLocalRef(act);
    if (m) return;
#endif
    lb_picked(nullptr);
    lb_notice(L"Choosing files is only available in the Android app.");
}
