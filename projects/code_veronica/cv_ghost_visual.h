#pragma once
/* Speedrun Ghost: the drawings of the ghost, of its path on the floor and the
 * live time difference. Included by cv_ghost.h, inside its include guard, after
 * the projection helpers it uses. Everything is flat translucent rectangles
 * (rsx_ui_quad): no 3D model, no texture, nothing from the game. */

namespace cv_ghost {

enum Figure { FIG_LINES = 0, FIG_HOLOGRAM = 1, FIG_CLASSIC = 2, FIG_COUNT = 3 };
enum Trail  { TRAIL_THIN = 0, TRAIL_BAND = 1, TRAIL_STEPS = 2, TRAIL_COUNT = 3 };

static constexpr uint32_t kCyan  = 0x28D6FFu;
static constexpr uint32_t kLight = 0xAAF6FFu;
static constexpr uint32_t kTrail = 0x38E2FFu;
static constexpr uint32_t kRecording = 0x38FF88u;   /* green: the room has no ghost yet, this run is being recorded */

static inline uint32_t with_alpha(uint32_t rgb, float a) {
    const int v = (int)std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f);
    return ((uint32_t)v << 24) | (rgb & 0xFFFFFFu);
}
static inline void push_rect(std::vector<rsx_ui_quad>& out, float x, float y, float w, float h, uint32_t argb) {
    if (out.size() < 48000 && w > 0.0f && h > 0.0f && (argb >> 24)) out.push_back({x, y, w, h, argb, 0});
}

/* A straight line as runs that touch and never overlap: one rectangle per
 * pixel of its shorter side, so a translucent line keeps one even tone. */
static void push_run(std::vector<rsx_ui_quad>& out, float x0, float y0, float x1, float y1,
                     float t, uint32_t argb, float fw, float fh) {
    if (!(argb >> 24) || !clip_line_2d(x0, y0, x1, y1, -t, -t, fw + t, fh + t)) return;
    const float dx = x1 - x0, dy = y1 - y0, ax = std::fabs(dx), ay = std::fabs(dy);
    if (ax + ay < 0.5f) return;
    const float thick = t * std::sqrt(dx * dx + dy * dy) / std::max(ax, ay);
    const int n = std::max(1, (int)std::ceil(std::min(ax, ay) / std::max(1.0f, t * 0.6f)));
    for (int i = 0; i < n; ++i) {
        const float a = (float)i / (float)n, b = (float)(i + 1) / (float)n, m = (a + b) * 0.5f;
        if (ax >= ay) {
            const float l = x0 + dx * a, r = x0 + dx * b;
            push_rect(out, std::min(l, r), y0 + dy * m - thick * 0.5f, std::fabs(r - l), thick, argb);
        } else {
            const float u = y0 + dy * a, d = y0 + dy * b;
            push_rect(out, x0 + dx * m - thick * 0.5f, std::min(u, d), thick, std::fabs(d - u), argb);
        }
    }
}

/* ---- The ghost: 16 rounded body parts around the recorded joints ---------- */

struct Pt2 { float x, y; };

static constexpr int kParts = 16;
struct BodyPart {
    Pt2 hull[80];
    int n = 0;
    bool limb = false;
};

static int convex_hull(Pt2* p, int n, Pt2* h) {   /* monotone chain; sorts p */
    std::sort(p, p + n, [](const Pt2& a, const Pt2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    auto cross = [](const Pt2& o, const Pt2& a, const Pt2& b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    int k = 0;
    for (int i = 0; i < n; ++i) { while (k > 1 && cross(h[k-2], h[k-1], p[i]) <= 0.0f) --k; h[k++] = p[i]; }
    for (int i = n - 2, lo = k + 1; i >= 0; --i) { while (k >= lo && cross(h[k-2], h[k-1], p[i]) <= 0.0f) --k; h[k++] = p[i]; }
    return k > 1 ? k - 1 : k;
}

struct Ball { Vec3 c; float r; };

static inline Vec3 v_add(Vec3 a, Vec3 b, float s = 1.0f) { return { a.x + b.x * s, a.y + b.y * s, a.z + b.z * s }; }
static inline Vec3 v_mix(Vec3 a, Vec3 b, float t) { return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t }; }
static inline Vec3 v_dir(Vec3 a, Vec3 b) {
    Vec3 d = { b.x - a.x, b.y - a.y, b.z - a.z };
    const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return l > 1e-4f ? Vec3{ d.x / l, d.y / l, d.z / l } : Vec3{ 0, 0, 0 };
}

static void add_part(BodyPart* parts, int& count, const CameraProj& cam, std::initializer_list<Ball> balls,
                     bool limb, uint32_t width, uint32_t height) {
    static constexpr int kSides = 10;
    Pt2 pts[7 * kSides];
    static const auto ring = [] {
        std::array<Pt2, kSides> r{};
        for (int i = 0; i < kSides; ++i) { const float a = 6.2831853f * (float)i / kSides; r[i] = { std::cos(a), std::sin(a) }; }
        return r;
    }();
    int n = 0;
    for (const Ball& b : balls) {
        float x, y, d;
        if (!project_pt3d(cam, b.c, width, height, x, y, d) || d < 1.0f) return;   /* behind or on the camera: no part */
        const float r = b.r / d * (float)height * 0.5f * cam.fy;
        for (int i = 0; i < kSides; ++i) pts[n++] = { x + ring[i].x * r, y + ring[i].y * r };
    }
    if (count >= kParts) return;
    BodyPart& p = parts[count];
    p.n = convex_hull(pts, n, p.hull);
    p.limb = limb;
    if (p.n >= 3) ++count;
}

struct Span { float a, b; };

/* One silhouette for the whole body: each row joins the parts it crosses, so
 * nothing gets darker where an arm passes in front of the chest. */
static void draw_body(std::vector<rsx_ui_quad>& out, const BodyPart* parts, int count,
                      int style, float op, uint32_t width, uint32_t height) {
    static constexpr int kRows = 400;
    float top = 1e9f, bottom = -1e9f, left = 1e9f, right = -1e9f;
    for (int p = 0; p < count; ++p) for (int i = 0; i < parts[p].n; ++i) {
        top = std::min(top, parts[p].hull[i].y); bottom = std::max(bottom, parts[p].hull[i].y);
        left = std::min(left, parts[p].hull[i].x); right = std::max(right, parts[p].hull[i].x);
    }
    const float fw = (float)width, fh = (float)height, unit = fh / 1080.0f;
    if (count == 0 || right < 0.0f || left > fw || bottom < 0.0f || top > fh || bottom - top < 3.0f) return;
    const float body_h = bottom - top;
    const float vis0 = std::max(0.0f, top), vis1 = std::min(fh, bottom);
    /* Rows of 2 pixels at 1080p; higher when the ghost fills the screen. */
    const float step = std::max({1.0f, std::floor(2.0f * unit + 0.01f), std::ceil((vis1 - vis0) / 380.0f)});
    const int k0 = (int)std::floor(vis0 / step), k1 = std::min(k0 + kRows, (int)std::ceil(vis1 / step));
    static thread_local Span spans[kParts][kRows];
    for (int p = 0; p < count; ++p) {
        for (int k = 0; k < k1 - k0; ++k) spans[p][k] = { 1e9f, -1e9f };
        for (int i = 0; i < parts[p].n; ++i) {
            Pt2 a = parts[p].hull[i], b = parts[p].hull[(i + 1) % parts[p].n];
            if (a.y > b.y) std::swap(a, b);
            if (b.y - a.y < 1e-4f) continue;
            const float slope = (b.x - a.x) / (b.y - a.y);
            const int r0 = std::max(k0, (int)std::ceil(a.y / step - 0.5f)), r1 = std::min(k1 - 1, (int)std::floor(b.y / step - 0.5f));
            for (int r = r0; r <= r1; ++r) {
                const float x = a.x + slope * (((float)r + 0.5f) * step - a.y);
                Span& s = spans[p][r - k0];
                s.a = std::min(s.a, x); s.b = std::max(s.b, x);
            }
        }
    }
    const float edge = std::max(1.0f, 2.0f * unit), halo = 3.0f * unit;
    const int period = std::max(3, (int)std::lround(6.0f * unit / step)), thick = std::max(1, period / 3);
    Span prev[kParts]; int prev_n = 0;
    for (int k = k0; k < k1; ++k) {
        Span row[kParts], u[kParts]; int n = 0, m = 0;
        for (int p = 0; p < count; ++p) if (spans[p][k - k0].b > spans[p][k - k0].a) row[n++] = spans[p][k - k0];
        std::sort(row, row + n, [](const Span& a, const Span& b) { return a.a < b.a; });
        for (int i = 0; i < n; ++i) {
            if (m && row[i].a <= u[m-1].b + 1.0f) u[m-1].b = std::max(u[m-1].b, row[i].b);
            else u[m++] = row[i];
        }
        const float y = (float)k * step;
        const float f = std::clamp((y - top) / body_h, 0.0f, 1.0f);
        const float fade = (style == FIG_HOLOGRAM && f > 0.72f) ? 1.0f - 0.75f * (f - 0.72f) / 0.28f : 1.0f;
        const float fill = style == FIG_HOLOGRAM ? 0.23f * fade : (((k % period) < thick) ? 0.34f : 0.07f);
        const float line = style == FIG_HOLOGRAM ? 0.80f * fade : 0.85f;
        for (int i = 0; i < m; ++i) {
            if (u[i].b < 0.0f || u[i].a > fw) continue;
            /* The outline also covers the sideways jump from the row above, so shoulders have no gaps. */
            float pa = u[i].a, pb = u[i].b, near_a = 5.0f * step, near_b = 5.0f * step;
            for (int j = 0; j < prev_n; ++j) {
                if (std::fabs(prev[j].a - u[i].a) < near_a) { near_a = std::fabs(prev[j].a - u[i].a); pa = prev[j].a; }
                if (std::fabs(prev[j].b - u[i].b) < near_b) { near_b = std::fabs(prev[j].b - u[i].b); pb = prev[j].b; }
            }
            const float la = std::min(pa, u[i].a), lb = std::max(pa, u[i].a), ra = std::min(pb, u[i].b), rb = std::max(pb, u[i].b);
            const float l0 = la - edge * 0.5f, l1 = std::max(lb, l0) + edge * 0.5f;
            const float r1 = rb + edge * 0.5f, r0 = std::max(l1, ra - edge * 0.5f);
            push_rect(out, l1, y, r0 - l1, step, with_alpha(kCyan, fill * op));
            push_rect(out, l0, y, l1 - l0, step, with_alpha(kLight, line * op));
            push_rect(out, r0, y, r1 - r0, step, with_alpha(kLight, line * op));
            if (style == FIG_HOLOGRAM) {
                push_rect(out, l0 - halo, y, halo, step, with_alpha(kCyan, 0.20f * fade * op));
                push_rect(out, r1, y, halo, step, with_alpha(kCyan, 0.20f * fade * op));
            }
        }
        if (style == FIG_HOLOGRAM) {   /* arms and legs also show where they cross the body */
            for (int p = 0; p < count; ++p) {
                if (!parts[p].limb) continue;
                const Span& s = spans[p][k - k0];
                if (s.b <= s.a) continue;
                for (const float x : { s.a, s.b }) {
                    bool inside = false, covered = false;
                    for (int i = 0; i < m; ++i) inside |= x > u[i].a + 3.0f * unit && x < u[i].b - 3.0f * unit;
                    for (int q = 0; q < count && inside; ++q)
                        if (q != p && parts[q].limb && x > spans[q][k - k0].a + 1.0f && x < spans[q][k - k0].b - 1.0f) covered = true;
                    if (inside && !covered) push_rect(out, x - 0.5f * unit, y, std::max(1.0f, unit), step, with_alpha(kLight, 0.34f * fade * op));
                }
            }
        }
        prev_n = m; for (int i = 0; i < m; ++i) prev[i] = u[i];
    }
}

static void draw_ghost_body(std::vector<rsx_ui_quad>& out, const CameraProj& cam, const Sample& gs,
                            int style, float op, uint32_t width, uint32_t height) {
    Vec3 J[kGhostJointCount];
    for (int k = 0; k < kGhostJointCount; ++k)
        J[k] = { gs.x + (float)gs.j[k][0] * 0.01f, gs.y + (float)gs.j[k][1] * 0.01f, gs.z + (float)gs.j[k][2] * 0.01f };
    const Vec3 up = { 0, 1, 0 };
    const Vec3 hip = v_mix(J[10], J[14], 0.5f), sh = v_mix(J[4], J[7], 0.5f), side = v_dir(J[7], J[4]);
    const Vec3 waist = v_mix(J[1], hip, 0.42f);
    BodyPart parts[kParts]; int n = 0;
    auto part = [&](std::initializer_list<Ball> b, bool limb) { add_part(parts, n, cam, b, limb, width, height); };
    part({ { v_add(J[3], up, 1.12f), 0.66f }, { v_add(J[3], up, 0.62f), 0.62f }, { v_add(J[3], up, 0.12f), 0.36f } }, false);
    part({ { v_add(sh, up, 0.05f), 0.40f }, { v_add(J[3], up, 0.05f), 0.33f } }, false);
    part({ { v_add(J[4], side, -0.42f), 0.44f }, { v_add(J[7], side, 0.42f), 0.44f }, { v_add(sh, up, 0.12f), 0.42f },
           { v_add(J[1], side, 0.62f), 0.52f }, { v_add(J[1], side, -0.62f), 0.52f },
           { v_add(waist, side, 0.34f), 0.56f }, { v_add(waist, side, -0.34f), 0.56f } }, false);
    part({ { v_add(waist, side, 0.32f), 0.56f }, { v_add(waist, side, -0.32f), 0.56f }, { v_add(J[10], up, 0.15f), 0.60f },
           { v_add(J[14], up, 0.15f), 0.60f }, { v_add(hip, up, -0.55f), 0.42f } }, false);
    static constexpr int arm[2][3] = { { 4, 5, 6 }, { 7, 8, 9 } }, leg[2][4] = { { 10, 11, 12, 13 }, { 14, 15, 16, 17 } };
    for (const auto& a : arm) {
        const Vec3 s = J[a[0]], e = J[a[1]], h = J[a[2]], d = v_dir(e, h);
        part({ { v_add(s, up, -0.08f), 0.44f }, { v_mix(s, e, 0.4f), 0.40f }, { e, 0.28f } }, true);
        part({ { e, 0.29f }, { v_mix(e, h, 0.3f), 0.31f }, { h, 0.19f } }, true);
        part({ { v_add(h, d, 0.25f), 0.23f }, { v_add(h, d, 0.75f), 0.19f } }, true);
    }
    for (const auto& l : leg) {
        const Vec3 h = J[l[0]], k = J[l[1]], a = J[l[2]], t = J[l[3]];
        part({ { v_add(h, up, -0.15f), 0.66f }, { v_mix(h, k, 0.45f), 0.60f }, { k, 0.40f } }, true);
        part({ { k, 0.40f }, { v_mix(k, a, 0.34f), 0.43f }, { a, 0.23f } }, true);
        part({ { v_add(a, up, -0.12f), 0.26f }, { v_add(t, up, -0.02f), 0.21f } }, true);
    }
    draw_body(out, parts, n, style, op, width, height);

    /* The skeleton line in the middle, over the body. */
    const float t = std::max(1.0f, (float)height / 580.0f);
    const uint32_t col = with_alpha(kLight, 0.42f * op);
    auto bone = [&](Vec3 a, Vec3 b) {
        float x0, y0, d0, x1, y1, d1;
        if (project_pt3d(cam, a, width, height, x0, y0, d0) && project_pt3d(cam, b, width, height, x1, y1, d1) && d0 > 1.0f && d1 > 1.0f)
            push_run(out, x0, y0, x1, y1, t, col, (float)width, (float)height);
    };
    bone(hip, J[1]); bone(J[1], sh); bone(sh, J[2]); bone(J[2], v_add(J[3], up, 0.95f));
    bone(J[4], J[7]); bone(J[10], J[14]);
    for (const auto& a : arm) { bone(J[a[0]], J[a[1]]); bone(J[a[1]], J[a[2]]); }
    for (const auto& l : leg) { bone(J[l[0]], J[l[1]]); bone(J[l[1]], J[l[2]]); bone(J[l[2]], J[l[3]]); }
}

/* The small arrow over the head; `tip` in pixels. */
static void draw_arrow(std::vector<rsx_ui_quad>& out, float x, float tip_y, float op, uint32_t height) {
    const float unit = (float)height / 1080.0f;
    const int rows = std::max(4, (int)std::lround(10.0f * unit));
    for (int i = 0; i < rows; ++i) {
        const float half = (float)(i + 1) / (float)rows * 9.0f * unit;
        push_rect(out, x - half, tip_y - (float)(i + 1), half * 2.0f, 1.0f, with_alpha(0x8CEAFFu, 0.90f * op));
    }
}

/* ---- The path on the floor ------------------------------------------------ */

/* Distance walked up to each sample. Jumps (a scripted move) do not count. */
static float route_step(const Sample& a, const Sample& b) {
    const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z, d = std::sqrt(dx * dx + dy * dy + dz * dz);
    return d > 40.0f ? 0.0f : d;
}
static void build_route(const std::vector<Sample>& s, std::vector<float>& cum) {
    if (cum.size() > s.size()) cum.clear();
    if (cum.empty() && !s.empty()) cum.push_back(0.0f);
    while (!cum.empty() && cum.size() < s.size()) cum.push_back(cum.back() + route_step(s[cum.size() - 1], s[cum.size()]));
}
static Vec3 route_at(const std::vector<Sample>& s, const std::vector<float>& cum, float d) {
    auto it = std::lower_bound(cum.begin(), cum.end(), d);
    if (it == cum.begin()) return { s[0].x, s[0].y, s[0].z };
    if (it == cum.end()) return { s[cum.size()-1].x, s[cum.size()-1].y, s[cum.size()-1].z };
    const size_t i = (size_t)(it - cum.begin());
    const float len = cum[i] - cum[i-1], f = len > 1e-5f ? (d - cum[i-1]) / len : 1.0f;
    return v_mix({ s[i-1].x, s[i-1].y, s[i-1].z }, { s[i].x, s[i].y, s[i].z }, f);
}
static float route_distance(const std::vector<Sample>& s, const std::vector<float>& cum, float t) {
    if (cum.empty() || t <= s.front().t_ms) return 0.0f;
    if (t >= s[cum.size()-1].t_ms) return cum.back();
    const size_t i = (size_t)(std::lower_bound(s.begin(), s.begin() + (ptrdiff_t)cum.size(), t,
        [](const Sample& a, float v) { return a.t_ms < v; }) - s.begin());
    if (i == 0) return 0.0f;
    const float dt = s[i].t_ms - s[i-1].t_ms;
    return cum[i-1] + (cum[i] - cum[i-1]) * (dt > 0.01f ? (t - s[i-1].t_ms) / dt : 1.0f);
}

/* A convex shape lying on the floor, in rows that match its neighbours'. */
static void fill_ground(std::vector<rsx_ui_quad>& out, const CameraProj& cam, const Vec3* w, int n,
                        uint32_t argb, uint32_t width, uint32_t height) {
    Pt2 p[10];
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; ++i) {
        float d;
        if (!project_pt3d(cam, w[i], width, height, p[i].x, p[i].y, d) || d < 1.5f) return;
        y0 = std::min(y0, p[i].y); y1 = std::max(y1, p[i].y);
    }
    const float fw = (float)width, fh = (float)height;
    y0 = std::max(0.0f, y0); y1 = std::min(fh, y1);
    if (y1 <= y0) return;
    const float st = std::max(1.0f, std::floor(2.0f * fh / 1080.0f + 0.01f));
    const int r0 = (int)std::ceil(y0 / st - 0.5f), r1 = (int)std::ceil(y1 / st - 0.5f);
    for (int r = r0; r < r1; ++r) {
        const float yc = ((float)r + 0.5f) * st;
        float a = 1e9f, b = -1e9f;
        for (int i = 0; i < n; ++i) {
            const Pt2 &u = p[i], &v = p[(i + 1) % n];
            if ((u.y <= yc) == (v.y <= yc)) continue;
            const float x = u.x + (v.x - u.x) * (yc - u.y) / (v.y - u.y);
            a = std::min(a, x); b = std::max(b, x);
        }
        a = std::max(a, 0.0f); b = std::min(b, fw);
        if (b > a) push_rect(out, a, (float)r * st, b - a, st, argb);
    }
}

static constexpr float kTailMs = 2500.0f;

struct RoutePen {
    std::vector<rsx_ui_quad>& out; const CameraProj& cam;
    const std::vector<Sample>& s; const std::vector<float>& cum;
    uint32_t rgb; float op; uint32_t width, height;

    Vec3 floor_at(float d) const { Vec3 p = route_at(s, cum, d); p.y += 0.12f; return p; }
    Vec3 dir_at(float d) const {
        Vec3 a = route_at(s, cum, d - 1.2f), b = route_at(s, cum, d + 1.2f);
        a.y = b.y = 0.0f; return v_dir(a, b);
    }
    /* A piece of the line lying on the floor; `half` is its half width. */
    void piece(float d0, float d1, float half, float alpha) const {
        const Vec3 p0 = floor_at(d0), p1 = floor_at(d1);
        const float px = p1.x - p0.x, pz = p1.z - p0.z;
        if (px * px + pz * pz > 40.0f * 40.0f) return;   /* a jump, not a path */
        float x0, y0, z0, x1, y1, z1;
        if (!project_pt3d(cam, p0, width, height, x0, y0, z0) || !project_pt3d(cam, p1, width, height, x1, y1, z1) || z0 < 1.5f || z1 < 1.5f) return;
        const uint32_t col = with_alpha(rgb, alpha * op);
        const float unit = (float)height / 1080.0f, scale = (float)height * 0.5f * cam.fy / ((z0 + z1) * 0.5f);
        if (std::fabs(y1 - y0) < std::max(3.0f * unit, 0.35f * std::fabs(x1 - x0))) {   /* seen from the side: a plain line */
            push_run(out, x0, y0, x1, y1, std::clamp(half * scale, 2.0f * unit, 10.0f * unit), col, (float)width, (float)height);
            return;
        }
        const float w = std::max(half, 1.3f * unit / scale);
        const Vec3 t0 = dir_at(d0), t1 = dir_at(d1);
        const Vec3 q[4] = { { p0.x - t0.z * w, p0.y, p0.z + t0.x * w }, { p0.x + t0.z * w, p0.y, p0.z - t0.x * w },
                            { p1.x + t1.z * w, p1.y, p1.z - t1.x * w }, { p1.x - t1.z * w, p1.y, p1.z + t1.x * w } };
        fill_ground(out, cam, q, 4, col, width, height);
    }
    void step_mark(float d, bool left, float alpha) const {
        static constexpr float sole[9][2] = { {-.45f,-.30f},{.1f,-.44f},{.75f,-.46f},{1.2f,-.28f},{1.38f,.05f},{1.25f,.36f},{.75f,.46f},{.1f,.32f},{-.45f,.24f} };
        static constexpr float heel[5][2] = { {-.75f,-.28f},{-.75f,.26f},{-1.15f,.24f},{-1.35f,0.f},{-1.15f,-.26f} };
        const Vec3 p = floor_at(d), t = dir_at(d);
        const float sgn = left ? 1.0f : -1.0f;
        const uint32_t col = with_alpha(rgb, alpha * op);
        auto shape = [&](const float (*v)[2], int n) {
            Vec3 w[9];
            for (int i = 0; i < n; ++i) {
                const float f = v[i][0] * 1.12f, a = sgn * (v[i][1] * 1.25f + 0.72f);
                w[i] = { p.x + t.x * f + t.z * a, p.y, p.z + t.z * f - t.x * a };
            }
            fill_ground(out, cam, w, n, col, width, height);
        };
        shape(sole, 9); shape(heel, 5);
    }
};

/* Behind the ghost: a solid line that burns away from its tail, gone 2.5 s after
 * the ghost passed (`tail_d` is where it was then), even while it stands still. Ahead: dashes (or steps)
 * that stay put on the floor and keep appearing further on as it runs.
 * `player_d`: the player's own place on the path, so that whoever is ahead of
 * the ghost still sees the way. */
static void draw_route(std::vector<rsx_ui_quad>& out, const CameraProj& cam, const std::vector<Sample>& s,
                       const std::vector<float>& cum, float tail_d, float ghost_d, float player_d, int style, float op,
                       uint32_t rgb, bool ahead, uint32_t width, uint32_t height) {
    if (cum.size() < 2) return;
    static constexpr float kAhead = 80.0f, kPiece = 2.0f;
    const float total = cum.back();
    const RoutePen pen{ out, cam, s, cum, rgb, op, width, height };
    const bool band = style == TRAIL_BAND;
    const float faded = std::max(8.0f, (ghost_d - tail_d) * 0.6f);
    for (float a = std::max(0.0f, tail_d); a < ghost_d - 0.05f;) {
        const float b = std::min(ghost_d, (std::floor(a / kPiece + 0.001f) + 1.0f) * kPiece);
        pen.piece(a, b, band ? 0.27f : 0.09f, (band ? 0.50f : 0.62f) * std::min(1.0f, (b - tail_d) / faded));
        a = b;
    }
    if (!ahead) return;
    const float end = std::min(total, std::max(ghost_d + kAhead, player_d + 40.0f));
    auto fade = [&](float d) { return std::min(1.0f, (std::max(ghost_d + kAhead, player_d + 40.0f) - d) / 18.0f); };
    if (style == TRAIL_STEPS) {
        static constexpr float kStep = 4.6f;
        for (int k = (int)std::floor((ghost_d + 1.0f) / kStep) + 1; (float)k * kStep < end; ++k)
            pen.step_mark((float)k * kStep, (k & 1) != 0, 0.55f * fade((float)k * kStep));
        return;
    }
    static constexpr float kDash = 8.0f, kFull = 4.6f;
    for (int k = (int)std::floor(ghost_d / kDash); (float)k * kDash < end; ++k) {
        const float a = std::max(ghost_d + 0.8f, (float)k * kDash), b = std::min((float)k * kDash + kFull, end);
        const float f = fade(a);
        for (float x = a; x < b - 0.05f; x += 2.3f)
            pen.piece(x, std::min(b, x + 2.3f), band ? 0.22f : 0.08f, (band ? 0.46f : 0.55f) * f);
    }
}

/* ---- Time difference to the ghost ------------------------------------------
 * How long ago (or how much later) the ghost was where the player is now. The
 * recorded route is searched for the point closest to the player; between
 * points equally close (the ghost stopped there, or passes twice) the one that
 * keeps the difference steady wins. */
struct LiveDelta {
    bool valid = false;
    float match_ms = 0.0f;    /* the ghost's own time at the player's place */
    float delta_ms = 0.0f;    /* + the player is behind, - the player is ahead */
    float player_d = 0.0f;    /* distance along the route */
};

static void track_delta(LiveDelta& L, const std::vector<Sample>& s, const std::vector<float>& cum,
                        float room_ms, float ghost_ms, float px, float py, float pz) {
    if (s.size() < 2 || cum.size() != s.size()) { L = {}; return; }
    const float expect = L.valid ? ghost_ms - L.delta_ms : room_ms;
    float best = 1e18f, best_t = 0.0f, best_dist2 = 1e18f;
    auto scan = [&](float from, float to) {
        size_t i = (size_t)(std::lower_bound(s.begin(), s.end(), from, [](const Sample& a, float v) { return a.t_ms < v; }) - s.begin());
        for (i = std::max<size_t>(i, 1); i < s.size() && s[i-1].t_ms <= to; ++i) {
            const Sample &a = s[i-1], &b = s[i];
            const float dx = b.x - a.x, dz = b.z - a.z, len2 = dx * dx + dz * dz, dt = b.t_ms - a.t_ms;
            if (len2 > 1600.0f) continue;
            float f = len2 > 0.0025f ? ((px - a.x) * dx + (pz - a.z) * dz) / len2
                                     : (dt > 0.01f ? (expect - a.t_ms) / dt : 0.0f);   /* it stood still here */
            f = std::clamp(f, 0.0f, 1.0f);
            const float ex = a.x + dx * f - px, ez = a.z + dz * f - pz, ey = a.y + (b.y - a.y) * f - py;
            const float dist2 = ex * ex + ez * ez + ey * ey, t = a.t_ms + dt * f, off = (t - expect) * 0.001f;
            const float cost = dist2 + off * off;
            if (cost < best) { best = cost; best_t = t; best_dist2 = dist2; }
        }
    };
    scan(expect - 15000.0f, expect + 15000.0f);
    if (best_dist2 > 64.0f) scan(-1.0f, s.back().t_ms);
    if (best_dist2 < 625.0f) { L.match_ms = best_t; L.valid = true; }   /* further than 25 units (about 2.5 m): keep the last place */
    else if (!L.valid) return;
    L.delta_ms = ghost_ms - L.match_ms;
    L.player_d = route_distance(s, cum, L.match_ms);
}

} // namespace cv_ghost
