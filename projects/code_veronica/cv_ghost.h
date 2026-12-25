#pragma once
/* Speedrun Ghost & Route Overlay (opt-in via CV_GHOST=1, launcher toggle, or live hotkey).
 * - Read-only on guest memory (player 18-joint skeleton + room + HD camera).
 * - Separates recordings by (stage, room, prev_stage, prev_room) and, in the whole
 *   run, by visit; after loading a save, by the spot where the player stands.
 * - Uses Load-Removed Time (LRT): pauses cleanly during inventory, menus, doors & pause.
 * - Compresses ghost files with zlib (~4-5 MB for a full 1h30 run).
 * - Zero impact on game logic, RNG, or performance when off. */

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <windows.h>
#include <zlib.h>

#include "cv_version.h"
#include "cv_scene_region.h"
#include "cv_srt.h"
#include "cv_lrt.h"
#include "cv_ghost_load.h"
#include "../../libs/video/rsx_ui_batch.h"
#include "../../libs/video/rsx_perf_overlay.h"

extern "C" {
    uint8_t  vm_read8(uint64_t addr);
    uint32_t vm_read32(uint64_t addr);
    extern uint8_t* vm_base;
}

extern "C" void* rsx_d3d12_window(void);
extern "C" int   cv_focus_pause_active(void);
std::wstring cv_key_cap_label(int vk);

namespace cv_ghost {

static constexpr int kGhostJointCount = 18;
/* Indices in the 22-bone CVX humanoid skeleton (Claire, Chris, Steve, Wesker):
 * 0:pelvis(1), 1:chest(3), 2:neck(4), 3:head(5),
 * 4:r_sh(7), 5:r_elb(8), 6:r_hnd(9),
 * 7:l_sh(11), 8:l_elb(12), 9:l_hnd(13),
 * 10:r_hip(14), 11:r_knee(15), 12:r_ank(16), 13:r_toe(17),
 * 14:l_hip(18), 15:l_knee(19), 16:l_ank(20), 17:l_toe(21) */
static constexpr uint8_t kGhostBoneIdx[kGhostJointCount] = {
    1, 3, 4, 5,
    7, 8, 9,
    11, 12, 13,
    14, 15, 16, 17,
    18, 19, 20, 21
};

struct Sample {
    float t_ms;
    float x, y, z;
    float yaw;
    uint8_t has_bones;
    uint8_t pad[3];
    /* Joint offsets relative to (x,y,z), fixed-point * 100 (1 mm precision). */
    int16_t j[kGhostJointCount][3];
};

struct RoomKey {
    uint8_t stage = 0xFF, room = 0xFF;
    uint8_t prev_stage = 0xFF, prev_room = 0xFF;
    uint8_t variant = 0; /* only for the name on screen: never compared nor saved */
    uint16_t visit = 0; /* rooms: 0, or a starting spot (see settle_start); stretches: 1..N = visit since the start */

    bool operator<(const RoomKey& o) const {
        if (stage != o.stage) return stage < o.stage;
        if (room != o.room) return room < o.room;
        if (prev_stage != o.prev_stage) return prev_stage < o.prev_stage;
        if (prev_room != o.prev_room) return prev_room < o.prev_room;
        return visit < o.visit;
    }
};

/* The room as the F7 maps write it: area, room in decimal, variant (RM_0100). */
inline void room_name(wchar_t (&t)[16], const RoomKey& k) {
    std::swprintf(t, 16, L"RM_%u%02u%u", (unsigned)k.stage, (unsigned)k.room, (unsigned)k.variant);
}

struct RoomGhost {
    RoomKey key{};
    float duration_ms = 0.0f;
    float entry_run_lrt_ms = 0.0f; /* global run LRT when ghost entered this room (Run mode) */
    std::vector<Sample> samples;
    bool valid() const { return samples.size() >= 2 && duration_ms > 100.0f; }
};

struct SplitHistoryEntry {
    RoomKey key{};
    float room_ms = 0.0f;    /* from door to door */
    float total_ms = 0.0f;   /* since the save (or since the start) */
    float time_ms = 0.0f;    /* the one of the two that is compared */
    float best_ms = 0.0f;
    float delta_ms = 0.0f;
    bool has_best = false;
    bool is_new_best = false;
};

struct HudSnapshot {
    bool active = false;
    bool show_best = true;
    bool two_ghosts = false;     /* F4 has something to switch to */
    bool practice_mode = false;
    bool wait_door = false;      /* turned on in the middle of a room: starts at the next door */
    bool rerec = false;          /* this pass replaces the recording at the door */
    bool rerec_next = false;     /* F11 was pressed after a door: it starts when the save is loaded */
    bool can_rerec = false;
    RoomKey key{};
    float lrt_ms = 0.0f;
    float ref_ms = 0.0f;
    float ref_room_ms = 0.0f;
    bool has_ref = false;
    bool ref_best = true;        /* the ghost shown is the best time (not the last pass) */
    bool has_delta = false;      /* the difference means something: both have started walking */
    bool on_route = false;       /* the player was found on the ghost's route */
    float delta_ms = 0.0f;       /* + behind the ghost, - ahead of it */
    float player_part = 0.0f;    /* 0..1 of the ghost's route through the room */
    float ghost_part = 0.0f;
    const std::vector<SplitHistoryEntry>* recent = nullptr;   /* every room played, in order */
    const std::vector<SplitHistoryEntry>* ahead = nullptr;    /* the rooms to come, as they were recorded */
};

struct Vec3 { float x, y, z; };

static inline float read_f32(uint32_t addr) {
    uint32_t w = vm_read32(addr);
    float f = 0.0f;
    std::memcpy(&f, &w, 4);
    return f;
}

static inline double now_ms() {
    static double qpf_ms = 0.0;
    LARGE_INTEGER li;
    if (qpf_ms == 0.0) {
        QueryPerformanceFrequency(&li);
        qpf_ms = 1000.0 / (double)li.QuadPart;
    }
    QueryPerformanceCounter(&li);
    return (double)li.QuadPart * qpf_ms;
}

static inline const wchar_t* stage_label(uint8_t stage) {
    switch (stage) {
        case 0: return L"Prisao";
        case 1: return L"Patio";
        case 2: return L"Palacio";
        case 3: return L"Residencia";
        case 4: return L"Treinamento";
        case 5: return L"Base";
        case 6: return L"Antartida 1";
        case 7: return L"Antartida 2";
        case 8: return L"Antartida 3";
        case 9: return L"Battle";
        default: return L"Sala";
    }
}

struct CameraProj {
    float m[16]{};   /* exact 4x4 row-major View Matrix from hd_camera + 0x0E0 */
    float fx = 1.49f;
    float fy = 2.65f;
    bool ok = false;
};

static bool read_camera(uint32_t width, uint32_t height, CameraProj& cam) {
    cam.ok = false;
    if (!vm_base || width < 64 || height < 64) return false;
    const uint32_t mgr = vm_read32(CV_SCENE_CAMERA_MANAGER);
    const uint32_t hd  = (mgr && mgr > 0x10000u) ? vm_read32(mgr + 0x44u) : 0u;
    if (!hd || hd < 0x10000u) return false;

    /* Exact 4x4 View Matrix at hd_camera + 0x0E0 (includes HD widescreen pullback,
     * dynamic panning, camera shake, and roll — 100% exact in every room & camera). */
    for (unsigned i = 0; i < 16; ++i) {
        cam.m[i] = read_f32(hd + 0x0E0u + 4u * i);
        if (!std::isfinite(cam.m[i])) return false;
    }
    const float r0_len = cam.m[0]*cam.m[0] + cam.m[4]*cam.m[4] + cam.m[8]*cam.m[8];
    if (r0_len < 0.25f || r0_len > 4.0f) return false;

    float fov_rad = 45.0f * (3.14159265f / 180.0f);
    const float fov_raw = read_f32(hd + 0x3Cu);
    if (std::isfinite(fov_raw)) {
        if (fov_raw > 0.15f && fov_raw < 2.5f) fov_rad = fov_raw;
        else if (fov_raw >= 10.0f && fov_raw <= 130.0f) fov_rad = fov_raw * (3.14159265f / 180.0f);
    }
    float aspect = read_f32(hd + 0x38u);
    if (!std::isfinite(aspect) || aspect < 0.5f || aspect > 4.0f) {
        aspect = (float)width / (float)height;
    }
    cam.fy = 1.0f / std::tan(fov_rad * 0.5f);
    cam.fx = cam.fy / aspect;
    cam.ok = true;
    return true;
}

static inline void world_to_view(const CameraProj& cam, Vec3 w,
                                 float& vx, float& vy, float& depth) {
    vx    = w.x * cam.m[0] + w.y * cam.m[4] + w.z * cam.m[8]  + cam.m[12];
    vy    = w.x * cam.m[1] + w.y * cam.m[5] + w.z * cam.m[9]  + cam.m[13];
    depth = w.x * cam.m[2] + w.y * cam.m[6] + w.z * cam.m[10] + cam.m[14];
}

static inline bool clip_line_2d(float& x0, float& y0, float& x1, float& y1,
                                float xmin, float ymin, float xmax, float ymax) {
    const float dx = x1 - x0, dy = y1 - y0;
    float t0 = 0.0f, t1 = 1.0f;
    auto clip = [&](float p, float q) -> bool {
        if (std::fabs(p) < 1e-6f) return q >= 0.0f;
        const float r = q / p;
        if (p < 0.0f) { if (r > t1) return false; if (r > t0) t0 = r; }
        else          { if (r < t0) return false; if (r < t1) t1 = r; }
        return true;
    };
    if (!clip(-dx, x0 - xmin) || !clip(dx, xmax - x0) ||
        !clip(-dy, y0 - ymin) || !clip(dy, ymax - y0)) return false;
    const float nx0 = x0 + t0 * dx, ny0 = y0 + t0 * dy;
    const float nx1 = x0 + t1 * dx, ny1 = y0 + t1 * dy;
    x0 = nx0; y0 = ny0; x1 = nx1; y1 = ny1;
    return true;
}

static void push_line(std::vector<rsx_ui_quad>& out, float x0, float y0, float x1, float y1,
                      float thickness, uint32_t argb, uint32_t width, uint32_t height) {
    if (out.size() > 48000) return;
    const float fw = (float)width, fh = (float)height;
    if (!clip_line_2d(x0, y0, x1, y1, -thickness, -thickness, fw + thickness, fh + thickness)) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    if (std::fabs(dx) < thickness * 0.6f) {
        const float y_min = (y0 < y1) ? y0 : y1;
        out.push_back({x0 - thickness * 0.5f, y_min, thickness, std::fabs(dy) + thickness * 0.5f, argb, 0});
        return;
    }
    if (std::fabs(dy) < thickness * 0.6f) {
        const float x_min = (x0 < x1) ? x0 : x1;
        out.push_back({x_min, y0 - thickness * 0.5f, std::fabs(dx) + thickness * 0.5f, thickness, argb, 0});
        return;
    }
    const float step_px = std::max(1.25f, thickness * 0.65f);
    int steps = (int)std::ceil(len / step_px);
    if (steps > 160) steps = 160;
    const float inv = 1.0f / (float)steps;
    const float half = thickness * 0.5f;
    for (int i = 0; i <= steps; ++i) {
        const float t = (float)i * inv;
        const float cx = x0 + dx * t;
        const float cy = y0 + dy * t;
        out.push_back({cx - half, cy - half, thickness, thickness, argb, 0});
    }
}

static void push_line3d(std::vector<rsx_ui_quad>& out, const CameraProj& cam,
                        Vec3 a, Vec3 b, float thickness, uint32_t argb,
                        uint32_t width, uint32_t height) {
    float vx0, vy0, d0, vx1, vy1, d1;
    world_to_view(cam, a, vx0, vy0, d0);
    world_to_view(cam, b, vx1, vy1, d1);
    const float kNear = 0.25f;
    if (d0 <= kNear && d1 <= kNear) return;
    if (d0 < kNear) {
        const float t = (kNear - d0) / (d1 - d0);
        vx0 += (vx1 - vx0) * t;
        vy0 += (vy1 - vy0) * t;
        d0 = kNear;
    } else if (d1 < kNear) {
        const float t = (kNear - d1) / (d0 - d1);
        vx1 += (vx0 - vx1) * t;
        vy1 += (vy0 - vy1) * t;
        d1 = kNear;
    }
    const float fw = (float)width, fh = (float)height;
    const float x0 = (0.5f + 0.5f * ((vx0 * cam.fx) / d0)) * fw;
    const float y0 = (0.5f + 0.5f * ((vy0 * cam.fy) / d0)) * fh;
    const float x1 = (0.5f + 0.5f * ((vx1 * cam.fx) / d1)) * fw;
    const float y1 = (0.5f + 0.5f * ((vy1 * cam.fy) / d1)) * fh;
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1)) return;
    push_line(out, x0, y0, x1, y1, thickness, argb, width, height);
}

static void make_ghost_path(char* buf, size_t cap, const RoomKey& k, bool is_best) {
    CreateDirectoryA("ghosts", NULL);
    std::snprintf(buf, cap, "ghosts\\r_%02X_%02X_p%02X_%02X_v%u_%s.cvghost",
                  (unsigned)k.stage, (unsigned)k.room,
                  (unsigned)k.prev_stage, (unsigned)k.prev_room,
                  (unsigned)k.visit, is_best ? "best" : "last");
}

static bool zlib_compress_buf(const uint8_t* src, size_t src_len, std::vector<uint8_t>& dst) {
    z_stream zs{};
    if (deflateInit(&zs, 6) != Z_OK) return false;
    dst.resize(src_len + (src_len >> 3) + 64);
    zs.next_in = const_cast<Bytef*>(src);
    zs.avail_in = (uInt)src_len;
    zs.next_out = dst.data();
    zs.avail_out = (uInt)dst.size();
    const int rc = deflate(&zs, Z_FINISH);
    const size_t out_len = zs.total_out;
    deflateEnd(&zs);
    if (rc != Z_STREAM_END) { dst.clear(); return false; }
    dst.resize(out_len);
    return true;
}

static bool zlib_uncompress_buf(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len) {
    z_stream zs{};
    if (inflateInit(&zs) != Z_OK) return false;
    zs.next_in = const_cast<Bytef*>(src);
    zs.avail_in = (uInt)src_len;
    zs.next_out = dst;
    zs.avail_out = (uInt)dst_len;
    const int rc = inflate(&zs, Z_FINISH);
    const size_t out_len = zs.total_out;
    inflateEnd(&zs);
    return (rc == Z_STREAM_END) && (out_len == dst_len);
}

/* Format v4: zlib-compressed sample payload + global run entry LRT (~4-5 MB full run). */
static bool pack_ghost(const RoomGhost& g, std::vector<uint8_t>& comp) {
    return g.valid() && zlib_compress_buf(reinterpret_cast<const uint8_t*>(g.samples.data()), g.samples.size() * sizeof(Sample), comp);
}

/* These files are read and written by the thread that draws: a slow or sleeping disk stops the picture. Logged when it does. */
struct SlowDisk {
    const char* what; const char* path; ULONGLONG t0 = GetTickCount64();
    SlowDisk(const char* w, const char* p) : what(w), path(p) {}
    ~SlowDisk() { const ULONGLONG ms = GetTickCount64() - t0; if (ms >= 50) std::fprintf(stderr, "[GHOST] slow disk: %s took %llu ms (%s)\n", what, (unsigned long long)ms, path); }
};

static bool write_ghost(const char* path, const RoomGhost& g, const std::vector<uint8_t>& comp) {
    const SlowDisk timing("write", path);
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const uint32_t magic = 0x48475643u; /* 'CVGH' */
    const uint32_t ver   = 4u;
    const uint32_t sr    = ((uint32_t)g.key.stage << 24) | ((uint32_t)g.key.room << 16) |
                           ((uint32_t)g.key.prev_stage << 8) | g.key.prev_room;
    const uint32_t vis   = g.key.visit;
    const uint32_t cnt   = (uint32_t)g.samples.size();
    const uint32_t csz   = (uint32_t)comp.size();
    std::fwrite(&magic, 4, 1, f);
    std::fwrite(&ver,   4, 1, f);
    std::fwrite(&sr,    4, 1, f);
    std::fwrite(&vis,   4, 1, f);
    std::fwrite(&g.duration_ms, 4, 1, f);
    std::fwrite(&g.entry_run_lrt_ms, 4, 1, f);
    std::fwrite(&cnt,   4, 1, f);
    std::fwrite(&csz,   4, 1, f);
    const bool whole = std::fwrite(comp.data(), 1, csz, f) == csz;
    return std::fclose(f) == 0 && whole;
}

static bool read_ghost(const char* path, const RoomKey& k, RoomGhost& out) {
    const SlowDisk timing("read", path);
    out = {};
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    uint32_t magic = 0, ver = 0, sr = 0, vis = 0, cnt = 0, csz = 0;
    float dur = 0.0f, entry_lrt = 0.0f;
    if (std::fread(&magic, 4, 1, f) != 1 || magic != 0x48475643u ||
        std::fread(&ver,   4, 1, f) != 1 || (ver != 3u && ver != 4u) ||
        std::fread(&sr,    4, 1, f) != 1 ||
        std::fread(&vis,   4, 1, f) != 1 ||
        std::fread(&dur,   4, 1, f) != 1) {
        std::fclose(f);
        return false;
    }
    if (ver >= 4u) {
        if (std::fread(&entry_lrt, 4, 1, f) != 1) { std::fclose(f); return false; }
    }
    if (std::fread(&cnt, 4, 1, f) != 1 || cnt < 2 || cnt > 200000 ||
        std::fread(&csz, 4, 1, f) != 1 || csz < 4 || csz > 32 * 1024 * 1024) {
        std::fclose(f);
        return false;
    }
    std::vector<uint8_t> comp(csz);
    if (std::fread(comp.data(), 1, csz, f) != csz) {
        std::fclose(f);
        return false;
    }
    std::fclose(f);

    out.samples.resize(cnt);
    const size_t raw_bytes = (size_t)cnt * sizeof(Sample);
    if (!zlib_uncompress_buf(comp.data(), csz,
                             reinterpret_cast<uint8_t*>(out.samples.data()), raw_bytes)) {
        out = {};
        return false;
    }
    out.key = k;
    out.duration_ms = dur;
    out.entry_run_lrt_ms = entry_lrt;
    return true;
}

static bool load_ghost(const RoomKey& k, bool is_best, RoomGhost& out) {
    char path[160];
    make_ghost_path(path, sizeof path, k, is_best);
    return read_ghost(path, k, out);
}

static void delete_all_ghost_files(const std::string& dir = "ghosts") {
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string name = fd.cFileName, path = dir + "\\" + name;
        const bool stretch = dir != "ghosts";
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!stretch && name.rfind("t_", 0) == 0) { delete_all_ghost_files(path); RemoveDirectoryA(path.c_str()); }
        } else if (name.size() > 8 && name.compare(name.size() - 8, 8, ".cvghost") == 0) DeleteFileA(path.c_str());
        else if (stretch && (name == "best.txt" || name == "last.txt" || name == "now.txt" || name == "part.txt" || name == "parent.txt" || name == "from.txt")) DeleteFileA(path.c_str());
        else if (name == "times.txt") DeleteFileA(path.c_str());   /* left by a test version */
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static bool sample_ghost_at(const RoomGhost& g, float t_ms, Sample& out, float& speed) {
    if (!g.valid()) return false;
    const auto& s = g.samples;
    if (t_ms <= s.front().t_ms) { out = s.front(); speed = 0.0f; return true; }
    if (t_ms >= s.back().t_ms)  { out = s.back();  speed = 0.0f; return true; }
    auto it = std::lower_bound(s.begin(), s.end(), t_ms,
        [](const Sample& a, float t) { return a.t_ms < t; });
    if (it == s.begin()) { out = *it; speed = 0.0f; return true; }
    const Sample& b = *it;
    const Sample& a = *(it - 1);
    const float dt = b.t_ms - a.t_ms;
    const float f = (dt > 0.001f) ? (t_ms - a.t_ms) / dt : 0.0f;
    out.t_ms = t_ms;
    out.x = a.x + (b.x - a.x) * f;
    out.y = a.y + (b.y - a.y) * f;
    out.z = a.z + (b.z - a.z) * f;
    float dyaw = b.yaw - a.yaw;
    while (dyaw >  3.14159265f) dyaw -= 6.2831853f;
    while (dyaw < -3.14159265f) dyaw += 6.2831853f;
    out.yaw = a.yaw + dyaw * f;
    out.has_bones = (a.has_bones && b.has_bones) ? 1u : 0u;
    if (out.has_bones) {
        for (int k = 0; k < kGhostJointCount; ++k) {
            for (int c = 0; c < 3; ++c) {
                const float v = (float)a.j[k][c] + ((float)b.j[k][c] - (float)a.j[k][c]) * f;
                out.j[k][c] = (int16_t)std::lround(v);
            }
        }
    }
    const float dist = std::sqrt((b.x - a.x)*(b.x - a.x) + (b.z - a.z)*(b.z - a.z));
    speed = (dt > 1.0f) ? (dist / (dt * 0.001f)) : 0.0f;
    return true;
}

static inline bool project_pt3d(const CameraProj& cam, Vec3 w, uint32_t width, uint32_t height,
                                float& sx, float& sy, float& depth) {
    float vx, vy;
    world_to_view(cam, w, vx, vy, depth);
    if (depth <= 0.25f) return false;
    sx = (0.5f + 0.5f * ((vx * cam.fx) / depth)) * (float)width;
    sy = (0.5f + 0.5f * ((vy * cam.fy) / depth)) * (float)height;
    return std::isfinite(sx) && std::isfinite(sy);
}

/* Ultra-lightweight 2px horizontal scanline fill for a 2D convex quad (zero overlap,
 * uniform translucent hologram fill — ~20-40 quads per limb, < 0.01 ms). */
static void fill_quad2d(std::vector<rsx_ui_quad>& out, const float vx[4], const float vy[4],
                        uint32_t argb, uint32_t width, uint32_t height) {
    if (out.size() > 46000) return;
    float ymin = vy[0], ymax = vy[0];
    for (int i = 1; i < 4; ++i) {
        if (vy[i] < ymin) ymin = vy[i];
        if (vy[i] > ymax) ymax = vy[i];
    }
    const float fw = (float)width, fh = (float)height;
    if (ymax < 0.0f || ymin > fh) return;
    const float y0 = std::max(0.0f, std::floor(ymin));
    const float y1 = std::min(fh, std::ceil(ymax));
    const float step = std::max(2.0f, (y1 - y0) / 48.0f);
    for (float y = y0; y < y1; y += step) {
        const float yc = y + step * 0.5f;
        float x_lo = 1e9f, x_hi = -1e9f;
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) & 3;
            const float ay = vy[i], by = vy[j];
            if ((ay <= yc && by > yc) || (by <= yc && ay > yc)) {
                const float t = (yc - ay) / (by - ay);
                const float x = vx[i] + (vx[j] - vx[i]) * t;
                if (x < x_lo) x_lo = x;
                if (x > x_hi) x_hi = x;
            }
        }
        if (x_hi <= x_lo) continue;
        const float cl = std::max(0.0f, x_lo);
        const float cr = std::min(fw, x_hi);
        if (cr - cl >= 1.0f) {
            out.push_back({cl, y, cr - cl, std::min(step, y1 - y), argb, 0});
        }
    }
}

/* Alpha of a colour times the ghost's opacity (100% leaves it as it is). */
static inline uint32_t scale_alpha(uint32_t argb, float op) {
    if (op >= 0.999f) return argb;
    return ((uint32_t)std::lround((float)(argb >> 24) * op) << 24) | (argb & 0xFFFFFFu);
}

static void draw_limb_tube(std::vector<rsx_ui_quad>& out, const CameraProj& cam,
                           Vec3 a, Vec3 b, float ra, float rb, float thickness,
                           uint32_t argb, uint32_t width, uint32_t height,
                           uint32_t fill_argb = 0) {
    Vec3 d = { b.x - a.x, b.y - a.y, b.z - a.z };
    const float len = std::sqrt(d.x*d.x + d.y*d.y + d.z*d.z);
    if (len < 0.05f) return;

    /* Clean translucent hologram body silhouette fill (2px scanlines, zero overlap). */
    if (fill_argb != 0) {
        float ax, ay, da, bx, by, db;
        if (project_pt3d(cam, a, width, height, ax, ay, da) &&
            project_pt3d(cam, b, width, height, bx, by, db)) {
            const float dx2 = bx - ax, dy2 = by - ay;
            const float l2 = std::sqrt(dx2*dx2 + dy2*dy2);
            if (l2 >= 1.0f && l2 < (float)width * 1.5f) {
                const float px = -dy2 / l2, py = dx2 / l2;
                const float hscale = (float)height * 0.5f * cam.fy;
                const float r_a = std::clamp((ra / da) * hscale, 1.5f, (float)width * 0.15f);
                const float r_b = std::clamp((rb / db) * hscale, 1.5f, (float)width * 0.15f);
                const float qx[4] = { ax + px * r_a, ax - px * r_a, bx - px * r_b, bx + px * r_b };
                const float qy[4] = { ay + py * r_a, ay - py * r_a, by - py * r_b, by + py * r_b };
                fill_quad2d(out, qx, qy, fill_argb, width, height);
            }
        }
    }

    /* Single crisp inner skeleton bone line down the center (clean, zero clutter). */
    push_line3d(out, cam, a, b, thickness, argb, width, height);
}

static void draw_ghost_skeleton(std::vector<rsx_ui_quad>& out, const CameraProj& cam,
                                const Sample& gs, float t_sec, float op,
                                uint32_t width, uint32_t height) {
    Vec3 J[kGhostJointCount];
    for (int k = 0; k < kGhostJointCount; ++k) {
        J[k] = { gs.x + (float)gs.j[k][0] * 0.01f,
                 gs.y + (float)gs.j[k][1] * 0.01f,
                 gs.z + (float)gs.j[k][2] * 0.01f };
    }
    const float scale_px = std::max(1.5f, (float)height / 580.0f);
    const uint32_t col_bone = scale_alpha(0x2A78F4FFu, op); /* ultra-translucent inner skeleton (~26% effective) */
    const uint32_t col_chev = scale_alpha(0x388AF8FFu, op); /* subtle translucent arrow */
    const uint32_t col_fill = scale_alpha(0x1632D8FFu, op); /* ultra-misty ~9% hologram silhouette fill */

    Vec3 mid_hip = { (J[10].x + J[14].x) * 0.5f, (J[10].y + J[14].y) * 0.5f, (J[10].z + J[14].z) * 0.5f };
    Vec3 mid_sh  = { (J[4].x  + J[7].x)  * 0.5f, (J[4].y  + J[7].y)  * 0.5f, (J[4].z  + J[7].z)  * 0.5f };

    /* Torso silhouette + inner spine, shoulders & hips */
    draw_limb_tube(out, cam, mid_hip, J[0],   1.35f, 1.15f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[0],    J[1],   1.15f, 1.45f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[1],    mid_sh, 1.45f, 1.55f, scale_px, col_bone, width, height, col_fill);
    push_line3d(out, cam, J[4],  J[7],  scale_px, col_bone, width, height);
    push_line3d(out, cam, J[10], J[14], scale_px, col_bone, width, height);

    /* Neck + soft rounded head silhouette */
    draw_limb_tube(out, cam, mid_sh, J[2], 0.45f, 0.40f, scale_px * 0.9f, col_bone, width, height, col_fill);
    Vec3 head_c = { J[3].x, J[3].y + 0.65f, J[3].z };
    {
        float hx, hy, hd;
        if (project_pt3d(cam, head_c, width, height, hx, hy, hd)) {
            const float hscale = (float)height * 0.5f * cam.fy;
            const float hr = std::clamp((0.92f / hd) * hscale, 2.5f, (float)width * 0.10f);
            /* Octagonal head silhouette fill (top cap + mid band + chin) */
            const float qm_x[4] = { hx - hr * 0.90f, hx + hr * 0.90f, hx + hr * 0.85f, hx - hr * 0.85f };
            const float qm_y[4] = { hy - hr * 0.55f, hy - hr * 0.55f, hy + hr * 0.55f, hy + hr * 0.55f };
            const float qt_x[4] = { hx - hr * 0.55f, hx + hr * 0.55f, hx + hr * 0.90f, hx - hr * 0.90f };
            const float qt_y[4] = { hy - hr * 1.00f, hy - hr * 1.00f, hy - hr * 0.55f, hy - hr * 0.55f };
            const float qb_x[4] = { hx - hr * 0.85f, hx + hr * 0.85f, hx + hr * 0.50f, hx - hr * 0.50f };
            const float qb_y[4] = { hy + hr * 0.55f, hy + hr * 0.55f, hy + hr * 0.95f, hy + hr * 0.95f };
            fill_quad2d(out, qt_x, qt_y, col_fill, width, height);
            fill_quad2d(out, qm_x, qm_y, col_fill, width, height);
            fill_quad2d(out, qb_x, qb_y, col_fill, width, height);
        }
    }
    push_line3d(out, cam, J[2], head_c, scale_px * 0.9f, col_bone, width, height);

    /* Arms (translucent fill + single inner bone line) */
    draw_limb_tube(out, cam, J[4], J[5], 0.46f, 0.36f, scale_px * 0.95f, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[5], J[6], 0.36f, 0.28f, scale_px * 0.95f, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[7], J[8], 0.46f, 0.36f, scale_px * 0.95f, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[8], J[9], 0.36f, 0.28f, scale_px * 0.95f, col_bone, width, height, col_fill);

    /* Legs + feet (translucent fill + single inner bone line) */
    draw_limb_tube(out, cam, J[10], J[11], 0.64f, 0.48f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[11], J[12], 0.46f, 0.34f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[12], J[13], 0.36f, 0.28f, scale_px * 0.9f, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[14], J[15], 0.64f, 0.48f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[15], J[16], 0.46f, 0.34f, scale_px, col_bone, width, height, col_fill);
    draw_limb_tube(out, cam, J[16], J[17], 0.36f, 0.28f, scale_px * 0.9f, col_bone, width, height, col_fill);

    const float c = std::cos(gs.yaw), s = std::sin(gs.yaw);
    const float bob = std::sin(t_sec * 4.5f) * 0.14f;
    Vec3 cv_tip = { head_c.x, head_c.y + 1.55f + bob, head_c.z };
    Vec3 cv_l   = { head_c.x - 0.25f * c, head_c.y + 1.80f + bob, head_c.z + 0.25f * s };
    Vec3 cv_r   = { head_c.x + 0.25f * c, head_c.y + 1.80f + bob, head_c.z - 0.25f * s };
    push_line3d(out, cam, cv_l, cv_tip, scale_px * 0.95f, col_chev, width, height);
    push_line3d(out, cam, cv_r, cv_tip, scale_px * 0.95f, col_chev, width, height);
}

static void draw_ghost_figure(std::vector<rsx_ui_quad>& out, const CameraProj& cam,
                              const Sample& gs, float speed, float t_sec, float op,
                              uint32_t width, uint32_t height) {
    if (gs.has_bones) {
        draw_ghost_skeleton(out, cam, gs, t_sec, op, width, height);
        return;
    }
    const float c = std::cos(gs.yaw), s = std::sin(gs.yaw);
    auto local = [&](float lx, float ly, float lz) -> Vec3 {
        return { gs.x + lx * c + lz * s, gs.y + ly, gs.z - lx * s + lz * c };
    };
    const float scale_px = std::max(1.4f, (float)height / 600.0f);
    const uint32_t col_main = scale_alpha(0x3A48ECFFu, op);
    const uint32_t col_limb = scale_alpha(0x2E28D2F5u, op);
    const uint32_t col_chev = scale_alpha(0x568AF8FFu, op);
    const float stride = std::min(1.0f, speed / 18.0f);
    const float phase = t_sec * 11.5f;
    const float swing = std::sin(phase) * 2.5f * stride;
    const float lift_l = std::max(0.0f,  std::cos(phase)) * 1.3f * stride;
    const float lift_r = std::max(0.0f, -std::cos(phase)) * 1.3f * stride;
    draw_limb_tube(out, cam, local(0, 7.6f, 0), local(0, 12.8f, 0), 1.3f, 1.5f, scale_px, col_main, width, height);
    draw_limb_tube(out, cam, local(0, 12.8f, 0), local(0, 15.2f, 0), 0.5f, 0.9f, scale_px, col_main, width, height);
    draw_limb_tube(out, cam, local(-0.9f, 7.6f, 0), local(-0.9f, 0.2f + lift_l,  swing), 0.55f, 0.35f, scale_px, col_limb, width, height);
    draw_limb_tube(out, cam, local( 0.9f, 7.6f, 0), local( 0.9f, 0.2f + lift_r, -swing), 0.55f, 0.35f, scale_px, col_limb, width, height);
    const float bob = std::sin(t_sec * 4.5f) * 0.14f;
    push_line3d(out, cam, local(-0.25f, 16.8f + bob, 0), local(0, 16.55f + bob, 0), scale_px * 0.95f, col_chev, width, height);
    push_line3d(out, cam, local( 0.25f, 16.8f + bob, 0), local(0, 16.55f + bob, 0), scale_px * 0.95f, col_chev, width, height);
}

} // namespace cv_ghost

#include "cv_ghost_visual.h"
#include "cv_ghost_stretch.h"
#include "cv_ghost_return.h"
#include "cv_ghost_i18n.h"

namespace cv_ghost {

struct State {
    bool initialized = false;
    bool enabled = false;
    bool hidden = false;        /* F3 while it is on: nothing on screen, everything goes on behind */
    bool show_best = true;      /* true = Best PB, false = Last run */
    bool practice_mode = false; /* false = the ghost never waits, from the save (or door) where it started on;
                                 * true = it leaves with the player again in every room */
    bool show_panel = true;     /* used in Stage 2 mini-panel */
    int  panel_corner = 3;      /* 0=TL, 1=TR, 2=BL, 3=BR */
    int  panel_rows = 4;        /* 0, 2, 4, 6, 8 recent rooms in panel */

    /* Look, chosen in the launcher and read again while the game runs. */
    int   figure = FIG_LINES;
    int   trail = TRAIL_THIN;
    float opacity = 1.0f;       /* 0.1..1: the ghost and its path */

    int key_toggle = VK_F3;
    int key_best_last = VK_F4;
    int key_power = VK_OEM_PLUS; /* really off: nothing shown, nothing recorded; the key of = and + */
    bool k_power_prev = false;
    int key_rerec = VK_F11;     /* record this room again; pressed twice: never mind */
    bool k_toggle_prev = false;
    bool k_bl_prev = false;
    bool two_ghosts = false;    /* best and last are both here, and are not the same recording */
    bool k_rerec_prev = false;
    int  env_ghost_last = -1;
    int  env_clear_gen = 0;
    double last_env_poll_ms = -1000.0;

    uint8_t cur_stage = 0xFF, cur_room = 0xFF;
    uint8_t prev_stage = 0xFF, prev_room = 0xFF;
    uint32_t last_igt_frames = 0;
    bool in_room = false;
    bool wait_door = false;     /* switched on (or changed) in the middle of a room: a pass from here would be a false time */
    bool settled = false;       /* the recordings of this room were looked up */
    bool rerec = false;         /* the pass of rerec_key replaces its recording when it reaches the door */
    RoomKey rerec_key{};
    /* A save being loaded: for a moment the old room goes on with the new room's number. */
    bool     away = false;      /* the game is out of play: a change of character, the title, the ending */
    double   away_ms = 0.0, rank_ms = -1.0;
    bool     loading = false;
    unsigned loads_seen = 0;
    double   load_ms = 0.0, idle_ms = -1.0;   /* when it began; since when there is no control */
    uint32_t load_actor = 0;
    Stretch stretch;            /* since the save was loaded: what both ways of playing record */
    uint32_t room_igt = 0;      /* the game's own clock at the door of this room */
    uint16_t visit = 0;         /* 1..N: how many times this door was crossed in this stretch */
    bool  started = false;      /* start_x/z hold where the player got control in this room */
    float start_x = 0.0f, start_z = 0.0f;

    /* Load-Removed Time (LRT): the ticks of cv_lrt.h, the very clock of the SRT panel.
     * Counts during gameplay, cutscenes & inventory; stands still in doors and in any pause. */
    double run_lrt_ms = 0.0;        /* cumulative LRT across the whole run */
    double room_entry_lrt_ms = 0.0; /* run_lrt_ms when player entered the current room */
    double room_lrt_ms = 0.0;       /* LRT elapsed inside the current room */
    double last_wall_ms = 0.0;
    uint32_t lrt_ticks = 0;     /* the clock as last read */
    double smooth_ms = 0.0;     /* between two of its ticks: for movement, never for a time that is told */
    double base_ms = 0.0;       /* what the clock already had when a new game's run began: added to what is shown */
    double last_sample_lrt_ms = -100.0;

    /* Visit counters per (stage, room, prev_stage, prev_room) in Run mode. */
    std::map<uint32_t, uint16_t> visit_counts;

    RoomKey cur_key{};
    RoomGhost rec;
    RoomGhost best_ghost;
    RoomGhost last_ghost;
    bool lent = false;          /* room by room: best_ghost is from a run that went by this save, not a recording of it */
    std::vector<SplitHistoryEntry> history, ahead;
    bool ahead_best = true;

    /* Route of the ghost being shown, and where the player is on it. */
    std::vector<float> play_cum, rec_cum;
    const Sample* play_data = nullptr;
    size_t play_size = 0;
    LiveDelta live;
    float play_moves_ms = 0.0f; /* the ghost stood still until then */
    bool  compare = false;      /* both have started walking: the difference can be shown */
    float ghost_part = 0.0f, player_part = 0.0f;
    /* Where the time over the ghost's head goes this frame (pixels). */
    bool  tag_on = false;
    float tag_x = 0.0f, tag_y = 0.0f;
};

/* Another ghost or another room: measure the route again. */
static void forget_route(State& st) {
    st.play_cum.clear(); st.play_data = nullptr; st.play_size = 0;
    st.live = {}; st.ghost_part = st.player_part = 0.0f;
    st.play_moves_ms = 0.0f; st.compare = false;
}

static State& state() {
    static State s;
    return s;
}

/* F11 on a stretch counts from its start: pressed after a door, it waits for the save to be loaded again. */
static bool rerec_armed(const State& st) {
    return !st.practice_mode && st.settled && st.rerec && same_key(st.rerec_key, st.stretch.start);
}

static bool rerecording(const State& st) {
    if (!st.settled) return false;
    if (st.practice_mode) return st.rerec && same_key(st.rerec_key, st.cur_key);
    return st.stretch.replaces || (rerec_armed(st) && st.stretch.now.empty());
}

/* The ghost on screen. While recording again it still runs along: it is what there is to beat. */
static const RoomGhost& shown_ghost(const State& st) {
    return st.best_ghost.valid() && (st.show_best || !st.two_ghosts) ? st.best_ghost : st.last_ghost;
}

static const wchar_t* words(cv_ghost_i18n::Id id) {
    const char* e = std::getenv("CV_GHOST_LANG");
    if (!e) e = std::getenv("SRT_LANG");
    return cv_ghost_i18n::get(cv_ghost_i18n::clamp_lang(e ? std::atoi(e) : 1), id);
}

/* A short notice in the player's language, for who hides the box. */
static void say(cv_ghost_i18n::Id id) {
    if (state().hidden) return;
    wchar_t msg[128];
    std::swprintf(msg, 128, L"Ghost  \u00B7  %ls", words(id));
    perf_overlay_toast(msg, 1);
}

/* The rooms after this one in the recording being followed, for the list. */
static void list_ahead(State& st) {
    st.ahead.clear();
    st.ahead_best = st.show_best || !st.two_ghosts;
    const std::vector<Pass>& run = st.ahead_best ? st.stretch.ref : st.stretch.last;
    RoomKey here = st.cur_key;
    here.visit = st.visit;
    size_t at = 0;
    while (at < run.size() && !same_key(run[at].key, here)) ++at;
    for (size_t i = at + 1; i < run.size(); ++i) {
        SplitHistoryEntry e{};
        e.key = run[i].key;
        if (st.practice_mode) e.key.visit = 0;
        e.room_ms = run[i].dur_ms;
        e.total_ms = run[i].end_ms() + (float)st.base_ms;
        st.ahead.push_back(e);
    }
}

/* The recordings of the room just entered. Through a door the key says it all.
 * After loading a save there is no door, so the spot where the player stands
 * tells the recordings of different saves apart. */
static void settle_start(State& st, float px, float py, float pz) {
    st.lent = false;
    RoomKey k = st.cur_key;
    if (k.prev_stage == 0xFF && k.prev_room == 0xFF) {
        static constexpr uint16_t kSpots[] = { 1, 0, 100, 101, 102, 103, 104, 105, 106, 107 };
        int free_spot = -1; bool found = false;
        for (const uint16_t v : kSpots) {
            RoomGhost b;
            k.visit = v;
            if (!load_ghost(k, true, b)) { if (free_spot < 0) free_spot = v; continue; }
            const float dx = b.samples.front().x - px, dz = b.samples.front().z - pz;
            if (dx * dx + dz * dz > 144.0f) continue;
            st.best_ghost = std::move(b); found = true;
            break;
        }
        if (!found) k.visit = (uint16_t)(free_spot >= 0 ? free_spot : 107);
        st.cur_key = k;
        st.rec.key = k;
        if (found) load_ghost(k, false, st.last_ghost);
    } else if (st.practice_mode) {
        load_ghost(k, true, st.best_ghost);
        load_ghost(k, false, st.last_ghost);
        /* Room by room: what a whole run recorded behind the same door serves too. */
        if (k.visit == 0 && !st.best_ghost.valid()) {
            for (uint16_t v = 1; v <= 9; ++v) {
                RoomGhost b;
                k.visit = v;
                if (!load_ghost(k, true, b) || (st.best_ghost.valid() && b.duration_ms >= st.best_ghost.duration_ms)) continue;
                st.best_ghost = std::move(b);
                if (!st.last_ghost.valid()) load_ghost(k, false, st.last_ghost);
            }
        }
    }
    RoomKey here = st.cur_key;
    here.visit = st.visit;
    if (!st.stretch.open) {
        /* The first room since the save (or the door after switching on): the stretch starts here. */
        static bool gathered = false;
        if (!gathered) { gathered = true; gather_runs(); }   /* what was being played when the game was closed */
        open_stretch(st.stretch, st.cur_key);
        st.run_lrt_ms = st.room_lrt_ms;
        st.room_entry_lrt_ms = 0.0;
        st.rec.entry_run_lrt_ms = 0.0f;
        /* From a new game on, the time told is the one of the SRT, with what passed before the player had control. */
        st.base_ms = cv_lrt::counter().from_new_game() ? std::max(0.0, st.lrt_ticks / 0.06 - st.run_lrt_ms) : 0.0;
        st.room_igt = vm_read32(CV_SRT_TIME);
        if (st.cur_key.prev_stage == 0xFF && st.cur_key.prev_room == 0xFF) follow_run(st.stretch, st.room_igt, px, py, pz);
        /* Room by room, the first time at this save. */
        if (st.practice_mode && !st.best_ghost.valid() && !st.stretch.ref.empty() && same_key(st.stretch.ref[0].key, here)) st.lent = read_pass(st.stretch.ref[0], st.best_ghost);
    }
    if (!st.practice_mode) {
        load_pass(st.stretch.ref, here, st.best_ghost);
        load_pass(st.stretch.last, here, st.last_ghost);
    }
    st.two_ghosts = st.best_ghost.valid() && st.last_ghost.valid() &&
        (st.practice_mode ? st.best_ghost.duration_ms != st.last_ghost.duration_ms || st.best_ghost.samples.size() != st.last_ghost.samples.size()
                          : last_differs(st.stretch));
    st.settled = true;
    list_ahead(st);
    if (st.rerec && !same_key(st.rerec_key, st.practice_mode ? st.cur_key : st.stretch.start)) st.rerec = false;
}

static bool gameplay_active(uint32_t& out_actor) {
    out_actor = 0;
    if (!vm_base) return false;
    const uint32_t sys = vm_read32(CV_SCENE_SYSTEM);
    if (!sys || sys < 0x10000u) return false;
    const uint32_t tasks = vm_read32(sys + 0x64u) & ~vm_read32(sys + 0x68u);
    const uint32_t ctrl  = vm_read32(sys + 0x70u);
    if (!(tasks & 0x80u) || (tasks & 0x1803Fu)) return false;
    if (ctrl & 0x00000008u) return false; /* menu / inventory open */
    if (read_f32(sys + 0x2A5D8u) > 0.5f) return false; /* black fade / door load */
    const uint32_t actor = vm_read32(CV_SCENE_ACTOR);
    if (!actor || actor < 0x10000u) return false;
    out_actor = actor;
    return true;
}

static void finish_and_save_room(State& st, uint8_t to_stage, uint8_t to_room) {
    if (!st.in_room || st.wait_door || !st.settled || st.rec.samples.size() < 8) return;
    const float dur = (float)st.room_lrt_ms;
    if (dur < 450.0f) return;
    st.rec.duration_ms = dur;
    st.rec.entry_run_lrt_ms = (float)st.room_entry_lrt_ms;
    st.rec.key = st.cur_key;
    std::vector<uint8_t> packed;
    if (!pack_ghost(st.rec, packed)) return;
    char path[160];

    /* The room by itself. */
    const bool again = rerecording(st);
    RoomGhost room_best;
    if (st.practice_mode) room_best = std::move(st.best_ghost);
    else load_ghost(st.cur_key, true, room_best);
    const bool room_had = room_best.valid() && !st.lent && !(again && st.practice_mode), room_new = !room_had || dur < room_best.duration_ms;
    make_ghost_path(path, sizeof path, st.cur_key, false);
    write_ghost(path, st.rec, packed);
    if (room_new) { make_ghost_path(path, sizeof path, st.cur_key, true); write_ghost(path, st.rec, packed); }

    /* The same pass as part of the stretch. */
    if (st.stretch.open) {
        if (again && !st.practice_mode) st.stretch.replaces = true;
        RoomKey pass = st.cur_key;
        pass.visit = st.visit;
        add_pass(st.stretch, pass, to_stage, to_room, st.room_igt, st.rec, packed);
    }

    std::fprintf(stderr, "[GHOST] room %02X/%02X done: %.2f s, total %.2f s (LRT %.2f, game %.2f)\n", (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                 dur / 1000.0f, (st.run_lrt_ms + st.base_ms) / 1000.0, st.lrt_ticks / 60.0, st.last_igt_frames / 60.0);

    /* What is told to the player: the room's time, or the time since the start when the ghost never waits. */
    const RoomGhost& rival = st.practice_mode ? room_best : st.best_ghost;
    const float start = st.practice_mode ? 0.0f : 1.0f;
    const float mine = dur + start * st.rec.entry_run_lrt_ms;
    const bool had_best = rival.valid();
    const float old_best = had_best ? rival.duration_ms + start * rival.entry_run_lrt_ms : 0.0f;
    const bool is_new_best = !had_best || mine < old_best;

    SplitHistoryEntry he{};
    he.key = st.cur_key;
    he.key.visit = st.practice_mode ? 0 : st.visit;
    he.time_ms = mine;
    he.room_ms = dur;
    he.total_ms = dur + st.rec.entry_run_lrt_ms + (float)st.base_ms;
    he.has_best = had_best;
    he.best_ms = is_new_best ? mine : old_best;
    he.delta_ms = had_best ? (mine - old_best) : 0.0f;
    he.is_new_best = st.practice_mode && is_new_best;   /* gold: a record of the room */
    st.history.push_back(he);
    if (st.history.size() > 5000) st.history.erase(st.history.begin());

    wchar_t msg[144], visit[16] = L"";
    if (he.key.visit > 1) std::swprintf(visit, 16, L" #%u", (unsigned)he.key.visit);
    wchar_t diff[64] = L"";
    if (again) std::swprintf(diff, 64, L"  \u00B7  %ls", words(cv_ghost_i18n::HUD_REREC_DONE));   /* F11 did its job, faster or not */
    else if (had_best) std::swprintf(diff, 64, L"  (%ls%.2fs)", mine < old_best ? L"-" : L"+", std::fabs(mine - old_best) / 1000.0f);
    wchar_t room_text[16]; room_name(room_text, st.cur_key);
    const double told = (mine + start * (float)st.base_ms) / 1000.0;
    wchar_t clock[32];
    if (told < 60.0) std::swprintf(clock, 32, L"%.2fs", told);
    else {
        const unsigned c = (unsigned)(told * 100.0 + 0.5);   /* as in the box: 40:54.78 */
        if (c >= 360000u) std::swprintf(clock, 32, L"%u:%02u:%02u.%02u", c / 360000u, c / 6000u % 60u, c / 100u % 60u, c % 100u);
        else std::swprintf(clock, 32, L"%u:%02u.%02u", c / 6000u, c / 100u % 60u, c % 100u);
    }
    std::swprintf(msg, 144, L"Ghost  \u00B7  %ls%ls: %ls%ls", room_text, visit, clock, diff);
    if (!st.hidden) perf_overlay_toast(msg, is_new_best || again ? 1 : 3);
    if (again) st.rerec = false;
}

inline void reset_run_session(State& st) {
    if (st.stretch.open) {
        /* It ends here: what was played goes into the run it came from. */
        RoomKey pass = st.cur_key;
        pass.visit = st.visit;
        if (st.in_room && st.settled && !st.wait_door) keep_part(st.stretch, pass, st.room_igt, std::move(st.rec));
        gather_runs();
    }
    st.visit_counts.clear();
    st.history.clear();
    st.prev_stage = 0xFF;
    st.prev_room = 0xFF;
    st.cur_stage = 0xFF;
    st.cur_room = 0xFF;
    st.in_room = false;
    st.run_lrt_ms = 0.0;
    st.room_entry_lrt_ms = 0.0;
    st.room_lrt_ms = 0.0;
    st.smooth_ms = 0.0;
    st.base_ms = 0.0;
    st.ahead.clear();
    st.wait_door = false;
    st.settled = false;
    st.started = false;
    st.loading = false;
    st.away = false;
    st.rank_ms = -1.0;
    st.stretch = {};
    st.best_ghost = {};
    st.last_ghost = {};
    st.two_ghosts = false;
    st.rec = {};
    st.rec_cum.clear();
    forget_route(st);
}

/* Something changed in the middle of a room: count again from the next door. */
inline void wait_next_door(State& st) {
    reset_run_session(st);
    st.wait_door = true;
    st.loads_seen = g_cv_saves_loaded.load();
    st.rerec = false;
    st.last_igt_frames = 0;
}

static bool can_rerecord(const State& st) {
    if (!st.in_room || st.away || st.wait_door || !st.settled) return false;
    return st.practice_mode ? st.best_ghost.valid() || st.last_ghost.valid() : !st.stretch.ref.empty() || !st.stretch.last.empty();
}

inline HudSnapshot get_hud_snapshot() {
    const State& st = state();
    HudSnapshot h{};
    h.active = st.enabled && !st.hidden && st.in_room && !st.away && (st.settled || st.wait_door);
    h.show_best = st.show_best;
    h.two_ghosts = st.two_ghosts;
    h.practice_mode = st.practice_mode;
    h.key = st.cur_key;
    h.key.visit = st.practice_mode ? 0 : st.visit;
    h.lrt_ms = (float)(st.practice_mode ? st.room_lrt_ms : st.run_lrt_ms + st.base_ms);
    h.wait_door = st.wait_door;
    h.rerec = rerecording(st);
    h.rerec_next = !h.rerec && rerec_armed(st);
    h.can_rerec = can_rerecord(st);
    const RoomGhost& ref = shown_ghost(st);
    h.has_ref = ref.valid();
    h.ref_best = &ref == &st.best_ghost;
    h.ref_ms = h.has_ref ? ref.duration_ms + (st.practice_mode ? 0.0f : ref.entry_run_lrt_ms + (float)st.base_ms) : 0.0f;
    h.ref_room_ms = h.has_ref ? ref.duration_ms : 0.0f;
    h.on_route = h.has_ref && st.live.valid;
    h.has_delta = h.on_route && st.compare;
    h.delta_ms = st.live.delta_ms;
    h.player_part = st.player_part;
    h.ghost_part = st.ghost_part;
    h.recent = &st.history;
    h.ahead = &st.ahead;
    return h;
}

inline void poll_env_config(State& st, double t_now) {
    if (st.initialized && (t_now - st.last_env_poll_ms) < 250.0) return;
    st.last_env_poll_ms = t_now;
    st.initialized = true;

    if (const char* e = std::getenv("CV_GHOST")) {
        const int v = (e[0] == '1') ? 1 : 0;
        if (v != st.env_ghost_last) {
            st.env_ghost_last = v;
            if (st.enabled != (v != 0)) {   /* the launcher also echoes the game's own key: nothing to do then */
                st.enabled = (v != 0);
                st.hidden = false;
                wait_next_door(st);
            }
        }
    }
    if (const char* kt = std::getenv("CV_GHOST_KEY_TOGGLE")) {
        if (*kt) st.key_toggle = std::clamp(std::atoi(kt), 0, 255);
    }
    if (const char* cg = std::getenv("CV_GHOST_CLEAR_GEN")) {
        const int gen = std::atoi(cg);
        if (gen > st.env_clear_gen) {
            st.env_clear_gen = gen;
            st.best_ghost = {};
            st.last_ghost = {};
            st.stretch = {};
            wait_next_door(st);
        }
    }
    if (!st.enabled) return;
    if (const char* pm = std::getenv("CV_GHOST_PRACTICE")) {
        const bool p = (pm[0] == '1');
        if (p != st.practice_mode) {
            st.practice_mode = p;
            wait_next_door(st);
        }
    }
    if (const char* sp = std::getenv("CV_GHOST_PANEL")) {
        st.show_panel = (sp[0] != '0');
    }
    if (const char* cr = std::getenv("CV_GHOST_CORNER")) {
        const int c = std::atoi(cr);
        if (c >= 0 && c <= 3) st.panel_corner = c;
    }
    if (const char* pr = std::getenv("CV_GHOST_ROWS")) {
        const int r = std::atoi(pr);
        if (r >= 0 && r <= 10) st.panel_rows = r;
    }
    if (const char* fg = std::getenv("CV_GHOST_FIGURE")) {
        const int v = std::atoi(fg);
        if (v >= 0 && v < FIG_COUNT) st.figure = v;
    }
    if (const char* tr = std::getenv("CV_GHOST_TRAIL")) {
        const int v = std::atoi(tr);
        if (v >= 0 && v < TRAIL_COUNT) st.trail = v;
    }
    if (const char* op = std::getenv("CV_GHOST_OPACITY")) {
        if (*op) st.opacity = (float)std::clamp(std::atoi(op), 10, 100) / 100.0f;
    }
    if (const char* km = std::getenv("CV_GHOST_KEY_MODE")) {
        if (*km) st.key_best_last = std::clamp(std::atoi(km), 0, 255);
    }
    if (const char* kr = std::getenv("CV_GHOST_KEY_REREC")) {
        if (*kr) st.key_rerec = std::clamp(std::atoi(kr), 0, 255);
    }
    if (const char* kp = std::getenv("CV_GHOST_KEY_POWER")) {
        if (*kp) st.key_power = std::clamp(std::atoi(kp), 0, 255);
    }
}

/* F11: the old recording is only replaced when this pass reaches the door, so a
 * key pressed by mistake costs nothing (press it again). */
inline void toggle_rerecord(State& st) {
    if (!can_rerecord(st)) return;
    st.rerec = !rerecording(st) && !rerec_armed(st);
    st.rerec_key = st.practice_mode ? st.cur_key : st.stretch.start;
    if (!st.rerec && st.stretch.replaces) { st.stretch.replaces = false; write_now(st.stretch); }
    say(st.rerec ? (st.practice_mode ? cv_ghost_i18n::HUD_RERECORDING : st.stretch.now.empty() ? cv_ghost_i18n::HUD_RERECORDING_ALL : cv_ghost_i18n::HUD_RERECORD_NEXT) : cv_ghost_i18n::HUD_REREC_OFF);
}

inline void tick_and_draw(uint32_t width, uint32_t height, std::vector<rsx_ui_quad>& out) {
    State& st = state();
    st.tag_on = false;
    const double t_now = now_ms();
    poll_env_config(st, t_now);

    /* Keys count only while the game itself is in front: not while one is being chosen
     * in the launcher or typed in another window. */
    const HWND gw = (HWND)rsx_d3d12_window();
    const bool in_front = !gw || GetForegroundWindow() == gw;
    auto pressed = [in_front](int vk, bool& prev) {
        const bool down = in_front && vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        const bool now = down && !prev;
        prev = down;
        return now;
    };
    auto notice = [&st](cv_ghost_i18n::Id id, bool how_back) {
        wchar_t msg[160], back[80] = L"";
        if (how_back && st.key_power > 0) std::swprintf(back, 80, L"\x01%ls\x02%ls", cv_key_cap_label(st.key_power).c_str(), words(cv_ghost_i18n::HUD_KEY_ENABLE));
        std::swprintf(msg, 160, L"Ghost  \u00B7  %ls%ls", words(id), back);
        perf_overlay_toast(msg, how_back ? 0 : 1);
    };

    /* Really on and off: what was recorded stays, and it starts again with a save or a door. */
    if (pressed(st.key_power, st.k_power_prev)) {
        st.enabled = !st.enabled;
        st.hidden = false;
        wait_next_door(st);
        g_cv_ghost_switched = st.enabled ? 1 : 0;
        notice(st.enabled ? cv_ghost_i18n::HUD_TURNED_ON : cv_ghost_i18n::HUD_TURNED_OFF, !st.enabled);
    }
    /* Only hides and shows: the run being recorded is never lost. */
    if (pressed(st.key_toggle, st.k_toggle_prev)) {
        if (st.enabled) {
            st.hidden = !st.hidden;
            notice(st.hidden ? cv_ghost_i18n::HUD_HIDDEN : cv_ghost_i18n::HUD_SHOWN, false);
        } else if (st.key_power > 0) notice(cv_ghost_i18n::HUD_TURNED_OFF, true);
    }

    if (!st.enabled) return;

    /* Record this room again (default F11, remappable). */
    if (pressed(st.key_rerec, st.k_rerec_prev) && !st.hidden) toggle_rerecord(st);

    /* Best time or last pass. */
    if (pressed(st.key_best_last, st.k_bl_prev) && !st.hidden) {
        /* With nothing to switch to, say why instead of pretending. */
        if (st.two_ghosts) {
            st.show_best = !st.show_best;
            say(st.show_best ? cv_ghost_i18n::HUD_VS_BEST : cv_ghost_i18n::HUD_VS_LAST);
        } else if (st.best_ghost.valid()) {
            say(st.last_ghost.valid() ? cv_ghost_i18n::HUD_LAST_IS_BEST : cv_ghost_i18n::HUD_LAST_NOT_HERE);
        } else if (st.last_ghost.valid()) say(cv_ghost_i18n::HUD_VS_LAST);
    }

    if (!vm_base) return;

    /* Check if player is actually in a live game (same signature as SRT: cv_srt_data.cpp).
     * Returning to Title Screen (F2 -> Yes), dying, or loading resets the run cleanly. */
    static constexpr uint32_t kLiveRdx[4] = { 0x3D650u, 0x3C4FCu, 0x3A4D0u, 0x3E814u };
    const uint8_t ch = vm_read8(CV_SRT_CHARACTER);
    const bool in_live_game = (ch < 4u) && (vm_read32(CV_SRT_RDX) == kLiveRdx[ch]) && (int32_t(vm_read32(CV_SRT_HEALTH)) > 0);
    /* The rank screen: the run is over. The last room has no door, so it ends where the player last had control. */
    if (vm_read8(CV_SRT_SCREEN) == 4u && st.in_room) {
        uint32_t who = 0;
        if (st.rank_ms < 0.0) st.rank_ms = t_now;
        if (t_now - st.rank_ms >= 500.0 && (!in_live_game || !gameplay_active(who))) {
            if (st.rec.samples.size() >= 8) {
                st.room_lrt_ms = st.rec.samples.back().t_ms;
                finish_and_save_room(st, 0xFE, 0xFE);
                st.rec = {};
            }
            reset_run_session(st);
        }
    } else st.rank_ms = -1.0;

    if (!in_live_game) {
        /* Out of play. The run waits: when Chris takes over from Claire the game's data may blink,
         * and it must go on as the same run. Dying ends it. */
        const bool dead = ch < 4u && vm_read32(CV_SRT_RDX) == kLiveRdx[ch];
        if (!st.away && st.in_room && st.settled && !st.loading) { st.away = true; st.away_ms = t_now; }
        else if (!st.away ? st.in_room || !st.history.empty() || st.run_lrt_ms > 0.0 : dead && t_now - st.away_ms > 1500.0) reset_run_session(st);
        if (!st.in_room) { st.last_igt_frames = 0; st.wait_door = false; }   /* whatever starts next starts from its beginning */
        if (!st.loading) { st.loading = true; st.idle_ms = t_now; }
        st.load_ms = t_now;
        st.load_actor = vm_read32(CV_SCENE_ACTOR);
        if (!st.in_room) st.loads_seen = g_cv_saves_loaded.load();
        st.last_wall_ms = t_now;
        return;
    }
    bool resumed = false;
    if (st.away) {
        /* Back: the same run if the game's own clock simply went on, a new start otherwise. */
        const uint32_t now_igt = vm_read32(CV_SRT_TIME);
        const double most = (t_now - st.away_ms) * 0.06 + 120.0;
        if (g_cv_saves_loaded.load() == st.loads_seen && now_igt >= st.last_igt_frames && now_igt - st.last_igt_frames <= most) {
            resumed = true;   /* what the clock counted meanwhile is added below */
            st.away = false;
            st.loading = false;
            st.last_wall_ms = t_now;
        } else {
            const double since = st.load_ms, idle = st.idle_ms;
            const uint32_t who = st.load_actor;
            reset_run_session(st);
            st.last_igt_frames = 0;
            st.wait_door = false;
            st.loading = true;
            st.load_ms = since; st.idle_ms = idle; st.load_actor = who;
            st.loads_seen = g_cv_saves_loaded.load();
        }
    }

    /* Detect New Game / Load Save (IGT went backwards) to reset Run visit counters. */
    const uint32_t igt = vm_read32(CV_SRT_TIME);
    const bool door_loading = (vm_read8(CV_SRT_DOOR_FLAG) & 1u) != 0;
    const unsigned loads = g_cv_saves_loaded.load();
    if (loads != st.loads_seen || (st.last_igt_frames > 180u && igt + 90u < st.last_igt_frames)) {
        const bool known = st.loading;   /* the clock jumps back a moment after the load was asked for */
        const double since = st.load_ms, idle = st.idle_ms;
        const uint32_t who = st.load_actor;
        reset_run_session(st);
        st.loading = true;
        const bool same = known && loads == st.loads_seen;
        st.load_ms = same ? since : t_now;
        st.idle_ms = same ? idle : -1.0;
        st.load_actor = same ? who : vm_read32(CV_SCENE_ACTOR);
        st.loads_seen = loads;
    }
    st.last_igt_frames = igt;

    /* The ticks since the last picture, however long it took. */
    const uint32_t lrt = cv_lrt::counter().value(igt);
    uint32_t moved = st.in_room && lrt > st.lrt_ticks ? lrt - st.lrt_ticks : 0u;
    if (moved > 1200u && !resumed) moved = 0u;   /* not time played: the clock was put somewhere else */
    const uint32_t before = st.lrt_ticks;
    st.lrt_ticks = lrt;
    auto played = [&st](uint32_t ticks) { st.room_lrt_ms += ticks / 0.06; st.run_lrt_ms += ticks / 0.06; };

    /* Detect room change as soon as door loading finishes (even if the room opens
     * directly into a cutscene, so cutscene-skip speed counts toward ghost position). */
    const uint8_t stage = vm_read8(CV_SRT_ROOM);
    const uint8_t room  = vm_read8(CV_SRT_ROOM + 1u);
    if (!door_loading && (!st.in_room || stage != st.cur_stage || room != st.cur_room)) {
        if (st.in_room && (stage != st.cur_stage || room != st.cur_room)) {
            /* Up to the door they were of the room left behind. */
            const uint32_t shut = cv_lrt::counter().at_door();
            const uint32_t old_room = shut > before ? std::min(shut - before, moved) : 0u;
            played(old_room);
            moved -= old_room;
            finish_and_save_room(st, stage, room);
            const bool waited = st.wait_door;
            st.wait_door = false;
            /* Only a room that was played has a door behind it; a save being loaded has none. */
            const bool door = st.settled || waited;
            st.prev_stage = door ? st.cur_stage : 0xFF;
            st.prev_room  = door ? st.cur_room  : 0xFF;
        }
        st.cur_stage = stage;
        st.cur_room  = room;
        st.in_room   = true;
        st.room_entry_lrt_ms = st.run_lrt_ms;
        st.room_igt = igt;
        st.room_lrt_ms = 0.0;
        st.last_wall_ms = t_now;
        st.smooth_ms = 0.0;
        st.last_sample_lrt_ms = -100.0;
        st.settled = false;
        st.started = false;
        st.best_ghost = {};
        st.last_ghost = {};

        RoomKey k{};
        k.stage = stage;
        k.room = room;
        k.variant = (uint8_t)(vm_read8(CV_SRT_ROOM + 2u) & 15u);
        k.prev_stage = st.prev_stage;
        k.prev_room  = st.prev_room;
        const uint32_t map_id = ((uint32_t)stage << 24) | ((uint32_t)room << 16) |
                                ((uint32_t)st.prev_stage << 8) | st.prev_room;
        if (!st.wait_door) st.visit = ++st.visit_counts[map_id];
        st.cur_key = k;
        st.rec = {};
        st.rec.key = k;
        st.rec.entry_run_lrt_ms = (float)st.room_entry_lrt_ms;
        st.rec.samples.reserve(512);
        st.rec_cum.clear();
        forget_route(st);
        /* A save has no door: its recordings wait for the player's position. */
        if (!st.wait_door && !(k.prev_stage == 0xFF && k.prev_room == 0xFF)) {
            settle_start(st, 0.0f, 0.0f, 0.0f);
        }
    }

    played(moved);
    /* The clock has 60 ticks a second and the picture may have more: in between, the wall clock carries the movement on, two ticks at most. */
    st.smooth_ms = std::clamp(st.smooth_ms + (t_now - st.last_wall_ms) - moved / 0.06, 0.0, door_loading || cv_focus_pause_active() ? st.smooth_ms : 34.0);
    st.last_wall_ms = t_now;

    uint32_t actor = 0;
    const bool active = gameplay_active(actor);
    if (st.loading) {
        /* The save is really in place once its player was built: another actor, the
         * empty position (0,0,0) it is born with, or the long dark of the load;
         * always coming out of a moment without control. */
        if (!active) { if (st.idle_ms < 0.0) st.idle_ms = t_now; return; }
        const bool born = read_f32(actor + 0x10u) == 0.0f && read_f32(actor + 0x18u) == 0.0f;
        const bool ready = (st.idle_ms >= 0.0 && (actor != st.load_actor || t_now - st.idle_ms >= 900.0)) || t_now - st.load_ms > 8000.0;
        st.idle_ms = -1.0;
        if (born) { st.load_actor = 0; return; }
        if (!ready) return;
        st.loading = false;
    }
    if (!active || !st.in_room || st.wait_door) return;

    const float px = read_f32(actor + 0x10u);
    const float py = read_f32(actor + 0x14u);
    const float pz = read_f32(actor + 0x18u);
    if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz)) return;

    if (!st.settled) {
        if (px == 0.0f && py == 0.0f && pz == 0.0f) return;   /* not placed yet */
        st.room_lrt_ms = st.run_lrt_ms = st.room_entry_lrt_ms = st.smooth_ms = 0.0;   /* the clock starts when the player has control, however long the load was */
        st.last_sample_lrt_ms = -100.0;
        settle_start(st, px, py, pz);
        std::fprintf(stderr, "[GHOST] start room=%02X/%02X at (%.0f, %.0f) %s rooms=%zu\n", (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                     px, pz, st.stretch.dir.c_str(), st.stretch.ref.size());
    }
    if (!st.started) { st.started = true; st.start_x = px; st.start_z = pz; }

    float yaw = 0.0f;
    const uint32_t root = vm_read32(actor + 0x340u);
    if (root && root > 0x10000u) {
        const float fx = read_f32(root + 0x20u);
        const float fz = read_f32(root + 0x28u);
        if (std::isfinite(fx) && std::isfinite(fz) && (fx*fx + fz*fz) > 0.01f) {
            yaw = std::atan2(fx, fz);
        }
    }

    const float elapsed_ms = (float)(st.room_lrt_ms + st.smooth_ms);

    /* Record at ~30 Hz (every 33 ms of LRT) into RAM, capturing real 18-joint skeleton pose. */
    if ((elapsed_ms - st.last_sample_lrt_ms) >= 33.0 && st.rec.samples.size() < 36000) {
        Sample smp{};
        smp.t_ms = elapsed_ms;
        smp.x = px; smp.y = py; smp.z = pz;
        smp.yaw = yaw;
        const uint32_t mdl = vm_read32(actor + 0x2D8u);
        const uint32_t pal = (mdl && mdl > 0x10000u) ? vm_read32(mdl + 0x14u) : 0u;
        const uint32_t cnt = (mdl && mdl > 0x10000u) ? vm_read32(mdl + 0x04u) : 0u;
        if (pal && pal > 0x10000u && cnt >= 22u && cnt <= 64u) {
            bool ok = true;
            for (int k = 0; k < kGhostJointCount; ++k) {
                const uint32_t base = pal + (uint32_t)kGhostBoneIdx[k] * 0x48u + 8u;
                const float bx = read_f32(base + 48u) - px;
                const float by = read_f32(base + 52u) - py;
                const float bz = read_f32(base + 56u) - pz;
                if (!std::isfinite(bx) || !std::isfinite(by) || !std::isfinite(bz) ||
                    std::fabs(bx) > 50.0f || std::fabs(by) > 50.0f || std::fabs(bz) > 50.0f) {
                    ok = false; break;
                }
                smp.j[k][0] = (int16_t)std::lround(bx * 100.0f);
                smp.j[k][1] = (int16_t)std::lround(by * 100.0f);
                smp.j[k][2] = (int16_t)std::lround(bz * 100.0f);
            }
            if (ok) smp.has_bones = 1u;
        }
        st.rec.samples.push_back(smp);
        st.last_sample_lrt_ms = elapsed_ms;
    }

    if (st.ahead_best != (st.show_best || !st.two_ghosts)) list_ahead(st);
    const RoomGhost& play = shown_ghost(st);
    /* Room by room (practice_mode), the ghost starts with you at 0.00s on room entry.
     * In the whole run, the ghost runs on GLOBAL run LRT (never waits at the door!):
     * if you lost 5s earlier, the ghost is already 5s ahead in this room;
     * if you gained 2s earlier, you enter first and the ghost emerges 2s behind you! */
    float ghost_t = elapsed_ms, ghost_d = 0.0f;
    if (play.valid()) {
        if (!st.practice_mode) ghost_t = (float)(st.run_lrt_ms + st.smooth_ms - (double)play.entry_run_lrt_ms);
        if (st.play_data != play.samples.data() || st.play_size != play.samples.size()) {
            forget_route(st);
            st.play_data = play.samples.data(); st.play_size = play.samples.size();
            build_route(play.samples, st.play_cum);
            const Sample& s0 = play.samples.front();
            for (const Sample& s : play.samples) {
                st.play_moves_ms = s.t_ms;
                if ((s.x - s0.x) * (s.x - s0.x) + (s.z - s0.z) * (s.z - s0.z) > 4.0f) break;
            }
        }
        track_delta(st.live, play.samples, st.play_cum, elapsed_ms, ghost_t, px, py, pz);
        /* While either stands where it started, the difference is only how long the other waited there. */
        if (!st.compare) {
            const float mx = px - st.start_x, mz = pz - st.start_z;
            const bool together = st.practice_mode || play.entry_run_lrt_ms <= 0.0f;   /* later rooms: they arrive apart */
            st.compare = !together || (mx * mx + mz * mz > 9.0f && (ghost_t < 0.0f || ghost_t >= st.play_moves_ms));
        }
        ghost_d = route_distance(play.samples, st.play_cum, ghost_t);
        const float total = st.play_cum.empty() ? 0.0f : st.play_cum.back();
        st.ghost_part = total > 0.1f ? ghost_d / total : 0.0f;
        st.player_part = total > 0.1f ? st.live.player_d / total : 0.0f;
    }

    CameraProj cam;
    if (st.hidden || !read_camera(width, height, cam)) return;

    if (play.valid()) {
        draw_route(out, cam, play.samples, st.play_cum, route_distance(play.samples, st.play_cum, ghost_t - kTailMs), ghost_d, st.live.player_d, st.trail, st.opacity, kTrail, true, width, height);
        if (ghost_t >= 0.0f && ghost_t <= play.duration_ms + 300.0f) {
            Sample gs{};
            float gspeed = 0.0f;
            if (sample_ghost_at(play, ghost_t, gs, gspeed)) {
                const bool classic = st.figure == FIG_CLASSIC || !gs.has_bones;
                if (classic) draw_ghost_figure(out, cam, gs, gspeed, ghost_t * 0.001f, st.opacity, width, height);
                else draw_ghost_body(out, cam, gs, st.figure, st.opacity, width, height);
                /* Over the head: the arrow (the classic figure has its own) and the time difference. */
                Vec3 head = { gs.x, gs.y + 15.0f, gs.z };
                if (gs.has_bones) head = { gs.x + gs.j[3][0] * 0.01f, gs.y + gs.j[3][1] * 0.01f, gs.z + gs.j[3][2] * 0.01f };
                float hx, hy, hd;
                const float bob = std::sin(ghost_t * 0.0045f) * 0.10f;
                if (project_pt3d(cam, { head.x, head.y + (classic ? 2.75f : 2.25f) + bob, head.z }, width, height, hx, hy, hd) &&
                    hd > 1.0f && hx > 0.0f && hx < (float)width && hy > -0.5f * (float)height && hy < (float)height) {
                    const float unit = (float)height / 1080.0f;
                    if (!classic) { draw_arrow(out, hx, hy, st.opacity, height); hy -= 10.0f * unit; }
                    st.tag_on = st.live.valid && st.compare; st.tag_x = hx; st.tag_y = hy - 9.0f * unit;
                }
            }
        }
    }
    if ((!play.valid() || rerecording(st)) && st.rec.samples.size() >= 2) {
        /* First time in this room, or recording it again: the green line behind the player. */
        st.rec.duration_ms = elapsed_ms + 200.0f;
        build_route(st.rec.samples, st.rec_cum);
        draw_route(out, cam, st.rec.samples, st.rec_cum, route_distance(st.rec.samples, st.rec_cum, elapsed_ms - kTailMs), st.rec_cum.back(), 0.0f, st.trail, st.opacity, kRecording, false, width, height);
    }
}

} // namespace cv_ghost

/* Live C hooks for launcher / settings integration (Stage 3). */
extern "C" {
inline void cv_ghost_set_enabled(int on) {
    auto& st = cv_ghost::state();
    st.initialized = true;
    st.enabled = (on != 0);
    st.hidden = false;
    cv_ghost::wait_next_door(st);
}
inline int  cv_ghost_get_enabled(void) { return cv_ghost::state().enabled ? 1 : 0; }
inline void cv_ghost_set_practice(int on) {
    auto& st = cv_ghost::state();
    st.practice_mode = (on != 0);
    cv_ghost::wait_next_door(st);
}
inline void cv_ghost_set_panel(int on, int corner) {
    auto& st = cv_ghost::state();
    st.show_panel = (on != 0);
    if (corner >= 0 && corner <= 3) st.panel_corner = corner;
}
inline void cv_ghost_clear_all(void) {
    auto& st = cv_ghost::state();
    cv_ghost::delete_all_ghost_files();
    st.best_ghost = {};
    st.last_ghost = {};
    st.stretch = {};
    cv_ghost::reset_run_session(st);
}
}
