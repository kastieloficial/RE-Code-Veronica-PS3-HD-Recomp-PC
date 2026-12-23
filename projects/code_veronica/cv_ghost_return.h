#pragma once
/* Speedrun Ghost: one run out of many pieces.
 *
 * Back from a death (or any save) into the middle of a run that was recorded:
 * the save's place in that run is found by the game's own clock, or by where the
 * player stands, and the ghost of the run leaves from there together with the
 * player and goes on to the end without waiting.
 *
 * And what is played from that save goes back into the run: rooms beyond its end
 * carry it on, and a sooner arrival at a door takes the place of the slower one
 * (F11: slower or not). So a run from the very beginning has every room that was
 * ever recorded on its way, each at its best. Included by cv_ghost.h.
 *
 *   ghosts\t_<start>\parent.txt     the run this save was made in, and where
 *   ghosts\t_<start>\head.cvghost   that room, from its door to the save
 */

namespace cv_ghost {

/* `sure`: the save was made in that very run (its clock says so), and not only somewhere it passed by. */
struct Parent {
    std::string dir;
    uint32_t igt = 0;                 /* the clock of the save */
    size_t at = 0;                    /* its room in the run */
    RoomKey key{};
    float frac = 0.0f, x = 0.0f, y = 0.0f, z = 0.0f;
    bool sure = false;
    unsigned long long given[2] = {};   /* what the run already took from here: of the best, of the last */
};

static bool read_parent(const std::string& dir, Parent& p) {
    p = {};
    FILE* f = std::fopen((dir + "\\parent.txt").c_str(), "r");
    if (!f) return false;
    unsigned ver = 0, igt = 0, at = 0, a = 0, b = 0, c = 0, d = 0, v = 0, sure = 0; char name[80] = "";
    const bool ok = std::fscanf(f, "%u %79s %u %u %u %u %u %u %u %f %f %f %f %u %llu %llu", &ver, name, &igt, &at, &a, &b, &c, &d, &v,
                                &p.frac, &p.x, &p.y, &p.z, &sure, &p.given[0], &p.given[1]) == 16 && ver == 1;
    std::fclose(f);
    if (!ok) return false;
    p.dir = name; p.igt = igt; p.at = at; p.sure = sure != 0;
    p.key.stage = (uint8_t)a; p.key.room = (uint8_t)b; p.key.prev_stage = (uint8_t)c; p.key.prev_room = (uint8_t)d; p.key.visit = (uint16_t)v;
    return true;
}

static void write_parent(const std::string& dir, const Parent& p) {
    CreateDirectoryA("ghosts", NULL);
    CreateDirectoryA(dir.c_str(), NULL);
    const std::string path = dir + "\\parent.txt", tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "1 %s %u %u %u %u %u %u %u %.4f %.3f %.3f %.3f %u %llu %llu\n", p.dir.c_str(), (unsigned)p.igt, (unsigned)p.at, (unsigned)p.key.stage,
                 (unsigned)p.key.room, (unsigned)p.key.prev_stage, (unsigned)p.key.prev_room, (unsigned)p.key.visit, p.frac, p.x, p.y, p.z, p.sure ? 1u : 0u, p.given[0], p.given[1]);
    const bool ok = !std::ferror(f);
    if (std::fclose(f) == 0 && ok) MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

/* The run and what was played from this save, as one: the sooner arrival at each
 * door, and always the whole way to the end. `first`: what was played from this
 * save goes first, and the run only carries on where it ends (a run the save was
 * not made in). `mine`: of two different ways, the one chosen with F11. */
static std::vector<Pass> join_runs(const std::vector<Pass>& run, const std::vector<Pass>& own, bool first, bool mine) {
    if (run.empty()) return own;
    if (own.empty()) return run;
    size_t common = 0;
    while (common < run.size() && common < own.size() && same_door(run[common], own[common])) ++common;
    std::vector<Pass> r;
    if (common < run.size() && common < own.size()) return mine || own.size() >= run.size() ? own : run;
    if (!first) { r = run; judge(r, own, false); return r; }
    r = own;
    if (common && common == own.size()) {
        const float later = own.back().end_ms() - run[common-1].end_ms();
        for (size_t i = common; i < run.size(); ++i) { r.push_back(run[i]); r.back().entry_ms += later; }
    }
    return r;
}

/* The sample of a pass where the player stands. Of several, the one nearest to `frac` of the pass; then past any standing still. */
static bool place_in(const RoomGhost& g, float frac, float px, float py, float pz, float& dist, float& cut) {
    const auto& s = g.samples;
    if (!g.valid() || s.size() < 2) return false;
    auto far2 = [&](const Sample& a) { return (a.x-px)*(a.x-px) + (a.y-py)*(a.y-py) + (a.z-pz)*(a.z-pz); };
    float near2 = 1e18f;
    for (const Sample& a : s) near2 = std::min(near2, far2(a));
    dist = std::sqrt(near2);
    size_t at = 0; float off = 1e18f;
    for (size_t i = 0; i < s.size(); ++i) {
        if (std::sqrt(far2(s[i])) > dist + 3.0f) continue;
        const float o = std::fabs(s[i].t_ms / g.duration_ms - frac);
        if (o < off) { off = o; at = i; }
    }
    const Sample still = s[at];
    while (at + 1 < s.size() && std::hypot(s[at+1].x - still.x, s[at+1].z - still.z) < 1.5f) ++at;
    cut = s[at].t_ms;
    return true;
}

/* The run from pass `i` on, `cut` ms into it, counted from zero as a new start. */
static std::vector<Pass> cut_run(const std::vector<Pass>& run, size_t i, float cut) {
    std::vector<Pass> r(run.begin() + i, run.end());
    const float zero = r[0].entry_ms + cut;
    std::map<uint32_t, uint16_t> visits;
    for (size_t k = 0; k < r.size(); ++k) {
        Pass& p = r[k];
        if (k == 0) { p.key.prev_stage = p.key.prev_room = 0xFF; p.cut_ms += cut; p.dur_ms -= cut; p.entry_ms = 0.0f; }
        else p.entry_ms -= zero;
        p.key.visit = ++visits[((uint32_t)p.key.stage << 24) | ((uint32_t)p.key.room << 16) | ((uint32_t)p.key.prev_stage << 8) | p.key.prev_room];
    }
    return r;
}

static bool cut_at(const std::vector<Pass>& run, size_t i, float frac, float px, float py, float pz, float limit, std::vector<Pass>& out) {
    if (i >= run.size()) return false;
    RoomGhost g; float cut = 0.0f, dist = 0.0f;
    if (!read_pass(run[i], g) || !place_in(g, frac, px, py, pz, dist, cut) || dist > limit) return false;
    if (g.samples.size() >= 10) cut = std::min(cut, g.samples[g.samples.size() - 9].t_ms);   /* something must be left to run */
    out = cut_run(run, i, cut);
    return true;
}

static std::vector<Pass> read_part(const std::string& dir) {
    std::vector<Pass> list;
    read_list(dir + "\\part.txt", list);
    for (Pass& p : list) p.dir = dir;
    return list;
}

/* The whole way of a start: its best, and beyond it the run it came from. */
static std::vector<Pass> whole_run(const std::string& dir, int deep = 0) {
    std::vector<Pass> own, last, run; bool mine = false;
    settle_lists(dir, own, last, mine);
    Parent p;
    if (deep < 6 && read_parent(dir, p) && p.dir != dir) {
        const std::vector<Pass> from = whole_run(p.dir, deep + 1);
        if (p.at < from.size() && same_key(from[p.at].key, p.key)) cut_at(from, p.at, p.frac, p.x, p.y, p.z, 60.0f, run);
    }
    return join_runs(run, own, !p.sure, mine);
}

static unsigned long long mark_of(const std::vector<Pass>& list) {
    unsigned long long h = 1469598103934665603ull;
    auto add = [&](unsigned long long v) { h = (h ^ v) * 1099511628211ull; };
    add(list.size());
    for (const Pass& p : list) { add(p.attempt); add(p.n); add((unsigned long long)std::llround(p.end_ms() * 10.0f)); }
    return h | 1u;
}

/* What was played from a save goes into the run the save was made in. `head`: that room up to the save. */
static void give_back(const std::string& child, const Parent& p, const RoomGhost& head, const std::vector<Pass>& own, bool mine) {
    std::vector<Pass> best, last; bool pmine = false;
    settle_lists(p.dir, best, last, pmine);
    if (p.at > best.size() || own.empty()) return;
    if (p.at ? best[p.at-1].to_stage != p.key.stage || best[p.at-1].to_room != p.key.room || best[p.at-1].key.stage != p.key.prev_stage || best[p.at-1].key.room != p.key.prev_room
             : !best.empty() && !same_key(best[0].key, p.key)) return;   /* the run goes another way now */
    RoomGhost tail;
    if (!read_pass(own[0], tail)) return;

    /* The run with these rooms in: up to the save as it was, then what was played from it. */
    std::vector<Pass> now(best.begin(), best.begin() + p.at);
    std::map<uint32_t, uint16_t> visits;
    auto door = [](const RoomKey& k) { return ((uint32_t)k.stage << 24) | ((uint32_t)k.room << 16) | ((uint32_t)k.prev_stage << 8) | k.prev_room; };
    for (const Pass& q : now) ++visits[door(q.key)];
    const float entry = p.at ? now.back().end_ms() : 0.0f, before = head.duration_ms;
    for (size_t i = 0; i < own.size(); ++i) {
        Pass q = own[i];
        if (i == 0) { q.key = p.key; if (p.at) q.key.visit = (uint16_t)(visits[door(q.key)] + 1); q.entry_ms = entry; q.dur_ms += before; q.igt = p.igt > (uint32_t)(before * 0.06f) ? p.igt - (uint32_t)(before * 0.06f) : 1u; }
        else { q.entry_ms += entry + before; q.key.visit = (uint16_t)(visits[door(q.key)] + 1); }
        ++visits[door(q.key)];
        now.push_back(q);
    }
    size_t common = 0;
    while (common < now.size() && common < best.size() && same_door(now[common], best[common])) ++common;
    if (common < now.size() && common < best.size() && !(mine && now.size() >= best.size())) return;   /* another way, and not a longer one chosen with F11 */
    judge(best, now, mine);

    /* Their files come along. */
    const unsigned attempt = next_attempt(p.dir, best, last);
    bool any = false;
    for (size_t i = 0; i < best.size(); ++i) {
        Pass& q = best[i];
        if (q.dir == p.dir) continue;
        const bool joint = i == p.at && q.dir == child && q.attempt == own[0].attempt && q.n == own[0].n;
        Pass to = q;
        to.dir = p.dir; to.attempt = attempt; to.n = (unsigned)i; to.cut_ms = 0.0f;
        if (joint) {
            RoomGhost whole = head;
            whole.key = q.key; whole.duration_ms = q.dur_ms; whole.entry_run_lrt_ms = q.entry_ms;
            for (Sample a : tail.samples) { a.t_ms += before; whole.samples.push_back(a); }
            std::vector<uint8_t> packed;
            if (!pack_ghost(whole, packed) || !write_ghost(pass_file(to).c_str(), whole, packed)) return;
        } else if (!CopyFileA(pass_file(q).c_str(), pass_file(to).c_str(), FALSE)) return;
        q = to; any = true;
    }
    if (any && write_list(p.dir + "\\best.txt", best, pmine ? 1u : 0u)) drop_unused(p.dir, { &best, &last });
}

/* The newest starts, and the runs they came from. */
static std::vector<std::string> recent_dirs() {
    std::vector<std::pair<uint64_t, std::string>> dirs;
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA("ghosts\\t_*", &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            dirs.push_back({ ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime, std::string("ghosts\\") + fd.cFileName });
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    std::sort(dirs.begin(), dirs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (dirs.size() > 24) dirs.resize(24);
    std::vector<std::string> names;
    for (auto& d : dirs) names.push_back(std::move(d.second));
    return names;
}

/* Every piece into its run, the innermost first. Runs when an attempt ends, while the screen is dark. */
static void gather_runs() {
    const std::vector<std::string> dirs = recent_dirs();
    std::map<std::string, Parent> parents;
    for (const std::string& d : dirs) { Parent p; if (read_parent(d, p) && p.sure && p.dir != d) parents[d] = p; }
    std::map<std::string, int> seen;
    auto give = [&](auto&& self, const std::string& d) -> void {
        if (seen[d]++) return;
        for (const auto& c : parents) if (c.second.dir == d) self(self, c.first);
        const auto it = parents.find(d);
        if (it == parents.end()) return;
        std::vector<Pass> best, last; bool mine = false, fresh = false;
        settle_lists(d, best, last, mine, &fresh);
        Parent& p = it->second;
        const unsigned long long of_best = mark_of(best), of_last = mark_of(last);
        if (of_best == p.given[0] && of_last == p.given[1]) return;
        /* Each only once: what the run became since then (faster, or chosen with F11) is not undone by an old piece. */
        RoomGhost head;
        if (read_ghost((d + "\\head.cvghost").c_str(), p.key, head)) {
            auto from_here = [&](const std::vector<Pass>& list) { return !list.empty() && std::llabs((long long)list[0].igt - (long long)p.igt) <= 120; };   /* and not from an older save at the same spot */
            /* Into the run it was made in, and the one that came from, up to the very beginning: in each it
             * counts from the save on, whatever came before was slower or faster. */
            Parent up = p;
            for (int level = 0; level < 24; ++level) {
                if (of_last != p.given[1] && from_here(last)) give_back(d, up, head, last, fresh);   /* F11 was pressed in this attempt */
                if (of_best != p.given[0] && from_here(best)) give_back(d, up, head, best, false);
                const auto next = parents.find(up.dir);
                if (next == parents.end() || next->second.dir == d) break;
                if (up.at == 0) {   /* saved again in the room where that one began */
                    RoomGhost first;
                    if (!read_ghost((up.dir + "\\head.cvghost").c_str(), next->second.key, first)) break;
                    for (Sample a : head.samples) { a.t_ms += first.duration_ms; first.samples.push_back(a); }
                    first.duration_ms += head.duration_ms;
                    head = std::move(first);
                    up.key = next->second.key;
                }
                up.at += next->second.at;
                up.dir = next->second.dir;
            }
        }
        if (fresh) write_list(d + "\\best.txt", best, 1);
        p.given[0] = of_best; p.given[1] = of_last;
        write_parent(d, p);
    };
    for (const auto& c : parents) give(give, c.first);
}

/* Which pass of `list` was being played when the game's clock read `igt`. */
static bool pass_at(const std::vector<Pass>& list, uint32_t igt, uint8_t stage, uint8_t room, size_t& at, float& frac) {
    for (size_t i = 0; i < list.size(); ++i) {
        const Pass& p = list[i];
        if (!p.igt || igt < p.igt || igt > p.igt + (uint32_t)(p.dur_ms * 0.06f) + 60u) continue;
        if (p.key.stage != stage || p.key.room != room) continue;
        at = i; frac = std::min(1.0f, (float)(igt - p.igt) / 0.06f / std::max(1.0f, p.dur_ms));
        return true;
    }
    return false;
}

/* The room from its door to the save. */
static bool write_head(const std::string& dir, const Pass& p, float frac, float px, float py, float pz) {
    RoomGhost g; float dist = 0.0f, cut = 0.0f;
    if (!read_pass(p, g) || !place_in(g, frac, px, py, pz, dist, cut) || dist > 60.0f) return false;
    while (g.samples.size() > 2 && g.samples.back().t_ms > cut) g.samples.pop_back();
    g.duration_ms = std::max(cut, 101.0f);
    std::vector<uint8_t> packed;
    CreateDirectoryA("ghosts", NULL);
    CreateDirectoryA(dir.c_str(), NULL);
    return pack_ghost(g, packed) && write_ghost((dir + "\\head.cvghost").c_str(), g, packed);
}

/* The recorded run this save belongs to, from here on. Looks only when a save is loaded. */
static std::vector<Pass> run_from_here(const std::string& dir, uint32_t igt, uint8_t stage, uint8_t room, float px, float py, float pz, bool& sure) {
    std::vector<Pass> out;
    sure = false;
    if (igt < 300u) { DeleteFileA((dir + "\\parent.txt").c_str()); return out; }   /* a new game */
    /* Known from the last time. */
    Parent known;
    if (read_parent(dir, known) && known.sure && std::llabs((long long)known.igt - (long long)igt) <= 6 && known.dir != dir) {
        const std::vector<Pass> run = whole_run(known.dir);
        if (known.at < run.size() && same_key(run[known.at].key, known.key) && cut_at(run, known.at, known.frac, px, py, pz, 60.0f, out)) { sure = true; return out; }
    }
    const std::vector<std::string> dirs = recent_dirs();
    Parent p;
    p.igt = igt; p.x = px; p.y = py; p.z = pz;
    for (const std::string& d : dirs) {
        if (d == dir) continue;
        std::vector<Pass> best, last; bool mine = false;
        settle_lists(d, best, last, mine);
        const std::vector<Pass> part = read_part(d);
        for (const auto* list : { &part, static_cast<const std::vector<Pass>*>(&last), static_cast<const std::vector<Pass>*>(&best) }) {
            size_t i = 0; float frac = 0.0f;
            if (!pass_at(*list, igt, stage, room, i, frac)) continue;
            /* The same way up to here: the best of that run, not only that attempt. */
            const std::vector<Pass> run = whole_run(d);
            size_t common = 0;
            while (common < i && common < run.size() && same_door((*list)[common], run[common])) ++common;
            const bool same = common == i && i < run.size() && same_key(run[i].key, (*list)[i].key);
            p.dir = d; p.at = i; p.key = (*list)[i].key; p.frac = frac; p.sure = true;
            if (!(same && write_head(dir, run[i], frac, px, py, pz)) && !write_head(dir, (*list)[i], frac, px, py, pz)) continue;
            if (!same || !cut_at(run, i, frac, px, py, pz, 60.0f, out))
                if ((*list)[i].to_stage != 0xFF) cut_at(*list, i, frac, px, py, pz, 60.0f, out);   /* a room that was never finished has nothing to follow */
            write_parent(dir, p);
            sure = true;
            return out;
        }
    }
    /* Any run that went by this place: the one with the longest way ahead, at the visit of about this time. */
    p.sure = false;
    for (const std::string& d : dirs) {
        if (d == dir) continue;
        const std::vector<Pass> run = whole_run(d);
        std::vector<std::pair<float, size_t>> by_time;
        for (size_t i = 0; i < run.size(); ++i) {
            const Pass& q = run[i];
            if (q.key.stage == stage && q.key.room == room) by_time.push_back({ std::fabs((q.igt ? (float)q.igt : q.entry_ms * 0.06f) - (float)igt), i });
        }
        std::sort(by_time.begin(), by_time.end());
        if (by_time.size() > 6) by_time.resize(6);
        for (const auto& t : by_time) {
            std::vector<Pass> found;
            if (!cut_at(run, t.second, 0.0f, px, py, pz, 30.0f, found)) continue;
            if (found.size() > out.size()) { out = std::move(found); p.dir = d; p.at = t.second; p.key = run[t.second].key; }
            break;
        }
    }
    if (!out.empty()) write_parent(dir, p);
    else DeleteFileA((dir + "\\parent.txt").c_str());
    return out;
}

/* Called with the stretch just opened. */
static void follow_run(Stretch& s, uint32_t igt, float px, float py, float pz) {
    bool sure = false;
    const std::vector<Pass> run = run_from_here(s.dir, igt, s.start.stage, s.start.room, px, py, pz, sure);
    s.ref = join_runs(run, s.ref, !sure, s.mine);
}

} // namespace cv_ghost
