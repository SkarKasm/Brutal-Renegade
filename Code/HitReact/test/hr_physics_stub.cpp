// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in for hr_physics.cpp (no Jolt): ragdolls keep the pose they were made in, moved
// as a whole by StubTurnAll. Enough to check a host's skeleton and skinning against the real
// reaction code (hr_humanoid.c) without the physics.
#include "../hitreact.h"
#include <cmath>
#include <cstring>

namespace {
struct Doll { bool used; int count; float pos[HRP_MAX_PARTS][3]; float axis[HRP_MAX_PARTS][9]; };
Doll dolls[64];
bool active;

void FromY(const float *d, float *m) {     // rotation taking +Y to unit d, three columns
    const float c = d[1];
    float a[3] = { d[2], 0, -d[0] };       // Y x d
    const float s = std::sqrt(a[0]*a[0] + a[2]*a[2]);
    if (s < 1e-6f) {
        const float flip = c < 0 ? -1.f : 1.f;
        const float r[9] = { 1,0,0, 0,flip,0, 0,0,flip };
        std::memcpy(m, r, sizeof(r));
        return;
    }
    a[0] /= s; a[2] /= s;
    const float t = 1 - c, x = a[0], y = a[1], z = a[2];
    const float r[9] = { t*x*x + c,   t*x*y + s*z, t*x*z - s*y,
                         t*x*y - s*z, t*y*y + c,   t*y*z + s*x,
                         t*x*z + s*y, t*y*z - s*x, t*z*z + c };
    std::memcpy(m, r, sizeof(r));
}
}

// Turn every ragdoll by rot (three columns, library space) about pivot (library space).
void StubTurnAll(const float *rot, const float *pivot) {
    for (Doll &d : dolls) {
        if (!d.used) continue;
        for (int i = 0; i < d.count; ++i) {
            float rel[3], out[3], m[9];
            for (int k = 0; k < 3; ++k) rel[k] = d.pos[i][k] - pivot[k];
            for (int r = 0; r < 3; ++r) out[r] = pivot[r] + rot[r]*rel[0] + rot[3+r]*rel[1] + rot[6+r]*rel[2];
            std::memcpy(d.pos[i], out, sizeof(out));
            for (int c = 0; c < 3; ++c)
                for (int r = 0; r < 3; ++r)
                    m[c*3+r] = rot[r]*d.axis[i][c*3] + rot[3+r]*d.axis[i][c*3+1] + rot[6+r]*d.axis[i][c*3+2];
            std::memcpy(d.axis[i], m, sizeof(m));
        }
    }
}

extern "C" {
int HRP_Init(void (*)(const char *)) { active = true; return 1; }
void HRP_Shutdown(void) { active = false; std::memset(dolls, 0, sizeof(dolls)); }
int HRP_Active(void) { return active; }
int HRP_CreateRagdoll(const hrpPart_t *parts, int count, const unsigned char *) {
    for (int h = 0; h < 64; ++h) {
        Doll &d = dolls[h];
        if (d.used) continue;
        d.used = true;
        d.count = count;
        for (int i = 0; i < count; ++i) {
            const hrpPart_t &p = parts[i];
            float dir[3], len = 0;
            for (int k = 0; k < 3; ++k) {
                d.pos[i][k] = (p.a[k] + p.b[k]) * .5f;
                dir[k] = p.b[k] - p.a[k];
                len += dir[k] * dir[k];
            }
            if (p.shape == HRP_SHAPE_BOX) std::memcpy(d.axis[i], p.boxAxis, sizeof(d.axis[i]));
            else {
                len = std::sqrt(len);
                for (float &v : dir) v = len > 1e-6f ? v / len : 0;
                FromY(dir, d.axis[i]);
            }
        }
        return h + 1;
    }
    return 0;
}
void HRP_DestroyRagdoll(int h) { if (h > 0 && h <= 64) dolls[h-1].used = false; }
void HRP_RagdollPose(int h, float *pos, float *axis) {
    const Doll &d = dolls[h-1];
    for (int i = 0; i < d.count; ++i) {
        std::memcpy(pos + i*3, d.pos[i], sizeof(d.pos[i]));
        std::memcpy(axis + i*9, d.axis[i], sizeof(d.axis[i]));
    }
}
void HRP_RagdollMove(int h, const float *delta) {
    Doll &d = dolls[h-1];
    for (int i = 0; i < d.count; ++i) for (int k = 0; k < 3; ++k) d.pos[i][k] += delta[k];
}
void HRP_RagdollSetPose(int h, const float *pos, const float *axis) {
    Doll &d = dolls[h-1];
    for (int i = 0; i < d.count; ++i) {
        std::memcpy(d.pos[i], pos + i*3, sizeof(d.pos[i]));
        std::memcpy(d.axis[i], axis + i*9, sizeof(d.axis[i]));
    }
}
int HRP_RagdollAwake(int) { return 1; }
int HRP_RayCast(const float *, const float *end, float *fraction, float *endpos) {
    *fraction = 1; std::memcpy(endpos, end, sizeof(float) * 3); return 0;
}
void HRP_Stats(int *b, int *a, int *h, int *t) { *b = *a = *h = 0; *t = 1; }
void HRP_BeginWorld() { }
void HRP_AddWorldHull(const float *points, int numPoints) { }
void HRP_AddWorldTriangle(const float *a, const float *b, const float *c) { }
void HRP_EndWorld() { }
int HRP_CreateMover() { return 0; }
void HRP_MoverAddHull(int mover, const float *points, int numPoints) { }
int HRP_MoverFinish(int mover) { return 0; }
void HRP_MoverPlace(int mover, const float *origin, const float *axis, int teleport) { }
void HRP_MoverHide(int mover) { }
void HRP_DestroyMover(int mover) { }
int HRP_AddStatic(const float *tris, int numTris) { return 0; }
void HRP_RemoveStatic(int piece) { }
void HRP_RagdollAddVelocity(int rd, int part, const float *vel) { }
void HRP_RagdollAddVelocityAt(int rd, int part, const float *vel, const float *point) { }
void HRP_RagdollSleep(int rd) { }
void HRP_RagdollWake(int rd) { }
void HRP_RagdollGrab(int rd, int part, const float *point) { }
void HRP_RagdollGrabMove(int rd, const float *target, float maxSpeed) { }
void HRP_RagdollRelease(int rd) { }
void HRP_RagdollDrive(int rd, const float *axis, const float *strength, float blend) { }
void HRP_RagdollSupport(int rd, float upright, float lift, float maxDrift, const float *up) { }
void HRP_RagdollScaleVelocity(int rd, float k) { }
void HRP_RagdollGravity(int rd, float k) { }
void HRP_RagdollLegPush(int rd, int footL, int footR, float shareL, float shareR) { }
void HRP_RagdollPin(int rd, const float *pos, const float *axis, float omega) { }
void HRP_RagdollTone(int rd, const float *hz, const float *torque) { }
void HRP_RagdollSelfCollide(int rd, int on) { }
void HRP_RagdollCatch(int rd, float z, float slack, float tiltDeg) { }
void HRP_RagdollPartVelocity(int rd, int part, const float *point, float *vel) { }
float HRP_RagdollPartMass(int rd, int part) { return 0; }
void HRP_Step(float seconds, float gravity) { }
}
