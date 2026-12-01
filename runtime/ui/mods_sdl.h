#pragma once
// Mods on Linux / Android (TTT_SDL): the install, pack and list helpers that the mod library (ui/library_ui.h) shares with the
// Windows mods window. Same code as ui/mods_ui.h and ui/mod_creator.h without their Win32 windows; keep them in step.
#include <functional>
#include <filesystem>
#include "disc/mods.h"

static std::vector<ModInfo> mw_mods;
static std::string mw_root;

// Discord presence of the tools: nothing to tell on a phone (psp_ui_activity is the window's, always 0)
static void ui_activity(int) {}

// UTF-8 <-> wchar_t (UTF-32 here): the library keeps the Windows code's wide strings for its notices
static std::wstring mw_w(const std::string& s) {
    std::wstring w;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t u = c, n = 0;
        if (c >= 0xF0) { u = c & 7; n = 3; } else if (c >= 0xE0) { u = c & 15; n = 2; } else if (c >= 0xC0) { u = c & 31; n = 1; }
        i++;
        for (uint32_t k = 0; k < n && i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80; k++, i++) u = u << 6 | ((unsigned char)s[i] & 63);
        w += (wchar_t)u;
    }
    return w;
}
static std::string mw_u8(const wchar_t* w) {
    std::string o;
    for (; w && *w; w++) {
        uint32_t c = (uint32_t)*w;
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 63)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
    }
    return o;
}

static std::string mw_field(const ModInfo& m, const char* k) { auto it = m.data_.find(k); return it == m.data_.end() ? "" : it->second; }
static std::string mw_name(const ModInfo& m) { std::string n = mw_field(m, "nombre"); return n.empty() ? m.id : n; }

static void lb_notice(const std::wstring& t);

static bool mw_closed_ext(const std::string& name) {
    size_t d = name.find_last_of("./\\");
    if (d == std::string::npos || name[d] != '.') return false;
    std::string x = name.substr(d);
    for (auto& c : x) c = (char)tolower((unsigned char)c);
    return x == ".pak" || x == ".txt1" || x == ".vagp" || x == ".atex" || x == ".rhg" || x == ".unk";
}
static bool mw_closed(const std::string& dir) {
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(std::filesystem::u8path(dir + "/Packfile"), ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (mw_closed_ext(it->path().filename().u8string())) return true;
    }
    return false;
}

// on Windows the closed .pak files of a new mod are opened by tools/characters.py; the app has no Python, so the mod is
// installed and the player is told to open them on a PC (or in Termux: python3 tools/characters.py --mod <folder>)
static void mw_after_install(const std::string& id) {
    std::string dir = mw_root + "/" + id;
    if (mw_closed(dir)) {
        printf("mods: %s trae archivos .pak cerrados; aqui no se pueden abrir (tools/characters.py --mod)\n", id.c_str());
        lb_notice(L"Installed, but it has closed .pak files: open them on a PC (tools/characters.py --mod).");
    }
    mw_mods = mods_list(mw_root);
}

static std::string mw_install(const std::string& fpath) {
    std::string id, err;
    if (!mod_install(mw_root, fpath, &id, &err)) {
        printf("mods: no se pudo instalar %s: %s\n", fpath.c_str(), err.c_str());
        lb_notice(L"Could not install: " + mw_w(err));
        return "";
    }
    mw_after_install(id);
    return id;
}

// .mkpak writer (stored zip, the same bytes as the mod creator's)
static uint32_t cm_crc(const uint8_t* d, size_t n) {
    static uint32_t table[256];
    if (!table[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table[(c ^ d[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

struct CmZip {
    FILE* f = nullptr; std::vector<uint8_t> central; uint32_t n = 0;
    void u16(std::vector<uint8_t>& v, uint32_t x) { v.push_back(x & 255); v.push_back((x >> 8) & 255); }
    void u32(std::vector<uint8_t>& v, uint32_t x) { u16(v, x & 0xFFFF); u16(v, x >> 16); }
    bool entrada(const std::string& nombre, const std::vector<uint8_t>& d) {
        uint32_t off = (uint32_t)ftell(f), crc = cm_crc(d.data(), d.size()), nbytes = (uint32_t)d.size();
        std::vector<uint8_t> h;
        u32(h, 0x04034b50); u16(h, 20); u16(h, 0x800); u16(h, 0); u16(h, 0); u16(h, 0x21); u32(h, crc); u32(h, nbytes); u32(h, nbytes); u16(h, (uint32_t)nombre.size()); u16(h, 0);
        h.insert(h.end(), nombre.begin(), nombre.end());
        if (fwrite(h.data(), 1, h.size(), f) != h.size() || (nbytes && fwrite(d.data(), 1, nbytes, f) != nbytes)) return false;
        u32(central, 0x02014b50); u16(central, 20); u16(central, 20); u16(central, 0x800); u16(central, 0); u16(central, 0); u16(central, 0x21);
        u32(central, crc); u32(central, nbytes); u32(central, nbytes); u16(central, (uint32_t)nombre.size()); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0); u32(central, 0); u32(central, off);
        central.insert(central.end(), nombre.begin(), nombre.end());
        n++;
        return true;
    }
    bool finish() {
        uint32_t off = (uint32_t)ftell(f), nbytes = (uint32_t)central.size();
        std::vector<uint8_t> e;
        u32(e, 0x06054b50); u16(e, 0); u16(e, 0); u16(e, n); u16(e, n); u32(e, nbytes); u32(e, off); u16(e, 0);
        bool ok = fwrite(central.data(), 1, nbytes, f) == nbytes && fwrite(e.data(), 1, e.size(), f) == e.size();
        fclose(f); f = nullptr;
        return ok;
    }
};

static bool cm_read(const std::string& fpath, std::vector<uint8_t>& d) {
    FILE* f = mods_fopen(fpath, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    d.resize(n > 0 ? n : 0);
    bool ok = n <= 0 || fread(d.data(), 1, n, f) == (size_t)n;
    fclose(f);
    return ok;
}

static std::string fs_rel(const std::filesystem::path& p, const std::filesystem::path& root) {
    std::string a = p.generic_u8string(), r = root.generic_u8string();
    while (!r.empty() && r.back() == '/') r.pop_back();
    if (a.size() > r.size() && !a.compare(0, r.size(), r) && a[r.size()] == '/') return a.substr(r.size() + 1);
    std::error_code ec;
    return std::filesystem::relative(p, root, ec).generic_u8string();
}

static bool mw_pack(const std::string& dir, const std::string& dest, size_t* nfiles, uint64_t* nbytes, std::string* err) {
    std::error_code ec;
    std::vector<std::pair<std::string, std::string>> list;
    uint64_t total = 0;
    std::filesystem::path root = std::filesystem::u8path(dir);
    for (auto it = std::filesystem::recursive_directory_iterator(root, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        std::string name = it->path().filename().u8string(), low = name;
        for (auto& ch : low) ch = (char)tolower((unsigned char)ch);
        if (name.empty() || name[0] == '.' || low == "thumbs.db" || low == "desktop.ini") { if (it->is_directory(ec)) it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(ec)) continue;
        total += (uint64_t)it->file_size(ec);
        list.push_back({fs_rel(it->path(), root), it->path().u8string()});
    }
    if (nfiles) *nfiles = list.size();
    if (nbytes) *nbytes = total;
    if (list.empty()) { if (err) *err = "empty"; return false; }
    if (total >= 0x7FF00000ull || list.size() > 65535) { if (err) *err = "big"; return false; }
    std::sort(list.begin(), list.end());
    CmZip z;
    z.f = mods_fopen(dest, "wb");
    if (!z.f) { if (err) *err = "write"; return false; }
    bool ok = true;
    std::vector<uint8_t> d;
    for (size_t i = 0; i < list.size() && ok; i++) ok = cm_read(list[i].second, d) && z.entrada(list[i].first, d);
    if (ok) ok = z.finish(); else fclose(z.f);
    if (!ok) { std::filesystem::remove(std::filesystem::u8path(dest), ec); if (err) *err = "write"; return false; }
    printf("mods: empaquetado %s, %u archivos, %.1f MB\n", dest.c_str(), (unsigned)list.size(), total / 1048576.0);
    return true;
}

static bool mw_repack(const std::string& src, const std::string& dest, const std::string& modtxt, std::string* err) {
    std::vector<uint8_t> z, d;
    std::vector<ZipEntry> list;
    std::string root;
    if (!mkpak_read(src, z, list, root, err)) return false;
    CmZip w;
    w.f = mods_fopen(dest, "wb");
    if (!w.f) { if (err) *err = "write"; return false; }
    bool ok = true, txt = false;
    for (size_t i = 0; i < list.size() && ok; i++) {
        std::string name = list[i].name.substr(root.size());
        if (name == "mod.txt") { d.assign(modtxt.begin(), modtxt.end()); txt = true; }
        else if (!zip_extract(z, list[i], d)) { ok = false; break; }
        ok = w.entrada(name, d);
    }
    if (ok && !txt) { d.assign(modtxt.begin(), modtxt.end()); ok = w.entrada("mod.txt", d); }
    if (ok) ok = w.finish(); else fclose(w.f);
    std::error_code ec;
    if (!ok) { std::filesystem::remove(std::filesystem::u8path(dest), ec); if (err) *err = "write"; return false; }
    printf("mods: reempaquetado %s, %u archivos\n", dest.c_str(), (unsigned)list.size());
    return true;
}

#include "ui/library_ui.h"
