// SPDX-License-Identifier: GPL-3.0-or-later
// Renegade's skeleton on HitReact, checked offline against the real reaction code
// (hr_humanoid.c) with a stand-in physics layer (hr_physics_stub.cpp): the 21 points made from
// the W3D biped bones, a body built from them in Renegade's space (metres, Z up), bones skinned
// back exactly at rest and turned with the body, gore limb bits, and a whole dying sequence
// running without bad numbers.
//   g++ -std=c++17 -I.. renegade_rig_check.cpp hr_physics_stub.cpp ../hr_humanoid.c (as C)
#include "../../Combat/hitreact_rig.h"
#include <cmath>
#include <cstdio>
#include <cstring>

void StubTurnAll(const float *rot, const float *pivot);

static int failures;
static void Check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

using namespace HitReactRig;

// A commando standing at (x, y) facing +X (his left is +Y), metres, Z up: W3D biped bone pivots.
static Skeleton Commando(float x, float y, bool toes, bool spine2) {
    Skeleton s = {};
    auto set = [&](int b, float px, float py, float pz) {
        s.has[b] = true; s.pos[b][0] = x + px; s.pos[b][1] = y + py; s.pos[b][2] = pz;
    };
    set(Pelvis, 0, 0, .98f); set(Spine, 0, 0, 1.05f); set(Spine1, 0, 0, 1.18f);
    if (spine2) set(Spine2, 0, 0, 1.30f);
    set(Neck, 0, 0, 1.50f); set(Head, .01f, 0, 1.60f);
    set(LClavicle, 0, .04f, 1.47f); set(LUpperArm, 0, .19f, 1.46f); set(LForearm, 0, .21f, 1.17f); set(LHand, .02f, .21f, .90f);
    set(RClavicle, 0, -.04f, 1.47f); set(RUpperArm, 0, -.19f, 1.46f); set(RForearm, 0, -.21f, 1.17f); set(RHand, .02f, -.21f, .90f);
    set(LThigh, 0, .10f, .93f); set(LCalf, .01f, .10f, .51f); set(LFoot, 0, .10f, .09f);
    set(RThigh, 0, -.10f, .93f); set(RCalf, .01f, -.10f, .51f); set(RFoot, 0, -.10f, .09f);
    if (toes) { set(LToe, .14f, .10f, .02f); set(RToe, .14f, -.10f, .02f); }
    return s;
}

static void AxisAngle(const float *axis, float angle, float *m) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1 - c, x = axis[0], y = axis[1], z = axis[2];
    const float r[9] = { t*x*x + c, t*x*y + s*z, t*x*z - s*y,  t*x*y - s*z, t*y*y + c, t*y*z + s*x,
                         t*x*z + s*y, t*y*z - s*x, t*z*z + c };
    std::memcpy(m, r, sizeof(r));
}

static float Dist(const float *a, const float *b) {
    float d = 0; for (int k = 0; k < 3; ++k) d += (a[k]-b[k])*(a[k]-b[k]); return std::sqrt(d);
}

static hrBody_t body;     // static: zeroed, never moved

int main() {
    HR_SetHostSpace(0.0254f, 0);
    HRP_Init(nullptr);
    hrHost_t host = {};
    HR_SetHost(&host);
    hrOptions_t options = { 10.16f, 1, 1, 1.f, 12, 0 };
    HR_SetOptions(&options);
    HR_SetTime(0);

    // Points from the bones.
    Skeleton s = Commando(5, 2, false, true);
    float points[HR_P_COUNT][3];
    unsigned char has[HR_P_COUNT];
    Check(Points(s, points, has), "the biped bones give HitReact's skeleton");
    int all = 0;
    for (int k = 0; k < HR_P_COUNT; ++k) all += has[k];
    Check(all == HR_P_COUNT, "all 21 points, the missing ends extended from the bones");
    Check(points[HR_P_HEADEND][2] > points[HR_P_HEAD][2] + .15f, "top of the head above the head bone");
    Check(points[HR_P_LTOE][0] > points[HR_P_LANKLE][0] + .1f && points[HR_P_RTOE][0] > points[HR_P_RANKLE][0] + .1f &&
          points[HR_P_LTOE][2] < points[HR_P_LANKLE][2], "toes in front of and below the ankles (he faces +X)");
    Check(points[HR_P_LHANDEND][2] < points[HR_P_LWRIST][2] - .08f, "hand ends past the wrists");
    Skeleton noSpine2 = Commando(0, 0, true, false);
    float p2[HR_P_COUNT][3]; unsigned char h2[HR_P_COUNT];
    Check(Points(noSpine2, p2, h2) && std::fabs(p2[HR_P_CHEST][2] - 1.18f) < 1e-5f &&
          BoneSegment(noSpine2, Spine1) == HR_S_CHEST && std::fabs(p2[HR_P_LTOE][0] - .14f) < 1e-5f,
          "without SPINE2 the chest is SPINE1; toe bones are used when present");
    Skeleton broken = s; broken.has[Neck] = false;
    Check(!Points(broken, p2, h2), "a model without a neck is refused");

    // The body, in Renegade's space.
    const float vel[3] = {0, 0, 0}, push[3] = {2.8f, 0, 0}, origin[3] = {5, 2, 0};
    HR_BodySetSkeleton(&body, nullptr, 7, points[0], has, nullptr, vel, push, origin);
    Check(HR_BodyBuild(&body, 1) != 0, "HitReact builds the body");
    std::printf("parts %d\n", body.numParts);
    Check(body.numParts == 15, "all fifteen parts (hands and feet included)");
    HR_BodyReadPose(&body);

    // Bone axes as a W3D model might have them: each bone turned its own way.
    float bone0Axis[BoneCount][9];
    for (int b = 0; b < BoneCount; ++b) {
        float axis[3] = { std::sin(b * 1.3f), std::cos(b * .7f), .4f };
        const float l = std::sqrt(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
        for (float &v : axis) v /= l;
        AxisAngle(axis, .3f + b * .41f, bone0Axis[b]);
    }
    float worst = 0;
    for (int b = 0; b < BoneCount; ++b) {
        if (!s.has[b]) continue;
        float axis[9], pos[3];
        SkinBone(body, BoneSegment(s, b), bone0Axis[b], s.pos[b], axis, pos);
        worst = std::fmax(worst, Dist(pos, s.pos[b]));
        for (int k = 0; k < 9; ++k) worst = std::fmax(worst, std::fabs(axis[k] - bone0Axis[b][k]));
    }
    std::printf("rest skinning error %.2e\n", worst);
    Check(worst < 1e-4f, "at rest every bone is skinned back exactly where the model had it");

    // Turn the whole body 90 degrees about Y through his feet (he falls on his back, head to -X).
    const float yAxis[3] = {0, 1, 0};
    float rot[9];
    AxisAngle(yAxis, -1.5707963f, rot);
    const float pivotHost[3] = {5, 2, 0};
    float pivotLib[3];
    HR_PointToLib(pivotHost, pivotLib);
    StubTurnAll(rot, pivotLib);
    HR_BodyReadPose(&body);
    worst = 0;
    for (int b = 0; b < BoneCount; ++b) {
        if (!s.has[b]) continue;
        float axis[9], pos[3], want[3], wantAxis[9], rel[3];
        SkinBone(body, BoneSegment(s, b), bone0Axis[b], s.pos[b], axis, pos);
        for (int k = 0; k < 3; ++k) rel[k] = s.pos[b][k] - pivotHost[k];
        for (int r = 0; r < 3; ++r) want[r] = pivotHost[r] + rot[r]*rel[0] + rot[3+r]*rel[1] + rot[6+r]*rel[2];
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
                wantAxis[c*3+r] = rot[r]*bone0Axis[b][c*3] + rot[3+r]*bone0Axis[b][c*3+1] + rot[6+r]*bone0Axis[b][c*3+2];
        worst = std::fmax(worst, Dist(pos, want));
        for (int k = 0; k < 9; ++k) worst = std::fmax(worst, std::fabs(axis[k] - wantAxis[k]));
    }
    float head[3];
    HR_GetPoint(&body, HR_P_HEAD, head);
    std::printf("turned skinning error %.2e, head at %.2f %.2f %.2f\n", worst, head[0], head[1], head[2]);
    Check(worst < 1e-4f, "turned with the body, every bone follows its part exactly");
    Check(head[0] < 3.5f && std::fabs(head[2]) < .1f, "the head ends up lying on the floor behind him");

    // Gore: severed limbs.
    bool hidden[BoneCount] = {};
    hidden[LForearm] = hidden[RCalf] = true;
    Check(LimbsOff(hidden) == (HR_LIMB_LARM | HR_LIMB_RLEG), "hidden bones become HitReact's limb bits");

    // A whole gut-shot death runs through the reaction code without bad numbers.
    HR_BodyFree(&body);
    std::memset(&body, 0, sizeof(body));
    HRP_Shutdown();
    HRP_Init(nullptr);
    HR_BodySetSkeleton(&body, nullptr, 8, points[0], has, nullptr, vel, push, origin);
    HR_BodyBuild(&body, 1);
    const float shotAt[3] = {4.9f, 2.f, 1.08f}, shotVel[3] = {7.62f, 0, 0};
    const int part = HR_BodyShot(&body, shotAt, shotVel);
    HR_Die(&body, part, shotAt);
    Check(body.euRegion == HR_RG_GUT, "a shot low in the trunk reads as a gut shot");
    bool finite = true;
    int frames = 0;
    for (int ms = 16; ms < 12000; ms += 16) {
        HR_SetTime(ms);
        HR_Settle(&body, 0, origin);
        if (HR_Frame(&body, origin, 0, nullptr, 0, 0)) {
            ++frames;
            for (int b = 0; b < BoneCount; ++b) {
                if (!s.has[b]) continue;
                float axis[9], pos[3];
                SkinBone(body, BoneSegment(s, b), bone0Axis[b], s.pos[b], axis, pos);
                for (float v : axis) finite = finite && std::isfinite(v);
                for (float v : pos) finite = finite && std::isfinite(v);
            }
        }
        HRP_Step(.008f, 10.16f); HRP_Step(.008f, 10.16f);
    }
    std::printf("posed frames %d\n", frames);
    Check(frames > 100 && finite, "twelve seconds of dying, skinned every frame, all finite");
    HR_BodyFree(&body);
    HRP_Shutdown();
    return failures ? 1 : 0;
}
