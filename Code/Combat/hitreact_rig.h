// SPDX-License-Identifier: GPL-3.0-or-later
// Renegade's infantry skeleton (W3D biped bones) for HitReact: the 21 skeleton points it
// builds a body from, which body segment turns each bone, and skinning a bone from the parts.
// Plain maths on HitReact's host space (metres, Z up), with no engine types, so the offline
// checks can run it.
#pragma once

#include "../HitReact/hitreact.h"
#include <cmath>
#include <cstring>

namespace HitReactRig {

enum Bone {
    Pelvis, Spine, Spine1, Spine2, Neck, Head,
    LClavicle, LUpperArm, LForearm, LHand, LFinger,
    RClavicle, RUpperArm, RForearm, RHand, RFinger,
    LThigh, LCalf, LFoot, LToe,
    RThigh, RCalf, RFoot, RToe,
    BoneCount
};

inline const char *BoneName(int bone) {
    static const char *const names[BoneCount] = {
        "C PELVIS", "C SPINE", "C SPINE1", "C SPINE2", "C NECK", "C HEAD",
        "C L CLAVICLE", "C L UPPERARM", "C L FOREARM", "C L HAND", "C L FINGER0",
        "C R CLAVICLE", "C R UPPERARM", "C R FOREARM", "C R HAND", "C R FINGER0",
        "C L THIGH", "C L CALF", "C L FOOT", "C L TOE0",
        "C R THIGH", "C R CALF", "C R FOOT", "C R TOE0",
    };
    return bone >= 0 && bone < BoneCount ? names[bone] : "";
}

// What the host read from the model: world position of each bone it has.
struct Skeleton {
    bool has[BoneCount];
    float pos[BoneCount][3];
};

inline void Sub(const float *a, const float *b, float *out) { for (int k = 0; k < 3; ++k) out[k] = a[k] - b[k]; }
inline float Dot(const float *a, const float *b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
inline void Cross(const float *a, const float *b, float *out) {
    const float x = a[1]*b[2] - a[2]*b[1], y = a[2]*b[0] - a[0]*b[2], z = a[0]*b[1] - a[1]*b[0];
    out[0] = x; out[1] = y; out[2] = z;
}
inline bool Normalize(float *v) {
    const float length = std::sqrt(Dot(v, v));
    if (!(length > 1e-5f)) return false;
    for (int k = 0; k < 3; ++k) v[k] /= length;
    return true;
}
// p + unit(p - from) * length
inline void Extend(const float *from, const float *p, float length, float *out) {
    float d[3];
    Sub(p, from, d);
    if (!Normalize(d)) { d[0] = d[1] = 0; d[2] = 1; }
    for (int k = 0; k < 3; ++k) out[k] = p[k] + d[k] * length;
}

// The chest point: the top spine bone the model has.
inline int ChestBone(const Skeleton &s) { return s.has[Spine2] ? Spine2 : Spine1; }

// The 21 HitReact points. Points the biped has no bone for (top of the head, the end of each
// hand, the toes when there is no toe bone) are extended from the bones before them.
// Returns false without the bones HitReact needs (pelvis, chest, neck, shoulders, hips).
inline bool Points(const Skeleton &s, float points[HR_P_COUNT][3], unsigned char has[HR_P_COUNT]) {
    std::memset(has, 0, HR_P_COUNT);
    const int chest = ChestBone(s);
    const int need[] = { Pelvis, chest, Neck, Head, LUpperArm, RUpperArm, LThigh, RThigh };
    for (int bone : need) if (!s.has[bone]) return false;
    auto set = [&](int point, const float *p) {
        std::memcpy(points[point], p, sizeof(float) * 3);
        has[point] = 1;
    };
    set(HR_P_PELVIS, s.pos[Pelvis]);
    set(HR_P_CHEST, s.pos[chest]);
    set(HR_P_NECK, s.pos[Neck]);
    set(HR_P_HEAD, s.pos[Head]);
    float p[3];
    Extend(s.pos[Neck], s.pos[Head], .20f, p);         // the top of the skull
    set(HR_P_HEADEND, p);

    float up[3], left[3], forward[3];
    Sub(s.pos[Neck], s.pos[Pelvis], up);
    Sub(s.pos[LThigh], s.pos[RThigh], left);
    Cross(left, up, forward);
    const bool facing = Normalize(up) && Normalize(forward);

    struct Arm { int upper, fore, hand, finger, shoulder, elbow, wrist, end; };
    const Arm arms[] = {
        { LUpperArm, LForearm, LHand, LFinger, HR_P_LSHOULDER, HR_P_LELBOW, HR_P_LWRIST, HR_P_LHANDEND },
        { RUpperArm, RForearm, RHand, RFinger, HR_P_RSHOULDER, HR_P_RELBOW, HR_P_RWRIST, HR_P_RHANDEND },
    };
    for (const Arm &a : arms) {
        set(a.shoulder, s.pos[a.upper]);
        if (!s.has[a.fore]) continue;
        set(a.elbow, s.pos[a.fore]);
        if (!s.has[a.hand]) continue;
        set(a.wrist, s.pos[a.hand]);
        if (s.has[a.finger]) set(a.end, s.pos[a.finger]);
        else { Extend(s.pos[a.fore], s.pos[a.hand], .11f, p); set(a.end, p); }
    }
    struct Leg { int thigh, calf, foot, toe, hip, knee, ankle, end; };
    const Leg legs[] = {
        { LThigh, LCalf, LFoot, LToe, HR_P_LHIP, HR_P_LKNEE, HR_P_LANKLE, HR_P_LTOE },
        { RThigh, RCalf, RFoot, RToe, HR_P_RHIP, HR_P_RKNEE, HR_P_RANKLE, HR_P_RTOE },
    };
    for (const Leg &l : legs) {
        set(l.hip, s.pos[l.thigh]);
        if (!s.has[l.calf]) continue;
        set(l.knee, s.pos[l.calf]);
        if (!s.has[l.foot]) continue;
        set(l.ankle, s.pos[l.foot]);
        if (s.has[l.toe]) set(l.end, s.pos[l.toe]);
        else if (facing) {
            for (int k = 0; k < 3; ++k) p[k] = s.pos[l.foot][k] + forward[k] * .13f - up[k] * .06f;
            set(l.end, p);
        }
    }
    return true;
}

// The body segment whose part turns each bone.
inline int BoneSegment(const Skeleton &s, int bone) {
    switch (bone) {
        case Pelvis: case Spine: return HR_S_TORSO;
        case Spine1: return ChestBone(s) == Spine1 ? HR_S_CHEST : HR_S_TORSO;
        case Spine2: case Neck: case LClavicle: case RClavicle: return HR_S_CHEST;
        case Head: return HR_S_HEAD;
        case LUpperArm: return HR_S_LUPPER;
        case LForearm: return HR_S_LFORE;
        case LHand: case LFinger: return HR_S_LHAND;
        case RUpperArm: return HR_S_RUPPER;
        case RForearm: return HR_S_RFORE;
        case RHand: case RFinger: return HR_S_RHAND;
        case LThigh: return HR_S_LTHIGH;
        case LCalf: return HR_S_LCALF;
        case LFoot: case LToe: return HR_S_LFOOT;
        case RThigh: return HR_S_RTHIGH;
        case RCalf: return HR_S_RCALF;
        case RFoot: case RToe: return HR_S_RFOOT;
    }
    return HR_S_TORSO;
}

// Skinning (HitReact README): boneAxis = partRot * bone0Axis,
// bonePos = partRot * (bone0Pos - part0Pos) + partPos. Host space, matrices as three columns.
inline void SkinBone(const hrBody_t &body, int segment, const float *bone0Axis, const float *bone0Pos,
                     float *axis, float *pos) {
    const int part = body.segPart[segment];
    float rot[9], partPos[3], part0Pos[3], offset[3];
    HR_GetPartRotation(&body, part, rot);
    HR_GetPart(&body, part, partPos, nullptr);
    HR_PointToHost(body.part0Pos[part], part0Pos);
    Sub(bone0Pos, part0Pos, offset);
    for (int row = 0; row < 3; ++row) {
        pos[row] = partPos[row] + rot[row]*offset[0] + rot[3+row]*offset[1] + rot[6+row]*offset[2];
        for (int column = 0; column < 3; ++column)
            axis[column*3+row] = rot[row]*bone0Axis[column*3] + rot[3+row]*bone0Axis[column*3+1] +
                                 rot[6+row]*bone0Axis[column*3+2];
    }
}

// The HitReact limb bits for hrFrame's limbsOff, from which bones the gore has hidden.
inline int LimbsOff(const bool hidden[BoneCount]) {
    int bits = 0;
    if (hidden[LUpperArm] || hidden[LForearm]) bits |= HR_LIMB_LARM;
    if (hidden[RUpperArm] || hidden[RForearm]) bits |= HR_LIMB_RARM;
    if (hidden[LThigh] || hidden[LCalf]) bits |= HR_LIMB_LLEG;
    if (hidden[RThigh] || hidden[RCalf]) bits |= HR_LIMB_RLEG;
    return bits;
}

}
