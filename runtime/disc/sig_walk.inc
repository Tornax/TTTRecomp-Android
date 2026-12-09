// Android port addition. The build signature stats every file of a container's folder on each load, ~0.15 ms each on
// shared storage (83 ms in the middle of a fight for a 500-file folder). Files only change from outside while the app is in
// the background, so a low priority thread lists Packfile and Shared once after startup (the live disk, not the startup
// index) and the signature reads those listings; coming back to the app discards them and lists again.
// TTT_SIG_WALK=0 reads the disk every time, 2 reads both and reports differences
// Included by disc.h before tree_signature
#ifdef __ANDROID__
#include <sys/resource.h>
static std::mutex sw_mx;
static std::unordered_map<std::string, std::vector<DirEntry>> sw_memo;   // by lower-case path, sw_mx held
static uint32_t sw_gen = 0;
static std::string sw_root;   // empty until startup ends
static int sw_mode() {
    static int v = [] { const char* e = getenv("TTT_SIG_WALK"); return e && *e ? atoi(e) : 1; }();
    return v;
}
static void sw_start(const std::string& root) {
    if (!sw_mode()) return;
    uint32_t gen;
    { std::lock_guard<std::mutex> g(sw_mx); sw_root = root; sw_memo.clear(); gen = ++sw_gen; }
    std::thread([root, gen] {
        setpriority(PRIO_PROCESS, 0, 10);
        auto t0 = std::chrono::steady_clock::now();
        std::deque<std::string> q{root + "/Packfile", root + "/Shared"};
        size_t n = 0;
        while (!q.empty()) {
            std::string f = std::move(q.front()); q.pop_front();
            std::vector<DirEntry> v;
            list_dir_sys(f, v);
            n += v.size();
            for (auto& e : v) if (e.dir) q.push_back(f + "/" + e.name);
            std::lock_guard<std::mutex> g(sw_mx);
            if (gen != sw_gen) return;
            if (!v.empty()) sw_memo[lower(f)] = std::move(v);
        }
        printf("disc: firmas: %u entradas listadas en segundo plano en %.1f s\n", (unsigned)n, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        fflush(stdout);
    }).detach();
}
void psp_disc_sig_stale() {
    std::string r;
    { std::lock_guard<std::mutex> g(sw_mx); r = sw_root; }
    if (!r.empty()) sw_start(r);
}
// list_dir_fs over the listings of the walk
static void sig_list_dir(const std::string& folder, std::vector<DirEntry>& out) {
    std::string real = link_real(folder), key = lower(real);
    bool have = false;
    uint32_t gen = 0;
    {
        std::lock_guard<std::mutex> g(sw_mx);
        if (sw_root.empty()) gen = 0;
        else {
            gen = sw_gen;
            auto it = sw_memo.find(key);
            if (it != sw_memo.end()) { out = it->second; have = true; }
        }
    }
    if (!gen) { list_dir_fs(folder, out); return; }
    if (!have) {
        list_dir_sys(real, out);
        std::lock_guard<std::mutex> g(sw_mx);
        if (gen == sw_gen && !out.empty()) sw_memo.emplace(key, out);   // empty is not recorded (see list_dir_raw)
    } else if (sw_mode() == 2) {
        std::vector<DirEntry> live;
        list_dir_sys(real, live);
        auto sorted = [](std::vector<DirEntry> v) { std::sort(v.begin(), v.end(), [](const DirEntry& a, const DirEntry& b) { return a.name < b.name; }); return v; };
        std::vector<DirEntry> a = sorted(out), b = sorted(live);
        bool same = a.size() == b.size();
        for (size_t k = 0; same && k < a.size(); k++) same = a[k].name == b[k].name && a[k].dir == b[k].dir && (a[k].dir || (a[k].sz == b[k].sz && a[k].date == b[k].date));
        static int ok = 0, bad = 0;
        if (same) ok++; else bad++;
        if (!same || ok % 20 == 1) printf("disc: firmas: comprobacion %d iguales, %d distintas%s%s\n", ok, bad, same ? "" : ", distinta: ", same ? "" : real.c_str());
    }
    if (link_dirs.empty()) return;
    std::string k = link_key(folder), kr = link_key(real);
    link_add(out, k);
    if (kr != k) link_add(out, kr);
}
#else
static void sw_start(const std::string&) {}
void psp_disc_sig_stale() {}
static void sig_list_dir(const std::string& folder, std::vector<DirEntry>& out) { list_dir_fs(folder, out); }
#endif
