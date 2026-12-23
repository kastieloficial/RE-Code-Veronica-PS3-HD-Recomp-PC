#pragma once
/* Speedrun Ghost: a stretch is everything played since a save was loaded (or
 * since the first door after switching the ghost on), room after room on one
 * clock. Each starting point keeps its own best and last stretch, so two saves
 * that cross the same rooms never mix. Included by cv_ghost.h.
 *
 *   ghosts\t_<start>\best.txt, last.txt   the rooms of each, in order
 *   ghosts\t_<start>\now.txt              the one being played; it is judged the
 *                                         next time this start is used
 *   ghosts\t_<start>\part.txt             the last one as it ended, with the room that was not finished
 *   ghosts\t_<start>\a<attempt>_<n>.cvghost
 */

namespace cv_ghost {

static bool same_key(const RoomKey& a, const RoomKey& b) { return !(a < b) && !(b < a); }

struct Pass {
    RoomKey key{};
    float entry_ms = 0.0f, dur_ms = 0.0f;   /* since the start of the stretch */
    unsigned attempt = 0, n = 0;            /* its file */
    uint8_t to_stage = 0xFF, to_room = 0xFF;   /* where its door led (FF: an older list, not known) */
    uint32_t igt = 0;                       /* the game's own clock at the door it came in by (0: an older list) */
    float cut_ms = 0.0f;                    /* only from here on in its file (see cv_ghost_return.h) */
    std::string dir;                        /* whose file it is, when not of the stretch being played */
    float end_ms() const { return entry_ms + dur_ms; }
};

struct Stretch {
    bool open = false;
    RoomKey start{};
    std::string dir;
    std::vector<Pass> best, last, now;
    std::vector<Pass> ref;   /* what the ghost follows: the best, or the run this save was made in */
    unsigned attempt = 1;
    bool replaces = false;   /* F11: this attempt goes over the best, faster or not */
    bool mine = false;       /* the best was chosen with F11: no other run goes before it */
};

static std::string pass_path(const Stretch& s, unsigned attempt, unsigned n) {
    char name[48];
    std::snprintf(name, sizeof name, "\\a%u_%u.cvghost", attempt, n);
    return s.dir + name;
}

static std::string pass_file(const Pass& p) {
    char name[48];
    std::snprintf(name, sizeof name, "\\a%u_%u.cvghost", p.attempt, p.n);
    return p.dir + name;
}

static bool read_pass(const Pass& p, RoomGhost& out) {
    if (!read_ghost(pass_file(p).c_str(), p.key, out)) return false;
    if (p.cut_ms > 0.0f) {
        size_t i = 0;
        while (i < out.samples.size() && out.samples[i].t_ms < p.cut_ms) ++i;
        out.samples.erase(out.samples.begin(), out.samples.begin() + i);
        for (Sample& a : out.samples) a.t_ms -= p.cut_ms;
        out.duration_ms -= p.cut_ms;
        if (!out.valid()) { out = {}; return false; }
    }
    out.entry_run_lrt_ms = p.entry_ms;
    return true;
}

static bool read_list(const std::string& path, std::vector<Pass>& list, bool* replaces = nullptr, bool* fresh = nullptr) {
    list.clear();
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return false;
    unsigned ver = 0, flag = 0;
    if (std::fscanf(f, "%u %u", &ver, &flag) == 2 && ver >= 1 && ver <= 3) {
        if (fresh) *fresh = flag == 2;
        if (replaces) *replaces = flag != 0 && ver >= 2;   /* in the first version F11 also counted in the middle of a run */
        unsigned a, b, c, d, v; Pass p;
        while (list.size() < 5000 && std::fscanf(f, "%u %u %u %u %u %f %f %u %u", &a, &b, &c, &d, &v, &p.entry_ms, &p.dur_ms, &p.attempt, &p.n) == 9) {
            p.key.stage = (uint8_t)a; p.key.room = (uint8_t)b; p.key.prev_stage = (uint8_t)c; p.key.prev_room = (uint8_t)d; p.key.visit = (uint16_t)v;
            p.to_stage = p.to_room = 0xFF;
            if (ver >= 2 && std::fscanf(f, "%u %u", &a, &b) == 2) { p.to_stage = (uint8_t)a; p.to_room = (uint8_t)b; }
            p.igt = 0;
            if (ver >= 3 && std::fscanf(f, "%u", &a) == 1) p.igt = a;
            list.push_back(p);
        }
    }
    std::fclose(f);
    /* An older list does not say where the doors led, but the room that follows does. */
    for (size_t i = 0; i + 1 < list.size(); ++i)
        if (list[i].to_stage == 0xFF) { list[i].to_stage = list[i+1].key.stage; list[i].to_room = list[i+1].key.room; }
    return true;
}

/* `flag`, in best.txt: 1 = chosen with F11, 2 = and the run it came from was not told yet.
 * Written aside and then swapped in: a crash leaves the old list whole. */
static bool write_list(const std::string& path, const std::vector<Pass>& list, unsigned flag = 0) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return false;
    std::fprintf(f, "3 %u\n", flag);
    for (const Pass& p : list)
        std::fprintf(f, "%u %u %u %u %u %.2f %.2f %u %u %u %u %u\n", (unsigned)p.key.stage, (unsigned)p.key.room, (unsigned)p.key.prev_stage,
                     (unsigned)p.key.prev_room, (unsigned)p.key.visit, p.entry_ms, p.dur_ms, p.attempt, p.n, (unsigned)p.to_stage, (unsigned)p.to_room, (unsigned)p.igt);
    const bool ok = !std::ferror(f);
    return (std::fclose(f) == 0) && ok && MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

static void write_now(const Stretch& s) { if (!s.now.empty()) write_list(s.dir + "\\now.txt", s.now, s.replaces ? 1u : 0u); }

static bool same_door(const Pass& a, const Pass& b) {
    if (!same_key(a.key, b.key)) return false;
    return a.to_stage == 0xFF || b.to_stage == 0xFF || (a.to_stage == b.to_stage && a.to_room == b.to_room);
}

/* The best is the earliest arrival at each door along one way. An attempt that
 * reached a door sooner gives its rooms up to there; the rooms after it stay and
 * simply come sooner, so the ghost never jumps. An attempt that went further
 * only lends the rooms beyond the end, and another way leaves the best alone.
 * F11 (`replaces`) takes every room of the attempt, faster or not. */
static void judge(std::vector<Pass>& best, const std::vector<Pass>& now, bool replaces) {
    if (now.empty()) return;
    if (best.empty()) { best = now; return; }
    size_t common = 0;
    while (common < now.size() && common < best.size() && same_door(now[common], best[common])) ++common;
    size_t take = 0;
    if (replaces) {
        if (common < now.size()) { best = now; return; }
        take = common;
    } else {
        for (size_t i = common; i > 0 && !take; --i) if (now[i-1].end_ms() < best[i-1].end_ms()) take = i;
    }
    if (take) {
        const float sooner = now[take-1].end_ms() - best[take-1].end_ms();
        for (size_t i = 0; i < best.size(); ++i) {
            if (i < take) best[i] = now[i];
            else best[i].entry_ms += sooner;
        }
    }
    if (common == best.size() && now.size() > common) {
        const float later = best.back().end_ms() - now[common-1].end_ms();
        for (size_t i = common; i < now.size(); ++i) { best.push_back(now[i]); best.back().entry_ms += later; }
    }
}

/* Rooms no list mentions any more. */
static void drop_unused(const std::string& dir, std::initializer_list<const std::vector<Pass>*> lists) {
    std::map<std::pair<unsigned, unsigned>, bool> used;
    std::vector<Pass> part;
    read_list(dir + "\\part.txt", part);
    for (const auto* list : lists) for (const Pass& p : *list) used[{ p.attempt, p.n }] = true;
    for (const Pass& p : part) used[{ p.attempt, p.n }] = true;
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA((dir + "\\a*.cvghost").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        unsigned a = 0, n = 0;
        if (std::sscanf(fd.cFileName, "a%u_%u.cvghost", &a, &n) == 2 && !used.count({ a, n })) DeleteFileA((dir + "\\" + fd.cFileName).c_str());
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

/* The attempt that was being played goes into the best and becomes the last; files no list mentions go away. */
static void settle_lists(const std::string& dir, std::vector<Pass>& best, std::vector<Pass>& last, bool& mine, bool* fresh = nullptr) {
    best.clear(); last.clear(); mine = false;
    bool untold = false;
    read_list(dir + "\\best.txt", best, &mine, &untold);
    read_list(dir + "\\last.txt", last);
    std::vector<Pass> before; bool replaces = false;
    const std::string now_txt = dir + "\\now.txt";
    if (read_list(now_txt, before, &replaces) && !before.empty()) {
        judge(best, before, replaces);
        mine = mine || replaces; untold = untold || replaces;
        last = before;
        if (write_list(dir + "\\best.txt", best, untold ? 2u : mine ? 1u : 0u) && write_list(dir + "\\last.txt", last)) {
            DeleteFileA(now_txt.c_str());
            drop_unused(dir, { &best, &last });
        }
    }
    if (fresh) *fresh = untold;
    for (Pass& p : best) p.dir = dir;
    for (Pass& p : last) p.dir = dir;
}

static unsigned next_attempt(const std::string& dir, const std::vector<Pass>& best, const std::vector<Pass>& last) {
    std::vector<Pass> part; unsigned n = 1;
    read_list(dir + "\\part.txt", part);
    for (const auto* list : { &best, &last, static_cast<const std::vector<Pass>*>(&part) })
        for (const Pass& p : *list) n = std::max(n, p.attempt + 1);
    return n;
}

static void open_stretch(Stretch& s, const RoomKey& start) {
    s = {};
    s.start = start;
    char dir[96];
    std::snprintf(dir, sizeof dir, "ghosts\\t_%02X_%02X_p%02X_%02X_v%u", (unsigned)start.stage, (unsigned)start.room,
                  (unsigned)start.prev_stage, (unsigned)start.prev_room, (unsigned)start.visit);
    s.dir = dir;
    s.open = true;
    settle_lists(s.dir, s.best, s.last, s.mine);
    s.attempt = next_attempt(s.dir, s.best, s.last);
    s.ref = s.best;
}

static void add_pass(Stretch& s, const RoomKey& key, uint8_t to_stage, uint8_t to_room, uint32_t igt,
                     const RoomGhost& g, const std::vector<uint8_t>& packed) {
    CreateDirectoryA("ghosts", NULL);
    CreateDirectoryA(s.dir.c_str(), NULL);
    Pass p;
    p.key = key; p.to_stage = to_stage; p.to_room = to_room; p.entry_ms = g.entry_run_lrt_ms; p.dur_ms = g.duration_ms;
    p.igt = igt; p.attempt = s.attempt; p.n = (unsigned)s.now.size();
    if (!write_ghost(pass_path(s, p.attempt, p.n).c_str(), g, packed)) return;
    s.now.push_back(p);
    write_now(s);
}

/* The attempt ends here, in the middle of a room: kept as it is, since a save may have been made in this room. */
static void keep_part(const Stretch& s, const RoomKey& key, uint32_t igt, RoomGhost g) {
    if (!s.open || g.samples.size() < 8) return;
    g.duration_ms = g.samples.back().t_ms;
    std::vector<uint8_t> packed;
    if (!pack_ghost(g, packed)) return;
    CreateDirectoryA("ghosts", NULL);
    CreateDirectoryA(s.dir.c_str(), NULL);
    Pass p;
    p.key = key; p.igt = igt; p.entry_ms = g.entry_run_lrt_ms; p.dur_ms = g.duration_ms; p.attempt = s.attempt; p.n = (unsigned)s.now.size();
    if (!write_ghost(pass_path(s, p.attempt, p.n).c_str(), g, packed)) return;
    std::vector<Pass> all = s.now;
    all.push_back(p);
    write_list(s.dir + "\\part.txt", all);
}

/* Is there anything in the last attempt that is not what the ghost follows already? */
static bool last_differs(const Stretch& s) {
    if (s.last.size() > s.ref.size()) return true;
    for (size_t i = 0; i < s.last.size(); ++i) {
        const Pass &a = s.last[i], &b = s.ref[i];
        if (a.attempt != b.attempt || a.n != b.n || a.dir != b.dir || std::fabs(a.entry_ms - b.entry_ms) > 1.0f) return true;
    }
    return false;
}

static bool load_pass(const std::vector<Pass>& list, const RoomKey& key, RoomGhost& out) {
    out = {};
    for (const Pass& p : list) if (same_key(p.key, key)) return read_pass(p, out);
    return false;
}

} // namespace cv_ghost
