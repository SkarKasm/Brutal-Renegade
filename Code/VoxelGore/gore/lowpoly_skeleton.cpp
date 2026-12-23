// The anatomical gore skeleton, see lowpoly_skeleton.h.
// Bone data: "Lowpoly Skeleton by 606tom" (RenderHub, Extended Use License),
// converted by Code/Tools/VoxelGore/lowpoly_skeleton_convert.py.
#include "lowpoly_skeleton.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#if defined(__has_include)
#if __has_include("lowpoly_skeleton_data.inc")
#include "lowpoly_skeleton_data.inc"
#define BR_HAVE_LOWPOLY_SKELETON 1
#endif
#endif
#ifndef BR_HAVE_LOWPOLY_SKELETON
#define BR_HAVE_LOWPOLY_SKELETON 0
#endif

namespace gore {
namespace skeleton {

#if BR_HAVE_LOWPOLY_SKELETON

namespace D = skeleton_data;
enum { TORSO, SKULL, THIGH, CALF, FOOT, UPPERARM, FOREARM, HAND, GROUP_COUNT };

// A group is skipped when less than this share of it lands in the mesh at all
// (a helmet, or arms that are a separate skin), and slimmed until no more than
// kMaxShallow of what lands in flesh would sit closer to the skin than the margin.
static const float kMinPresent = 0.10f;
static const float kMaxShallow = 0.03f;
static const float kSlim[] = { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f };

static V3 ModelPoint(int i, bool mirror) {
    const short* p = D::kPoints[i];
    return V3{ (mirror ? -p[0] : p[0]) * D::kStep, p[1] * D::kStep, p[2] * D::kStep };
}
static V3 ModelVec(const float* v, bool mirror) { return V3{ mirror ? -v[0] : v[0], v[1], v[2] }; }

static int CellOf(const VoxelBody& vb, V3 p) {
    const int x = (int)std::floor((p.x - vb.origin.x) / vb.cell);
    const int y = (int)std::floor((p.y - vb.origin.y) / vb.cell);
    const int z = (int)std::floor((p.z - vb.origin.z) / vb.cell);
    return vb.in(x, y, z) ? vb.id(x, y, z) : -1;
}

static int MinDepthCells(const VoxelBody& vb, float margin) {
    return std::max(1, (int)std::ceil(margin / vb.cell - 1e-3f));
}

// Orthonormal frame: x along a->b, y the front reference made perpendicular,
// z = x cross y.
struct Frame {
    V3 o, x, y, z;
    float length;
};
static Frame MakeFrame(V3 a, V3 b, V3 frontRef) {
    Frame f;
    f.o = a;
    f.length = len(b - a);
    f.x = norm(b - a);
    V3 front = frontRef - f.x * dot(frontRef, f.x);
    if (len(front) < 1e-4f) {   // reference along the bone: any perpendicular
        front = std::fabs(f.x.x) < 0.9f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 };
        front = front - f.x * dot(front, f.x);
    }
    f.y = norm(front);
    f.z = cross(f.x, f.y);
    return f;
}

struct Count {
    int inside = 0, shallow = 0, total = 0;
    float shallowShare() const { return inside + shallow ? float(shallow) / float(inside + shallow) : 1.0f; }
    float present() const { return total ? float(inside + shallow) / float(total) : 0.0f; }
};

template <class Map>
static Count Evaluate(const VoxelBody& vb, int group, bool mirror, int stride, int minDepth, const Map& map) {
    Count c;
    const D::Group& g = D::kGroups[group];
    for (int i = g.first; i < g.first + g.count; i += stride) {
        ++c.total;
        const int cell = CellOf(vb, map(ModelPoint(i, mirror)));
        if (cell < 0) continue;
        const uint8_t s = vb.state[cell];
        if (s != SOLID && s != BONE) continue;
        if (vb.depthAt(cell) >= minDepth) ++c.inside; else ++c.shallow;
    }
    return c;
}

template <class Map>
static int Apply(VoxelBody& vb, int group, bool mirror, int minDepth, int owner, const Map& map) {
    int cells = 0;
    const D::Group& g = D::kGroups[group];
    for (int i = g.first; i < g.first + g.count; ++i) {
        const int cell = CellOf(vb, map(ModelPoint(i, mirror)));
        if (cell < 0 || vb.state[cell] != SOLID || vb.depthAt(cell) < minDepth) continue;
        vb.state[cell] = BONE;
        if (owner >= 0 && owner < 255) vb.boneOf[cell] = uint8_t(owner);
        ++cells;
    }
    return cells;
}

static void Note(FitReport* report, const char* name, int cells, float slim, const char* extra = "") {
    if (!report) return;
    char line[96];
    std::snprintf(line, sizeof(line), "%s%s %d@%.0f%%%s", report->text.empty() ? "" : ", ", name, cells, slim * 100.0f, extra);
    report->text += line;
    report->bodyCells += cells;
    if (cells > 0) ++report->groups;
}

// One limb group between two joints of the character.
static void FitLimb(VoxelBody& vb, int group, int side /* +1 left, -1 right */, V3 a, V3 b, V3 frontRef,
                    int owner, int minDepth, FitReport* report, const char* label) {
    const D::Group& g = D::kGroups[group];
    const bool mirror = g.nativeSide != 0 && g.nativeSide != side;
    const Frame m = MakeFrame(ModelVec(g.a, mirror), ModelVec(g.b, mirror), ModelVec(g.front, mirror));
    const Frame w = MakeFrame(a, b, frontRef);
    if (m.length < 1e-4f || w.length < 0.02f || w.length > 1.5f) { Note(report, label, 0, 0, " (joints)"); return; }
    float slim = 1.0f;
    auto map = [&](V3 p) {
        const V3 d = p - m.o;
        const float u = dot(d, m.x) / m.length, v = dot(d, m.y) / m.length, t = dot(d, m.z) / m.length;
        return w.o + w.x * (u * w.length) + (w.y * v + w.z * t) * (w.length * slim);
    };
    bool chosen = false;
    float best = 2.0f, bestSlim = kSlim[0];
    for (float s : kSlim) {
        slim = s;
        const Count c = Evaluate(vb, group, mirror, 2, minDepth, map);
        if (c.present() < kMinPresent) { Note(report, label, 0, 0, " (absent)"); return; }
        if (c.shallowShare() <= kMaxShallow) { chosen = true; break; }
        if (c.shallowShare() < best) { best = c.shallowShare(); bestSlim = s; }
    }
    if (!chosen) slim = bestSlim;
    Note(report, label, Apply(vb, group, mirror, minDepth, owner, map), slim);
}

#endif // BR_HAVE_LOWPOLY_SKELETON

bool Available() { return BR_HAVE_LOWPOLY_SKELETON != 0; }

bool FitBody(VoxelBody& vb, const BipedRig& rig, float margin, FitReport* report) {
#if BR_HAVE_LOWPOLY_SKELETON
    if (vb.state.empty() || vb.depth.size() != vb.state.size()) return false;
    const int minDepth = MinDepthCells(vb, margin);

    // Body axes from the joints: left across the hips, up the spine.
    const V3 hip = (rig.thigh[0] + rig.thigh[1]) * 0.5f;
    const V3 left = norm(rig.thigh[0] - rig.thigh[1]);
    V3 up = rig.neck - hip;
    up = norm(up - left * dot(up, left));
    const V3 forward = cross(left, up);
    if (len(left) < 0.5f || len(up) < 0.5f) return false;

    // ---- trunk: pelvis, spine, ribcage, shoulder girdle, neck
    {
        const float hipHalf = 0.5f * dot(rig.thigh[0] - rig.thigh[1], left);
        const float shoulderHalf = 0.5f * dot(rig.upperarm[0] - rig.upperarm[1], left);
        if (hipHalf > 0.02f && shoulderHalf > 0.05f) {
            float slim = 1.0f, shift = 0.0f;
            auto map = [&](V3 p) {
                V3 base;
                float zRef;
                if (p.y <= D::kNeckY) {
                    const float t = (p.y - D::kHipY) / (D::kNeckY - D::kHipY);
                    base = hip + (rig.neck - hip) * t;
                    zRef = D::kHipZ + (D::kNeckZ - D::kHipZ) * t;
                } else {
                    const float t = (p.y - D::kNeckY) / (D::kHeadY - D::kNeckY);
                    base = rig.neck + (rig.head - rig.neck) * t;
                    zRef = D::kNeckZ + (D::kHeadZ - D::kNeckZ) * t;
                }
                const float s = std::min(1.0f, std::max(0.0f, (p.y - D::kHipY) / (D::kShoulderY - D::kHipY)));
                const float lateral = (hipHalf / D::kHipHalf) * (1 - s) + (shoulderHalf / D::kShoulderHalf) * s;
                return base + left * (p.x * lateral * slim) + forward * ((p.z - zRef) * lateral * slim + shift);
            };
            // Slim the trunk until it sits inside; slide it front/back to where it fits best.
            bool chosen = false, present = false;
            float bestShare = 2.0f, bestSlim = 1.0f, bestShift = 0.0f;
            for (float s : kSlim) {
                slim = s;
                int bestInside = -1;
                float pick = 0.0f;
                for (int k = -4; k <= 4; ++k) {
                    shift = 0.01f * k;
                    const Count c = Evaluate(vb, TORSO, false, 4, minDepth, map);
                    if (c.present() >= kMinPresent) present = true;
                    if (c.present() < kMinPresent) continue;
                    if (c.shallowShare() <= kMaxShallow && c.inside > bestInside) { bestInside = c.inside; pick = shift; }
                    if (c.shallowShare() < bestShare) { bestShare = c.shallowShare(); bestSlim = s; bestShift = shift; }
                }
                if (bestInside >= 0) { shift = pick; chosen = true; break; }
            }
            if (!present) Note(report, "TRUNK", 0, 0, " (absent)");
            else {
                if (!chosen) { slim = bestSlim; shift = bestShift; }
                char extra[32];
                std::snprintf(extra, sizeof(extra), " %+.0fcm", shift * 100.0f);
                Note(report, "TRUNK", Apply(vb, TORSO, false, minDepth, -1, map), slim, extra);
            }
        } else {
            Note(report, "TRUNK", 0, 0, " (joints)");
        }
    }

    // ---- legs and arms, joint to joint
    static const char* const sides[2] = { "L", "R" };
    for (int i = 0; i < 2; ++i) {
        const int side = i == 0 ? 1 : -1;
        char label[24];
        std::snprintf(label, sizeof(label), "%s FEMUR", sides[i]);
        FitLimb(vb, THIGH, side, rig.thigh[i], rig.calf[i], forward, rig.ownerThigh[i], minDepth, report, label);
        std::snprintf(label, sizeof(label), "%s TIBIA", sides[i]);
        FitLimb(vb, CALF, side, rig.calf[i], rig.foot[i], forward, rig.ownerCalf[i], minDepth, report, label);
        V3 toe = rig.toe[i];
        if (!rig.hasToe[i]) {
            V3 ahead = forward * (D::kToeOverShin * len(rig.foot[i] - rig.calf[i]));
            toe = rig.foot[i] + ahead - up * dot(ahead, up);
        }
        std::snprintf(label, sizeof(label), "%s FOOT", sides[i]);
        FitLimb(vb, FOOT, side, rig.foot[i], toe, rig.calf[i] - rig.foot[i], rig.ownerFoot[i], minDepth, report, label);

        std::snprintf(label, sizeof(label), "%s HUMERUS", sides[i]);
        FitLimb(vb, UPPERARM, side, rig.upperarm[i], rig.forearm[i], forward, rig.ownerUpperarm[i], minDepth, report, label);
        std::snprintf(label, sizeof(label), "%s FOREARM", sides[i]);
        FitLimb(vb, FOREARM, side, rig.forearm[i], rig.hand[i], forward, rig.ownerForearm[i], minDepth, report, label);
        const V3 along = rig.hand[i] - rig.forearm[i];
        std::snprintf(label, sizeof(label), "%s HAND", sides[i]);
        FitLimb(vb, HAND, side, rig.hand[i], rig.hand[i] + along * D::kHandOverForearm, forward, rig.ownerHand[i], minDepth,
                report, label);
    }
    return true;
#else
    (void)vb; (void)rig; (void)margin; (void)report;
    return false;
#endif
}

bool FitHead(VoxelBody& vb, V3 origin, V3 up, V3 forward, float top, float margin, FitReport* report) {
#if BR_HAVE_LOWPOLY_SKELETON
    if (vb.state.empty() || vb.depth.size() != vb.state.size() || top < 0.08f || top > 0.6f) return false;
    up = norm(up);
    forward = norm(forward - up * dot(forward, up));
    const V3 left = cross(up, forward);
    if (len(forward) < 0.5f) return false;
    const int minDepth = MinDepthCells(vb, margin);
    const D::Group& g = D::kGroups[SKULL];
    const V3 base = ModelVec(g.a, false);
    const float height = g.b[1] - g.a[1];
    float scale = top / height, lift = 0.0f, shift = 0.0f;
    auto map = [&](V3 p) {
        const V3 d = p - base;
        return origin + up * lift + forward * shift + (left * d.x + up * d.y + forward * d.z) * scale;
    };
    // The largest skull that fits under the scalp, searched over size and a
    // small slide up/down and front/back (hair, helmets and jaws differ).
    const float start = top / height * 1.05f;
    float bestShare = 2.0f, bestScale = start * 0.6f, bestLift = 0, bestShift = 0;
    bool chosen = false, present = false;
    for (float s = start; s >= start * 0.55f && !chosen; s *= 0.96f) {
        scale = s;
        int bestInside = -1;
        float pickLift = 0, pickShift = 0;
        for (int du = -6; du <= 2; ++du) for (int df = -4; df <= 4; ++df) {
            lift = 0.005f * du;
            shift = 0.005f * df;
            const Count c = Evaluate(vb, SKULL, false, 4, minDepth, map);
            if (c.present() < kMinPresent) continue;
            present = true;
            if (c.shallowShare() <= kMaxShallow && c.inside > bestInside) { bestInside = c.inside; pickLift = lift; pickShift = shift; }
            if (c.shallowShare() < bestShare) { bestShare = c.shallowShare(); bestScale = s; bestLift = lift; bestShift = shift; }
        }
        if (bestInside >= 0) { lift = pickLift; shift = pickShift; chosen = true; }
    }
    if (!present) { Note(report, "SKULL", 0, 0, " (absent)"); return true; }
    if (!chosen) { scale = bestScale; lift = bestLift; shift = bestShift; }
    char extra[48];
    std::snprintf(extra, sizeof(extra), " %.0fmm tall", (g.b[1] - g.a[1]) * scale * 1000.0f);
    Note(report, "SKULL", Apply(vb, SKULL, false, minDepth, -1, map), scale / (top / height), extra);
    return true;
#else
    (void)vb; (void)origin; (void)up; (void)forward; (void)top; (void)margin; (void)report;
    return false;
#endif
}

} // namespace skeleton
} // namespace gore
