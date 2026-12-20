#pragma once
/* Speedrun Ghost & Route Overlay (opt-in via CV_GHOST=1, launcher toggle, or live hotkey).
 * - Read-only on guest memory (player 18-joint skeleton + room + HD camera).
 * - Separates recordings by (stage, room, prev_stage, prev_room, visit) in Run mode,
 *   or (stage, room, prev_stage, prev_room) in Practice mode.
 * - Uses Load-Removed Time (LRT): pauses cleanly during inventory, menus, doors & pause.
 * - Compresses ghost files with zlib (~4-5 MB for a full 1h30 run).
 * - Zero impact on game logic, RNG, or performance when off. */

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
#include <algorithm>
#include <windows.h>
#include <zlib.h>

#include "cv_version.h"
#include "cv_scene_region.h"
#include "cv_srt.h"
#include "../../libs/video/rsx_ui_batch.h"
#include "../../libs/video/rsx_perf_overlay.h"

extern "C" {
    uint8_t  vm_read8(uint64_t addr);
    uint32_t vm_read32(uint64_t addr);
    extern uint8_t* vm_base;
}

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
    uint16_t visit = 0; /* 0 = Practice mode; 1..N = Run visit number */

    bool operator<(const RoomKey& o) const {
        if (stage != o.stage) return stage < o.stage;
        if (room != o.room) return room < o.room;
        if (prev_stage != o.prev_stage) return prev_stage < o.prev_stage;
        if (prev_room != o.prev_room) return prev_room < o.prev_room;
        return visit < o.visit;
    }
};

struct RoomGhost {
    RoomKey key{};
    float duration_ms = 0.0f;
    float entry_run_lrt_ms = 0.0f; /* global run LRT when ghost entered this room (Run mode) */
    std::vector<Sample> samples;
    bool valid() const { return samples.size() >= 2 && duration_ms > 100.0f; }
};

struct SplitHistoryEntry {
    RoomKey key{};
    float time_ms = 0.0f;
    float best_ms = 0.0f;
    float delta_ms = 0.0f;
    bool has_best = false;
    bool is_new_best = false;
};

struct HudSnapshot {
    bool active = false;
    bool show_best = true;
    bool practice_mode = false;
    RoomKey key{};
    float lrt_ms = 0.0f;
    float ref_ms = 0.0f;
    bool has_ref = false;
    std::vector<SplitHistoryEntry> recent;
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
static void save_ghost(const RoomGhost& g, bool is_best) {
    if (!g.valid()) return;
    char path[160];
    make_ghost_path(path, sizeof path, g.key, is_best);
    const size_t raw_bytes = g.samples.size() * sizeof(Sample);
    std::vector<uint8_t> comp;
    if (!zlib_compress_buf(reinterpret_cast<const uint8_t*>(g.samples.data()), raw_bytes, comp)) return;
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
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
    std::fwrite(comp.data(), 1, csz, f);
    std::fclose(f);
}

static bool load_ghost(const RoomKey& k, bool is_best, RoomGhost& out) {
    out = {};
    char path[160];
    make_ghost_path(path, sizeof path, k, is_best);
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

static void delete_ghost_files(const RoomKey& k) {
    char path[160];
    make_ghost_path(path, sizeof path, k, true);
    DeleteFileA(path);
    make_ghost_path(path, sizeof path, k, false);
    DeleteFileA(path);
}

static void delete_all_ghost_files() {
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA("ghosts\\*.cvghost", &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            char path[320];
            std::snprintf(path, sizeof path, "ghosts\\%s", fd.cFileName);
            DeleteFileA(path);
        }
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
                                const Sample& gs, float t_sec,
                                uint32_t width, uint32_t height) {
    Vec3 J[kGhostJointCount];
    for (int k = 0; k < kGhostJointCount; ++k) {
        J[k] = { gs.x + (float)gs.j[k][0] * 0.01f,
                 gs.y + (float)gs.j[k][1] * 0.01f,
                 gs.z + (float)gs.j[k][2] * 0.01f };
    }
    const float scale_px = std::max(1.5f, (float)height / 580.0f);
    const uint32_t col_bone = 0x2A78F4FFu; /* ultra-translucent inner skeleton (~26% effective) */
    const uint32_t col_chev = 0x388AF8FFu; /* subtle translucent arrow */
    const uint32_t col_fill = 0x1632D8FFu; /* ultra-misty ~9% hologram silhouette fill */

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
                              const Sample& gs, float speed, float t_sec,
                              uint32_t width, uint32_t height) {
    if (gs.has_bones) {
        draw_ghost_skeleton(out, cam, gs, t_sec, width, height);
        return;
    }
    const float c = std::cos(gs.yaw), s = std::sin(gs.yaw);
    auto local = [&](float lx, float ly, float lz) -> Vec3 {
        return { gs.x + lx * c + lz * s, gs.y + ly, gs.z - lx * s + lz * c };
    };
    const float scale_px = std::max(1.4f, (float)height / 600.0f);
    const uint32_t col_main = 0x3A48ECFFu;
    const uint32_t col_limb = 0x2E28D2F5u;
    const uint32_t col_chev = 0x568AF8FFu;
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

/* Draw GTA-style route line:
 * - Behind current time (last 2.5s): SOLID continuous trail that burns away smoothly
 *   from the tail like a lit fuse (exact sub-sample interpolation at the tail tip).
 * - Ahead of current time: STATIC dashed line fixed to world distance (never slides,
 *   never fades out ahead of the ghost). */
static void draw_route_line(std::vector<rsx_ui_quad>& out, const CameraProj& cam,
                            const RoomGhost& g, float cur_t_ms, uint32_t rgb,
                            bool recording_only, uint32_t width, uint32_t height) {
    if (!g.valid()) return;
    const float scale_px = std::max(1.5f, (float)height / 540.0f);
    const auto& s = g.samples;
    const float kFuseMs = 2500.0f; /* tail burns away 2.5s behind the ghost/player */
    const float tail_t = cur_t_ms - kFuseMs;

    const uint32_t col_solid = (0x5Cu << 24) | (rgb & 0x00FFFFFFu); /* translucent trail matching ghost */
    const uint32_t col_dash  = (0x44u << 24) | (rgb & 0x00FFFFFFu); /* subtle ahead dashes */

    float total_dist = 0.0f;
    for (size_t i = 1; i < s.size(); ++i) {
        const Sample& sa = s[i - 1];
        const Sample& sb = s[i];
        Vec3 pa = { sa.x, sa.y + 0.7f, sa.z };
        Vec3 pb = { sb.x, sb.y + 0.7f, sb.z };
        const float dx = pb.x - pa.x, dy = pb.y - pa.y, dz = pb.z - pa.z;
        const float d = std::sqrt(dx*dx + dy*dy + dz*dz);
        if (d < 0.05f || d > 40.0f) continue;

        const float dist_a = total_dist;
        total_dist += d;

        /* Already burned away behind the fuse tail. */
        if (sb.t_ms <= tail_t) continue;

        /* Clip start of segment cleanly at exact fuse tail time (smooth burning effect). */
        Vec3 a = pa;
        float ta = sa.t_ms;
        if (ta < tail_t && sb.t_ms > sa.t_ms) {
            const float f = (tail_t - ta) / (sb.t_ms - ta);
            a = { pa.x + dx * f, pa.y + dy * f, pa.z + dz * f };
            ta = tail_t;
        }

        if (recording_only) {
            /* Live recording: solid trail burning smoothly behind player. */
            if (ta >= cur_t_ms) break;
            push_line3d(out, cam, a, pb, scale_px * 1.15f, col_solid, width, height);
            continue;
        }

        /* Playback: solid trail behind ghost, static world-locked dashes ahead of ghost. */
        if (sb.t_ms <= cur_t_ms) {
            push_line3d(out, cam, a, pb, scale_px * 1.15f, col_solid, width, height);
        } else if (ta < cur_t_ms && sb.t_ms > ta) {
            /* Segment straddles the ghost's exact current time: split into solid + dash. */
            const float f = (cur_t_ms - ta) / (sb.t_ms - ta);
            Vec3 mid = { a.x + (pb.x - a.x) * f, a.y + (pb.y - a.y) * f, a.z + (pb.z - a.z) * f };
            push_line3d(out, cam, a, mid, scale_px * 1.15f, col_solid, width, height);
            if (std::fmod(dist_a + d * f, 9.0f) < 5.0f) {
                push_line3d(out, cam, mid, pb, scale_px * 0.95f, col_dash, width, height);
            }
        } else {
            /* Purely ahead of ghost: static world-locked dashed route (no sliding animation). */
            if (std::fmod(dist_a, 9.0f) < 5.0f) {
                push_line3d(out, cam, a, pb, scale_px * 0.95f, col_dash, width, height);
            }
        }
    }
}

struct State {
    bool initialized = false;
    bool enabled = false;
    bool show_best = true;      /* true = Best PB, false = Last run */
    bool practice_mode = false; /* false = Run mode (per-visit #1..#N), true = Practice mode (v0) */
    bool show_panel = true;     /* used in Stage 2 mini-panel */
    int  panel_corner = 3;      /* 0=TL, 1=TR, 2=BL, 3=BR */
    int  panel_rows = 4;        /* 0, 2, 4, 6, 8 recent rooms in panel */

    int key_toggle = VK_F3;
    int key_best_last = VK_F4;
    int key_rerec = VK_F11;     /* dedicated re-record current room key (also Shift + key_toggle) */
    bool k_toggle_prev = false;
    bool k_bl_prev = false;
    bool k_rerec_prev = false;
    int  env_ghost_last = -1;
    int  env_clear_gen = 0;
    double last_env_poll_ms = -1000.0;

    uint8_t cur_stage = 0xFF, cur_room = 0xFF;
    uint8_t prev_stage = 0xFF, prev_room = 0xFF;
    uint32_t last_igt_frames = 0;
    bool in_room = false;
    bool force_overwrite = false;

    /* Load-Removed Time (LRT) matching cv_srt_data.cpp (CV_SRT_TIME + CV_SRT_DOOR_FLAG):
     * counts during gameplay, cutscenes & inventory; pauses ONLY on door/room loads & pause. */
    double run_lrt_ms = 0.0;        /* cumulative LRT across the whole run */
    double room_entry_lrt_ms = 0.0; /* run_lrt_ms when player entered the current room */
    double room_lrt_ms = 0.0;       /* LRT elapsed inside the current room */
    double last_wall_ms = 0.0;
    bool   lrt_running = false;
    double last_sample_lrt_ms = -100.0;

    /* Visit counters per (stage, room, prev_stage, prev_room) in Run mode. */
    std::map<uint32_t, uint16_t> visit_counts;

    RoomKey cur_key{};
    RoomGhost rec;
    RoomGhost best_ghost;
    RoomGhost last_ghost;
    std::vector<SplitHistoryEntry> history;
};

static State& state() {
    static State s;
    return s;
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

static void finish_and_save_room(State& st) {
    if (!st.in_room || st.rec.samples.size() < 8) return;
    const float dur = (float)st.room_lrt_ms;
    if (dur < 450.0f) return;
    st.rec.duration_ms = dur;
    st.rec.entry_run_lrt_ms = (float)st.room_entry_lrt_ms;
    st.rec.key = st.cur_key;
    st.last_ghost = st.rec;
    save_ghost(st.last_ghost, false);

    const bool had_best = st.best_ghost.valid() && !st.force_overwrite;
    const float old_best = had_best ? st.best_ghost.duration_ms : 0.0f;
    const bool is_new_best = !had_best || dur < old_best;

    SplitHistoryEntry he{};
    he.key = st.cur_key;
    he.time_ms = dur;
    he.has_best = had_best;
    he.best_ms = is_new_best ? dur : old_best;
    he.delta_ms = had_best ? (dur - old_best) : 0.0f;
    he.is_new_best = is_new_best;
    st.history.push_back(he);
    if (st.history.size() > 12) st.history.erase(st.history.begin());

    wchar_t msg[144];
    if (is_new_best) {
        st.best_ghost = st.rec;
        save_ghost(st.best_ghost, true);
        if (had_best) {
            std::swprintf(msg, 144, L"Ghost RM-%02X%X0 #%u: %.2fs (BEST -%.2fs)",
                          (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                          (unsigned)st.cur_key.visit, dur / 1000.0f, (old_best - dur) / 1000.0f);
        } else {
            std::swprintf(msg, 144, L"Ghost RM-%02X%X0 #%u gravado: %.2fs",
                          (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                          (unsigned)st.cur_key.visit, dur / 1000.0f);
        }
        perf_overlay_toast(msg, 1);
    } else {
        std::swprintf(msg, 144, L"Ghost RM-%02X%X0 #%u: %.2fs (+%.2fs)",
                      (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                      (unsigned)st.cur_key.visit, dur / 1000.0f, (dur - old_best) / 1000.0f);
        perf_overlay_toast(msg, 0);
    }
    st.force_overwrite = false;
}

inline void reset_run_session(State& st) {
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
    st.lrt_running = false;
    st.force_overwrite = false;
    st.best_ghost = {};
    st.last_ghost = {};
    st.rec = {};
}

inline HudSnapshot get_hud_snapshot() {
    const State& st = state();
    HudSnapshot h{};
    h.active = st.enabled && st.in_room;
    h.show_best = st.show_best;
    h.practice_mode = st.practice_mode;
    h.key = st.cur_key;
    h.lrt_ms = (float)st.room_lrt_ms;
    const RoomGhost& ref = (st.show_best && st.best_ghost.valid())
        ? st.best_ghost
        : (st.last_ghost.valid() ? st.last_ghost : st.best_ghost);
    h.has_ref = ref.valid();
    h.ref_ms = h.has_ref ? ref.duration_ms : 0.0f;
    h.recent = st.history;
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
            st.enabled = (v != 0);
            reset_run_session(st);
            st.cur_stage = 0xFF; st.cur_room = 0xFF;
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
            reset_run_session(st);
            st.cur_stage = 0xFF; st.cur_room = 0xFF;
        }
    }
    if (!st.enabled) return;
    if (const char* pm = std::getenv("CV_GHOST_PRACTICE")) {
        const bool p = (pm[0] == '1');
        if (p != st.practice_mode) {
            st.practice_mode = p;
            reset_run_session(st);
            st.cur_stage = 0xFF; st.cur_room = 0xFF;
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
    if (const char* km = std::getenv("CV_GHOST_KEY_MODE")) {
        if (*km) st.key_best_last = std::clamp(std::atoi(km), 0, 255);
    }
    if (const char* kr = std::getenv("CV_GHOST_KEY_REREC")) {
        if (*kr) st.key_rerec = std::clamp(std::atoi(kr), 0, 255);
    }
}

inline void trigger_rerecord_room(State& st) {
    if (!st.enabled || !st.in_room) return;
    delete_ghost_files(st.cur_key);
    st.best_ghost = {};
    st.last_ghost = {};
    st.force_overwrite = true;
    wchar_t msg[128];
    std::swprintf(msg, 128, L"Ghost RM-%02X%X0 #%u apagado (regravando)",
                  (unsigned)st.cur_key.stage, (unsigned)st.cur_key.room,
                  (unsigned)st.cur_key.visit);
    perf_overlay_toast(msg, 1);
}

inline void tick_and_draw(uint32_t width, uint32_t height, std::vector<rsx_ui_quad>& out) {
    State& st = state();
    const double t_now = now_ms();
    poll_env_config(st, t_now);

    /* Toggle Ghost on/off (even when disabled, so the player can activate in-game). */
    const bool kt = (st.key_toggle > 0) && ((GetAsyncKeyState(st.key_toggle) & 0x8000) != 0);
    if (kt && !st.k_toggle_prev) {
        st.enabled = !st.enabled;
        reset_run_session(st);
        st.cur_stage = 0xFF;
        st.cur_room = 0xFF;
        perf_overlay_toast(st.enabled ? L"Speedrun Ghost ON" : L"Speedrun Ghost OFF", st.enabled ? 1 : 0);
    }
    st.k_toggle_prev = kt;

    if (!st.enabled) return;

    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    /* Dedicated re-record current room hotkey (default F11, remappable). */
    const bool kr = (st.key_rerec > 0) && ((GetAsyncKeyState(st.key_rerec) & 0x8000) != 0);
    if (kr && !st.k_rerec_prev) {
        trigger_rerecord_room(st);
    }
    st.k_rerec_prev = kr;

    /* Switch Best/Last or Run/Practice mode (Shift + mode key). */
    const bool kbl = (st.key_best_last > 0) && ((GetAsyncKeyState(st.key_best_last) & 0x8000) != 0);
    if (kbl && !st.k_bl_prev) {
        if (shift) {
            st.practice_mode = !st.practice_mode;
            reset_run_session(st);
            st.cur_stage = 0xFF;
            st.cur_room = 0xFF;
            perf_overlay_toast(st.practice_mode ? L"Ghost: Modo Treino (por porta)" : L"Ghost: Modo Run (por visita #1..#N)", 1);
        } else {
            st.show_best = !st.show_best;
            perf_overlay_toast(st.show_best ? L"Ghost: Melhor tempo (Best)" : L"Ghost: Ultima passagem (Last)", 1);
        }
    }
    st.k_bl_prev = kbl;

    if (!vm_base) return;

    /* Check if player is actually in a live game (same signature as SRT: cv_srt_data.cpp).
     * Returning to Title Screen (F2 -> Yes), dying, or loading resets the run cleanly. */
    static constexpr uint32_t kLiveRdx[4] = { 0x3D650u, 0x3C4FCu, 0x3A4D0u, 0x3E814u };
    const uint8_t ch = vm_read8(CV_SRT_CHARACTER);
    const bool in_live_game = (ch < 4u) && (vm_read32(CV_SRT_RDX) == kLiveRdx[ch]) && (int32_t(vm_read32(CV_SRT_HEALTH)) > 0);
    if (!in_live_game) {
        if (st.in_room || !st.history.empty() || st.run_lrt_ms > 0.0) {
            reset_run_session(st);
            st.last_igt_frames = 0;
        }
        st.last_wall_ms = t_now;
        return;
    }

    /* Detect New Game / Load Save (IGT went backwards) to reset Run visit counters. */
    const uint32_t igt = vm_read32(CV_SRT_TIME);
    const bool door_loading = (vm_read8(CV_SRT_DOOR_FLAG) & 1u) != 0;
    const bool igt_advancing = (igt != st.last_igt_frames);
    if (st.last_igt_frames > 180u && igt + 90u < st.last_igt_frames) {
        reset_run_session(st);
    }
    st.last_igt_frames = igt;

    /* Detect room change as soon as door loading finishes (even if the room opens
     * directly into a cutscene, so cutscene-skip speed counts toward ghost position). */
    const uint8_t stage = vm_read8(CV_SRT_ROOM);
    const uint8_t room  = vm_read8(CV_SRT_ROOM + 1u);
    if (!door_loading && (!st.in_room || stage != st.cur_stage || room != st.cur_room)) {
        if (st.in_room && (stage != st.cur_stage || room != st.cur_room)) {
            finish_and_save_room(st);
            st.prev_stage = st.cur_stage;
            st.prev_room  = st.cur_room;
        }
        st.cur_stage = stage;
        st.cur_room  = room;
        st.in_room   = true;
        st.room_entry_lrt_ms = st.run_lrt_ms;
        st.room_lrt_ms = 0.0;
        st.last_wall_ms = t_now;
        st.lrt_running = true;
        st.last_sample_lrt_ms = -100.0;
        st.force_overwrite = false;

        RoomKey k{};
        k.stage = stage;
        k.room = room;
        k.prev_stage = st.prev_stage;
        k.prev_room  = st.prev_room;
        if (st.practice_mode) {
            k.visit = 0;
        } else {
            const uint32_t map_id = ((uint32_t)stage << 24) | ((uint32_t)room << 16) |
                                    ((uint32_t)st.prev_stage << 8) | st.prev_room;
            k.visit = ++st.visit_counts[map_id];
        }
        st.cur_key = k;
        st.rec = {};
        st.rec.key = k;
        st.rec.entry_run_lrt_ms = (float)st.room_entry_lrt_ms;
        st.rec.samples.reserve(512);
        load_ghost(k, true, st.best_ghost);
        load_ghost(k, false, st.last_ghost);
    }

    /* Advance room & global run LRT matching official SRT LRT: counts during gameplay,
     * cutscenes & inventory; pauses ONLY on door/room loading (CV_SRT_DOOR_FLAG & 1) or pause. */
    if (st.in_room && !door_loading && (igt_advancing || st.lrt_running)) {
        if (st.lrt_running) {
            const double dt = t_now - st.last_wall_ms;
            if (dt > 0.0 && dt < 100.0) {
                st.room_lrt_ms += dt;
                st.run_lrt_ms  += dt;
            }
        }
        st.lrt_running = true;
    } else {
        st.lrt_running = false;
    }
    st.last_wall_ms = t_now;

    uint32_t actor = 0;
    const bool active = gameplay_active(actor);
    if (!active || !st.in_room) return;

    const float px = read_f32(actor + 0x10u);
    const float py = read_f32(actor + 0x14u);
    const float pz = read_f32(actor + 0x18u);
    if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz)) return;

    float yaw = 0.0f;
    const uint32_t root = vm_read32(actor + 0x340u);
    if (root && root > 0x10000u) {
        const float fx = read_f32(root + 0x20u);
        const float fz = read_f32(root + 0x28u);
        if (std::isfinite(fx) && std::isfinite(fz) && (fx*fx + fz*fz) > 0.01f) {
            yaw = std::atan2(fx, fz);
        }
    }

    const float elapsed_ms = (float)st.room_lrt_ms;

    /* Record at ~30 Hz (every 33 ms of LRT) into RAM, capturing real 18-joint skeleton pose. */
    if ((st.room_lrt_ms - st.last_sample_lrt_ms) >= 33.0 && st.rec.samples.size() < 36000) {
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
        st.last_sample_lrt_ms = st.room_lrt_ms;
    }

    CameraProj cam;
    if (!read_camera(width, height, cam)) return;

    const RoomGhost& play = (st.show_best && st.best_ghost.valid())
        ? st.best_ghost
        : (st.last_ghost.valid() ? st.last_ghost : st.best_ghost);
    if (play.valid()) {
        /* In Practice mode, ghost starts with you at 0.00s on room entry.
         * In Full Run mode, ghost runs on GLOBAL run LRT (never waits at the door!):
         * if you lost 5s earlier, the ghost is already 5s ahead in this room;
         * if you gained 2s earlier, you enter first and the ghost emerges 2s behind you! */
        const float ghost_t = st.practice_mode
            ? elapsed_ms
            : (float)(st.run_lrt_ms - (double)play.entry_run_lrt_ms);
        draw_route_line(out, cam, play, ghost_t, 0x38E8FFu, false, width, height);
        if (ghost_t >= 0.0f && ghost_t <= play.duration_ms + 300.0f) {
            Sample gs{};
            float gspeed = 0.0f;
            if (sample_ghost_at(play, ghost_t, gs, gspeed)) {
                draw_ghost_figure(out, cam, gs, gspeed, ghost_t * 0.001f, width, height);
            }
        }
    } else if (st.rec.samples.size() >= 2) {
        st.rec.duration_ms = elapsed_ms + 200.0f;
        draw_route_line(out, cam, st.rec, elapsed_ms, 0x38FF88u, true, width, height);
    }
}

} // namespace cv_ghost

/* Live C hooks for launcher / settings integration (Stage 3). */
extern "C" {
inline void cv_ghost_set_enabled(int on) {
    auto& st = cv_ghost::state();
    st.initialized = true;
    st.enabled = (on != 0);
    cv_ghost::reset_run_session(st);
    st.cur_stage = 0xFF; st.cur_room = 0xFF;
}
inline int  cv_ghost_get_enabled(void) { return cv_ghost::state().enabled ? 1 : 0; }
inline void cv_ghost_set_practice(int on) {
    auto& st = cv_ghost::state();
    st.practice_mode = (on != 0);
    cv_ghost::reset_run_session(st);
    st.cur_stage = 0xFF; st.cur_room = 0xFF;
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
    cv_ghost::reset_run_session(st);
}
}
