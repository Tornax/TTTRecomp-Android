// HTTPS and WebSocket transport of net/online.cpp on Linux and Android (TTT_CURL): libcurl in place of WinHTTP.
// Same functions and behaviour as the WinHTTP ones it replaces: on_get, on_post_body, av_https_get, the OnWs
// WebSocket (open, text/binary send, whole-message receive, close) and on_http_init for the session.
// A WebSocket handle is shared by the thread that receives and the threads that send; libcurl allows one call at a
// time on a handle, so every call takes OnWs::sm and the receive side never blocks inside libcurl (poll outside it).

struct OnWs {
    CURL* c = nullptr;
    curl_socket_t fd = CURL_SOCKET_BAD;
    std::mutex sm;
    std::atomic<bool> alive{true};
    ~OnWs() { if (c) curl_easy_cleanup(c); }
};

static std::string oc_origin(bool ws) {
    std::string s = ws ? (on_tls ? "wss://" : "ws://") : (on_tls ? "https://" : "http://");
    s += on_host_name;
    if (on_port != (on_tls ? 443 : 80)) s += ":" + std::to_string(on_port);
    return s;
}

// Android has no CA bundle for OpenSSL to find on its own: the system store (one PEM per file, with a text dump after it
// that the PEM reader skips) is joined once into a blob. The conscrypt APEX copy is the up to date one on Android 14+.
static const std::string& oc_ca() {
    static std::string ca;
    static std::once_flag once;
    std::call_once(once, [] {
#ifdef __ANDROID__
        for (const char* d : { "/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts" }) {
            DIR* dir = opendir(d);
            if (!dir) continue;
            int n = 0;
            while (dirent* e = readdir(dir)) {
                if (e->d_name[0] == '.') continue;
                std::string p = std::string(d) + "/" + e->d_name;
                if (FILE* f = fopen(p.c_str(), "rb")) {
                    char b[4096];
                    size_t r;
                    while ((r = fread(b, 1, sizeof(b), f)) > 0) ca.append(b, r);
                    ca += "\n";
                    fclose(f);
                    n++;
                }
            }
            closedir(dir);
            if (n) { on_log("certificados del sistema: %d (%s)", n, d); break; }
        }
#endif
    });
    return ca;
}

static void oc_common(CURL* c, const std::string& url) {
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "TTTRecomp");
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    const std::string& ca = oc_ca();
    if (!ca.empty()) {
        curl_blob b = { (void*)ca.data(), ca.size(), CURL_BLOB_NOCOPY };
        curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &b);
    }
}

struct OcSink { std::string* out; size_t cap; };
static size_t oc_write(char* p, size_t sz, size_t n, void* u) {
    OcSink* s = (OcSink*)u;
    size_t k = sz * n;
    if (s->out->size() + k > s->cap) return 0;   // over the limit: abort the transfer
    s->out->append(p, k);
    return k;
}

// a whole request: the HTTP status, or minus the libcurl error when there is no answer (WinHTTP: minus GetLastError)
static int oc_req(const char* method, const std::string& url, const std::string* json, std::string& body, size_t cap = (size_t)64 << 20) {
    body.clear();
    CURL* c = curl_easy_init();
    if (!c) return -1;
    oc_common(c, url);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);   // WinHTTP's 60 s receive timeout
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
    OcSink s = { &body, cap };
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, oc_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
    curl_slist* h = nullptr;
    if (json) {
        h = curl_slist_append(h, "Content-Type: application/json");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, json->data());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)json->size());
    }
    if (strcmp(method, json ? "POST" : "GET")) curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (h) curl_slist_free_all(h);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK && rc != CURLE_WRITE_ERROR) { static int logs = 0; if (logs++ < 20) on_log("http: %s %s: %s", method, url.c_str(), curl_easy_strerror(rc)); }
    return code > 0 ? (int)code : -(int)rc;
}

static int on_get(const std::string& path, std::string& body) { return oc_req("GET", oc_origin(false) + path, nullptr, body); }

static std::string on_post_body(const std::string& path, const std::string& json, int* st) {
    std::string body;
    *st = oc_req("POST", oc_origin(false) + path, &json, body);
    return body;
}

static int av_https_get(const wchar_t* host, const std::string& path, std::string& body) {
    std::string h;
    for (const wchar_t* p = host; *p; p++) h += (char)*p;
    int st = oc_req("GET", "https://" + h + path, nullptr, body, 1u << 20);
    if (st != 200) body.clear();
    return st;
}

static int oc_wait(curl_socket_t fd, short ev, int ms) {
    pollfd p = { fd, ev, 0 };
    return poll(&p, 1, ms);
}

static bool oc_ws_send(const std::shared_ptr<OnWs>& w, const void* d, size_t n, unsigned flags) {
    if (!w || !w->c || !w->alive) return false;
    std::lock_guard<std::mutex> g(w->sm);
    size_t off = 0;
    for (int spins = 0;;) {
        size_t s = 0;
        CURLcode rc = curl_ws_send(w->c, (const char*)d + off, n - off, &s, 0, flags);
        off += s;
        if (rc == CURLE_OK && off >= n) return true;
        if (rc == CURLE_OK) continue;
        if (rc != CURLE_AGAIN || ++spins > 500) return false;
        oc_wait(w->fd, POLLOUT, 10);
    }
}

static bool on_ws_send(const std::shared_ptr<OnWs>& w, const std::string& s) { return oc_ws_send(w, s.data(), s.size(), CURLWS_TEXT); }
static bool on_ws_send_bin(const std::shared_ptr<OnWs>& w, const void* d, size_t n) { return oc_ws_send(w, d, n, CURLWS_BINARY); }

// one whole message (fragments joined); false once the socket is closed. libcurl answers the server's pings itself.
static bool on_ws_recv(const std::shared_ptr<OnWs>& w, std::string& msg, bool* bin = nullptr) {
    msg.clear();
    if (bin) *bin = false;
    char buf[8192];
    while (w->alive) {
        size_t n = 0;
        const curl_ws_frame* m = nullptr;
        CURLcode rc;
        { std::lock_guard<std::mutex> g(w->sm); rc = curl_ws_recv(w->c, buf, sizeof(buf), &n, &m); }
        if (rc == CURLE_AGAIN) { oc_wait(w->fd, POLLIN, 100); continue; }
        if (rc != CURLE_OK || !m) return false;
        if (m->flags & CURLWS_CLOSE) return false;
        if (m->flags & (CURLWS_PING | CURLWS_PONG)) continue;
        msg.append(buf, n);
        if (bin && (m->flags & CURLWS_BINARY)) *bin = true;
        if (m->bytesleft == 0 && !(m->flags & CURLWS_CONT)) return true;
    }
    return false;
}

static std::shared_ptr<OnWs> on_ws_open(const std::string& path, int* status) {
    *status = 0;
    CURL* c = curl_easy_init();
    if (!c) return nullptr;
    std::string url = oc_origin(true) + path;
    oc_common(c, url);
    curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L);   // 2: do the WebSocket upgrade, then hand the connection over
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    *status = code > 0 ? (int)code : -(int)rc;
    if (rc != CURLE_OK || code != 101) {
        on_log("websocket %s: codigo %ld, %s", path.substr(0, path.find('?')).c_str(), code, curl_easy_strerror(rc));
        curl_easy_cleanup(c);
        return nullptr;
    }
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 0L);
    auto w = std::make_shared<OnWs>();
    w->c = c;
    curl_easy_getinfo(c, CURLINFO_ACTIVESOCKET, &w->fd);
    std::thread([w] {
        while (w->alive) {
            for (int i = 0; i < 200 && w->alive; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (w->alive) on_ws_send(w, "ping");
        }
    }).detach();
    return w;
}

static void on_ws_close(const std::shared_ptr<OnWs>& w) {
    if (!w || !w->alive.exchange(false)) return;
    std::lock_guard<std::mutex> g(w->sm);
    size_t s = 0;
    if (w->c) curl_ws_send(w->c, "", 0, &s, 0, CURLWS_CLOSE);
}

static HINTERNET on_http_init() {
    static CURLcode rc = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (rc != CURLE_OK) return nullptr;
    curl_version_info_data* v = curl_version_info(CURLVERSION_NOW);
    on_log("libcurl %s (%s)", v ? v->version : "?", v && v->ssl_version ? v->ssl_version : "sin TLS");
    return (HINTERNET)1;
}

static void on_rand_fill(uint8_t* b, size_t n) {
    size_t got = 0;
    if (FILE* f = fopen("/dev/urandom", "rb")) { got = fread(b, 1, n, f); fclose(f); }
    if (got != n) { std::random_device rd; for (size_t i = 0; i < n; i++) b[i] = (uint8_t)rd(); }
}

// browser for the Steam sign-in (SDL hands it to Android's default browser)
#ifdef TTT_SDL
extern "C" int SDL_OpenURL(const char* url);
#endif
static void on_open_url(const std::string& url) {
#ifdef TTT_SDL
    if (SDL_OpenURL(url.c_str()) == 0) return;
#endif
    std::string cmd = "xdg-open '" + url + "' >/dev/null 2>&1 &";
    if (system(cmd.c_str()) != 0) on_log("no se pudo abrir el navegador: %s", url.c_str());
}
