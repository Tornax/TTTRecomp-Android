// Android port: certificate store for libcurl, shared by online play (net/online_curl.inc) and the mod library
// (ui/library_sdl.inc). Android has no CA bundle for OpenSSL to find on its own: the system store (one PEM per file, with
// a text dump after it that the PEM reader skips) is joined once into a blob. The conscrypt APEX copy is the up to date
// one on Android 14+. Elsewhere libcurl finds the system bundle by itself and the blob stays empty.
// (inline: one store for the whole program, whichever translation unit asks first)
#pragma once
#include <curl/curl.h>
#include <cstdio>
#include <mutex>
#include <string>
#ifdef __ANDROID__
#include <dirent.h>
#endif

struct TttCurlCa { std::string pem; int files = 0; const char* dir = ""; };

inline const TttCurlCa& ttt_curl_ca() {
    static TttCurlCa ca;
    static std::once_flag once;
    std::call_once(once, [] {
#ifdef __ANDROID__
        for (const char* d : { "/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts" }) {
            DIR* dir = opendir(d);
            if (!dir) continue;
            while (dirent* e = readdir(dir)) {
                if (e->d_name[0] == '.') continue;
                if (FILE* f = fopen((std::string(d) + "/" + e->d_name).c_str(), "rb")) {
                    char b[4096];
                    size_t r;
                    while ((r = fread(b, 1, sizeof(b), f)) > 0) ca.pem.append(b, r);
                    ca.pem += "\n";
                    fclose(f);
                    ca.files++;
                }
            }
            closedir(dir);
            if (ca.files) { ca.dir = d; break; }
        }
#endif
    });
    return ca;
}

// the store on a handle (nothing when it is empty: libcurl's own bundle)
inline void ttt_curl_ca_set(CURL* c) {
    const TttCurlCa& ca = ttt_curl_ca();
    if (ca.pem.empty()) return;
    curl_blob b = { (void*)ca.pem.data(), ca.pem.size(), CURL_BLOB_NOCOPY };
    curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &b);
}
