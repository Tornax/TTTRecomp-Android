// lb_upload for Linux / Android (TTT_SDL), included by ui/library_ui.h where the WinHTTP one is (it needs the state above it)
// streamed upload (GitHub release assets) with progress
struct LbUp { FILE* f; bool prog; uint64_t done; };
static size_t lb_curl_read(char* p, size_t sz, size_t n, void* u) {
    LbUp* x = (LbUp*)u;
    size_t k = fread(p, 1, sz * n, x->f);
    x->done += k;
    if (x->prog) lb_up_done = x->done;
    return k;
}
static size_t lb_curl_body(char* p, size_t sz, size_t n, void* u) { ((std::string*)u)->append(p, sz * n); return sz * n; }
static LbResp lb_upload(const std::string& url, const std::string& hdr, const std::string& path, bool prog) {
    LbResp r;
    FILE* f = mods_fopen(path, "rb");
    if (!f) return r;
    fseeko(f, 0, SEEK_END); uint64_t size = (uint64_t)ftello(f); fseeko(f, 0, SEEK_SET);
    if (prog) { lb_up_done = 0; lb_up_total = size; lb_up_t0 = GetTickCount64(); }
    CURL* c = curl_easy_init();
    if (c) {
        lb_curl_common(c, url);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
        curl_slist* h = lb_curl_headers(hdr);
        h = curl_slist_append(h, "Expect:");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
        LbUp u = { f, prog, 0 };
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_READFUNCTION, lb_curl_read);
        curl_easy_setopt(c, CURLOPT_READDATA, &u);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)size);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, lb_curl_body);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.body);
        CURLcode rc = curl_easy_perform(c);
        long code = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        r.st = rc == CURLE_OK ? (int)code : 0;
        if (rc != CURLE_OK) printf("biblioteca: subida: %s\n", curl_easy_strerror(rc));
        curl_slist_free_all(h);
        curl_easy_cleanup(c);
    }
    fclose(f);
    return r;
}
