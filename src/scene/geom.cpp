// TwoDS - geometry helpers for Graphics: ear clipping (with holes) and line building.
#include <algorithm>
#include <cmath>
#include "two/graphics.h"

namespace two {
namespace geom {

float signedArea(const float* p, int n) {
    double a = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) a += (double)p[j * 2] * p[i * 2 + 1] - (double)p[i * 2] * p[j * 2 + 1];
    return (float)(a * 0.5);
}

int arcSegments(float radius, float sweep) {
    float r = radius < 1 ? 1 : radius;
    int n = (int)std::ceil(std::sqrt(r) * std::fabs(sweep) * 0.8f);
    if (n < 2) n = 2;
    if (n > 96) n = 96;
    return n;
}

// ---------------------------------------------------------------------------------------------
// Ear clipping

namespace {
struct P {
    float x, y;
};

inline float cross3(const P& a, const P& b, const P& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

inline bool inTriangle(const P& a, const P& b, const P& c, const P& p) {
    // inclusive of the edges: a point on an edge blocks the ear (safer with bridge duplicates)
    float d1 = cross3(a, b, p), d2 = cross3(b, c, p), d3 = cross3(c, a, p);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0;
    bool pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}

inline bool same(const P& a, const P& b) { return a.x == b.x && a.y == b.y; }
}  // namespace

bool triangulate(const std::vector<float>& outer, const std::vector<std::vector<float>>& holes,
                 std::vector<uint16_t>& out, uint16_t base) {
    std::vector<P> pts;
    int nOuter = (int)outer.size() / 2;
    if (nOuter < 3) return false;
    for (int i = 0; i < nOuter; i++) pts.push_back({outer[i * 2], outer[i * 2 + 1]});
    for (auto& h : holes)
        for (size_t i = 0; i + 1 < h.size(); i += 2) pts.push_back({h[i], h[i + 1]});

    // ring of point indices, positive area orientation
    std::vector<int> ring;
    ring.reserve(pts.size() + holes.size() * 2);
    bool flip = signedArea(outer.data(), nOuter) < 0;
    for (int i = 0; i < nOuter; i++) ring.push_back(flip ? nOuter - 1 - i : i);

    // holes: bridge each (rightmost first) to a visible ring vertex
    struct HoleInfo {
        int start, count, right;
    };
    std::vector<HoleInfo> hs;
    int off = nOuter;
    for (auto& h : holes) {
        int c = (int)h.size() / 2;
        if (c >= 3) {
            int r = off;
            for (int i = off; i < off + c; i++)
                if (pts[i].x > pts[r].x) r = i;
            hs.push_back({off, c, r});
        }
        off += c;
    }
    std::sort(hs.begin(), hs.end(), [&](const HoleInfo& a, const HoleInfo& b) { return pts[a.right].x > pts[b.right].x; });
    for (auto& h : hs) {
        const P& H = pts[h.right];
        // nearest edge hit by a ray towards +x
        float bestX = INFINITY;
        int bestPos = -1;
        int m = (int)ring.size();
        for (int i = 0; i < m; i++) {
            const P& a = pts[ring[i]];
            const P& b = pts[ring[(i + 1) % m]];
            if ((a.y <= H.y && b.y >= H.y) || (b.y <= H.y && a.y >= H.y)) {
                if (a.y == b.y) continue;
                float x = a.x + (H.y - a.y) * (b.x - a.x) / (b.y - a.y);
                if (x >= H.x && x < bestX) {
                    bestX = x;
                    bestPos = a.x > b.x ? i : (i + 1) % m;
                }
            }
        }
        if (bestPos < 0) continue;  // hole outside: ignored
        // a reflex vertex inside (H, hit, P) with the smallest angle is a better bridge
        P hit{bestX, H.y};
        const P& Pp = pts[ring[bestPos]];
        float bestTan = INFINITY;
        for (int i = 0; i < m; i++) {
            const P& q = pts[ring[i]];
            if (i == bestPos || q.x < H.x) continue;
            if (inTriangle(H, hit, Pp, q) && !same(q, Pp)) {
                float tan = std::fabs(H.y - q.y) / (q.x - H.x + 1e-9f);
                if (tan < bestTan) {
                    bestTan = tan;
                    bestPos = i;
                }
            }
        }
        // hole orientation must be opposite to the ring
        std::vector<float> hp;
        for (int i = h.start; i < h.start + h.count; i++) {
            hp.push_back(pts[i].x);
            hp.push_back(pts[i].y);
        }
        bool holeCcw = signedArea(hp.data(), h.count) > 0;
        std::vector<int> ins;
        int rIdx = h.right - h.start;
        for (int k = 0; k <= h.count; k++) {
            int kk = holeCcw ? (rIdx - k + h.count * 2) % h.count : (rIdx + k) % h.count;
            ins.push_back(h.start + kk);
        }
        ins.push_back(ring[bestPos]);
        ring.insert(ring.begin() + bestPos + 1, ins.begin(), ins.end());
    }

    // clip ears
    bool ok = true;
    int guard = 0;
    while (ring.size() > 3 && guard++ < 100000) {
        int m = (int)ring.size();
        bool clipped = false;
        for (int i = 0; i < m; i++) {
            int ia = ring[(i + m - 1) % m], ib = ring[i], ic = ring[(i + 1) % m];
            const P &a = pts[ia], &b = pts[ib], &c = pts[ic];
            float cr = cross3(a, b, c);
            if (cr <= 0) {
                if (cr == 0 && !same(a, c)) {
                    // collinear vertex: drop it without a triangle
                    if (same(a, b) || same(b, c) || (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y) >= 0) {
                        ring.erase(ring.begin() + i);
                        clipped = true;
                        break;
                    }
                }
                continue;
            }
            bool ear = true;
            for (int j = 0; j < m; j++) {
                int ij = ring[j];
                if (ij == ia || ij == ib || ij == ic) continue;
                const P& q = pts[ij];
                if (same(q, a) || same(q, b) || same(q, c)) continue;
                if (inTriangle(a, b, c, q)) { ear = false; break; }
            }
            if (!ear) continue;
            out.push_back((uint16_t)(base + ia));
            out.push_back((uint16_t)(base + ib));
            out.push_back((uint16_t)(base + ic));
            ring.erase(ring.begin() + i);
            clipped = true;
            break;
        }
        if (!clipped) {
            // self-intersecting / degenerate input: fan the rest
            ok = false;
            for (size_t i = 1; i + 1 < ring.size(); i++) {
                out.push_back((uint16_t)(base + ring[0]));
                out.push_back((uint16_t)(base + ring[i]));
                out.push_back((uint16_t)(base + ring[i + 1]));
            }
            ring.clear();
        }
    }
    if (ring.size() == 3 && cross3(pts[ring[0]], pts[ring[1]], pts[ring[2]]) != 0) {
        out.push_back((uint16_t)(base + ring[0]));
        out.push_back((uint16_t)(base + ring[1]));
        out.push_back((uint16_t)(base + ring[2]));
    }
    return ok;
}

// ---------------------------------------------------------------------------------------------
// Lines

namespace {
struct LineBuilder {
    std::vector<float>& xy;
    std::vector<uint16_t>& idx;
    uint16_t base;
    uint32_t start;  // xy.size() / 2 at the beginning
    uint16_t vert(float x, float y) {
        xy.push_back(x);
        xy.push_back(y);
        return (uint16_t)(base + (xy.size() / 2 - 1 - start));
    }
    void tri(uint16_t a, uint16_t b, uint16_t c) {
        idx.push_back(a);
        idx.push_back(b);
        idx.push_back(c);
    }
    // fan around `center` from angle a0 sweeping `delta`, radius r; returns nothing, first and
    // last arc points are given (shared with the strip)
    void arcFan(uint16_t centerIdx, float cx, float cy, float r, float a0, float delta, uint16_t first, uint16_t last) {
        int n = arcSegments(r, delta);
        uint16_t prev = first;
        for (int k = 1; k < n; k++) {
            float a = a0 + delta * k / n;
            uint16_t v = vert(cx + std::cos(a) * r, cy + std::sin(a) * r);
            tri(centerIdx, prev, v);
            prev = v;
        }
        tri(centerIdx, prev, last);
    }
};
}  // namespace

void buildLine(const float* pts, int count, bool closed, const StrokeStyle& s, std::vector<float>& outXY,
               std::vector<uint16_t>& outIdx, uint16_t base) {
    if (s.width <= 0 || count < 2) return;
    std::vector<P> p;
    p.reserve(count);
    for (int i = 0; i < count; i++) {
        P q{pts[i * 2], pts[i * 2 + 1]};
        if (!p.empty() && std::fabs(p.back().x - q.x) < 1e-4f && std::fabs(p.back().y - q.y) < 1e-4f) continue;
        p.push_back(q);
    }
    if (closed && p.size() > 2 && std::fabs(p[0].x - p.back().x) < 1e-4f && std::fabs(p[0].y - p.back().y) < 1e-4f)
        p.pop_back();
    int n = (int)p.size();
    if (n < 2) return;
    if (closed && n < 3) closed = false;
    float a = s.alignment;
    if (closed) {
        std::vector<float> flat;
        for (auto& q : p) { flat.push_back(q.x); flat.push_back(q.y); }
        if (signedArea(flat.data(), n) < 0) a = 1 - a;
    }
    const float w = s.width, wa = w * a, wb = w * (1 - a);
    LineBuilder lb{outXY, outIdx, base, (uint32_t)(outXY.size() / 2)};

    int nseg = closed ? n : n - 1;
    std::vector<P> dir(nseg), nor(nseg);
    std::vector<float> len(nseg);
    for (int i = 0; i < nseg; i++) {
        const P& p0 = p[i];
        const P& p1 = p[(i + 1) % n];
        float dx = p1.x - p0.x, dy = p1.y - p0.y, l = std::sqrt(dx * dx + dy * dy);
        len[i] = l;
        dir[i] = {dx / l, dy / l};
        nor[i] = {-dy / l, dx / l};
    }
    // per segment: start (L, R) and end (L, R) vertex indices; L = +normal side (width wa)
    std::vector<uint16_t> sL(nseg), sR(nseg), eL(nseg), eR(nseg);

    auto cap = [&](int vi, int seg, bool atStart) {
        const P& c = p[vi];
        P d = dir[seg], nn = nor[seg];
        float ext = s.cap == LineCap::Square ? w * 0.5f : 0;
        float sx = atStart ? -d.x * ext : d.x * ext, sy = atStart ? -d.y * ext : d.y * ext;
        uint16_t L = lb.vert(c.x + nn.x * wa + sx, c.y + nn.y * wa + sy);
        uint16_t R = lb.vert(c.x - nn.x * wb + sx, c.y - nn.y * wb + sy);
        if (atStart) { sL[seg] = L; sR[seg] = R; }
        else { eL[seg] = L; eR[seg] = R; }
        if (s.cap == LineCap::Round) {
            // half circle around the line center, on the outside of the end
            float off = (wa - wb) * 0.5f;
            float cx = c.x + nn.x * off, cy = c.y + nn.y * off;
            uint16_t ci = lb.vert(cx, cy);
            float aL = std::atan2(nn.y, nn.x);
            // n = d rotated +90 deg: from L (+n) a +180 deg sweep passes -d (start cap);
            // from R (-n) a +180 deg sweep passes +d (end cap)
            if (atStart) lb.arcFan(ci, cx, cy, w * 0.5f, aL, PI, L, R);
            else lb.arcFan(ci, cx, cy, w * 0.5f, aL + PI, PI, R, L);
        }
    };

    for (int vi = 0; vi < n; vi++) {
        int segIn = vi - 1, segOut = vi;
        if (closed) segIn = (vi + n - 1) % n;
        bool hasIn = closed || vi > 0, hasOut = closed || vi < n - 1;
        if (!hasIn) { cap(vi, segOut, true); continue; }
        if (!hasOut) { cap(vi, segIn, false); continue; }
        const P& c = p[vi];
        P d0 = dir[segIn], d1 = dir[segOut], n0 = nor[segIn], n1 = nor[segOut];
        float cr = d0.x * d1.y - d0.y * d1.x;
        float dt = n0.x * n1.x + n0.y * n1.y;
        if (std::fabs(cr) < 1e-5f && dt > 0) {
            uint16_t L = lb.vert(c.x + n0.x * wa, c.y + n0.y * wa);
            uint16_t R = lb.vert(c.x - n0.x * wb, c.y - n0.y * wb);
            eL[segIn] = sL[segOut] = L;
            eR[segIn] = sR[segOut] = R;
            continue;
        }
        bool innerIsL = cr > 0;
        float wIn = innerIsL ? wa : wb, wOut = innerIsL ? wb : wa;
        float sIn = innerIsL ? 1.0f : -1.0f;
        P mv{0, 0};
        float mlen2 = 0;
        if (dt > -0.9999f) {
            mv = {(n0.x + n1.x) / (1 + dt), (n0.y + n1.y) / (1 + dt)};
            mlen2 = mv.x * mv.x + mv.y * mv.y;
        }
        // inner side: the offset lines' intersection when it stays within both segments
        uint16_t inEnd, inStart, innerRef;
        float back2 = (mlen2 - 1) * wIn * wIn;  // squared distance along the segments
        float lim = std::fmin(len[segIn], len[segOut]);
        bool innerShared = dt > -0.9999f && back2 <= lim * lim;
        if (innerShared) {
            inEnd = inStart = innerRef = lb.vert(c.x + sIn * mv.x * wIn, c.y + sIn * mv.y * wIn);
        } else {
            inEnd = lb.vert(c.x + sIn * n0.x * wIn, c.y + sIn * n0.y * wIn);
            inStart = lb.vert(c.x + sIn * n1.x * wIn, c.y + sIn * n1.y * wIn);
            innerRef = lb.vert(c.x, c.y);
            lb.tri(innerRef, inEnd, inStart);
        }
        // outer side
        uint16_t outEnd, outStart;
        bool miter = s.join == LineJoin::Miter && dt > -0.9999f && std::sqrt(mlen2) <= s.miterLimit;
        if (miter) {
            outEnd = outStart = lb.vert(c.x - sIn * mv.x * wOut, c.y - sIn * mv.y * wOut);
            if (!innerShared) {
                lb.tri(innerRef, inEnd, outEnd);
                lb.tri(innerRef, outEnd, inStart);
            }
        } else {
            outEnd = lb.vert(c.x - sIn * n0.x * wOut, c.y - sIn * n0.y * wOut);
            outStart = lb.vert(c.x - sIn * n1.x * wOut, c.y - sIn * n1.y * wOut);
            if (s.join == LineJoin::Round && wOut > 0) {
                float a0 = std::atan2(-sIn * n0.y, -sIn * n0.x);
                float a1 = std::atan2(-sIn * n1.y, -sIn * n1.x);
                float delta = a1 - a0;
                while (delta > PI) delta -= PI_2;
                while (delta < -PI) delta += PI_2;
                uint16_t ci = innerShared ? innerRef : lb.vert(c.x, c.y);
                if (innerShared) {
                    // wedge between the inner point and the arc: fan from the center + one triangle
                    uint16_t cc = lb.vert(c.x, c.y);
                    lb.tri(innerRef, outEnd, cc);
                    lb.tri(innerRef, cc, outStart);
                    ci = cc;
                }
                lb.arcFan(ci, c.x, c.y, wOut, a0, delta, outEnd, outStart);
            } else {
                lb.tri(innerRef, outEnd, outStart);
                if (!innerShared) {
                    lb.tri(innerRef, inEnd, outEnd);
                    lb.tri(innerRef, outStart, inStart);
                }
            }
        }
        if (innerIsL) {
            eL[segIn] = inEnd; sL[segOut] = inStart;
            eR[segIn] = outEnd; sR[segOut] = outStart;
        } else {
            eR[segIn] = inEnd; sR[segOut] = inStart;
            eL[segIn] = outEnd; sL[segOut] = outStart;
        }
    }
    for (int i = 0; i < nseg; i++) {
        lb.tri(sL[i], eL[i], eR[i]);
        lb.tri(sL[i], eR[i], sR[i]);
    }
}

}  // namespace geom
}  // namespace two
