// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in for physics.cpp that keeps bodies in their starting pose and records the joint
// targets the active ragdoll asks for. It lets the pose logic be checked without Jolt.
#include "physics_recorder.h"
#include <cmath>
#include <cstring>

RecordedRagdoll recordedRagdolls[RecorderMaxRagdolls];
static bool active;

static void FromTo(const float *d, float *axes) {
    // Rotation taking +Y to unit d (Jolt's Quat::sFromTo for capsules), as three columns.
    const float y[3] = {0, 1, 0};
    float c = d[0]*y[0] + d[1]*y[1] + d[2]*y[2];
    float axis[3] = { y[1]*d[2] - y[2]*d[1], y[2]*d[0] - y[0]*d[2], y[0]*d[1] - y[1]*d[0] };
    float s = std::sqrt(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
    if (s < 1e-6f) {
        if (c > 0) { axis[0] = 0; axis[1] = 0; axis[2] = 1; s = 0; }
        else { axis[0] = 0; axis[1] = 0; axis[2] = 1; s = 0; c = -1; }
    } else {
        for (float &v : axis) v /= s;
    }
    const float t = 1 - c, x = axis[0], yy = axis[1], z = axis[2];
    const float r[9] = { t*x*x + c,    t*x*yy + s*z, t*x*z - s*yy,
                         t*x*yy - s*z, t*yy*yy + c,  t*yy*z + s*x,
                         t*x*z + s*yy, t*yy*z - s*x, t*z*z + c };
    std::memcpy(axes, r, sizeof(r));
}

extern "C" {
int Phys_Init(void (*)(const char *)) { active = true; return 1; }
void Phys_Shutdown(void) { active = false; for (auto &r : recordedRagdolls) r = RecordedRagdoll{}; }
int Phys_Active(void) { return active; }
void Phys_BeginWorld(void) {}
void Phys_AddWorldHull(const float *, int) {}
void Phys_AddWorldTriangle(const float *, const float *, const float *) {}
void Phys_EndWorld(void) {}
int Phys_CreateMover(void) { return 0; }
void Phys_MoverAddHull(int, const float *, int) {}
int Phys_MoverFinish(int) { return 0; }
void Phys_MoverPlace(int, const float *, const float *, int) {}
void Phys_MoverHide(int) {}

int Phys_CreateRagdoll(const physPart_t *parts, int count, const unsigned char *) {
    for (int h = 0; h < RecorderMaxRagdolls; ++h) {
        RecordedRagdoll &r = recordedRagdolls[h];
        if (r.inUse) continue;
        r = RecordedRagdoll{};
        r.inUse = true;
        r.count = count;
        for (int i = 0; i < count; ++i) {
            float d[3], length = 0;
            for (int k = 0; k < 3; ++k) {
                d[k] = parts[i].b[k] - parts[i].a[k];
                length += d[k] * d[k];
                r.pos[i*3+k] = (parts[i].a[k] + parts[i].b[k]) * .5f;
            }
            length = std::sqrt(length);
            for (float &v : d) v /= length;
            FromTo(d, r.axes + i * 9);
        }
        return h + 1;
    }
    return 0;
}

void Phys_DestroyRagdoll(int h) { if (h > 0 && h <= RecorderMaxRagdolls) recordedRagdolls[h-1] = RecordedRagdoll{}; }
void Phys_RagdollPose(int h, float *pos, float *axis) {
    const RecordedRagdoll &r = recordedRagdolls[h-1];
    std::memcpy(pos, r.pos, sizeof(float) * 3 * r.count);
    std::memcpy(axis, r.axes, sizeof(float) * 9 * r.count);
}
void Phys_RagdollMove(int, const float *) {}
void Phys_RagdollAddVelocity(int, int, const float *) {}
void Phys_RagdollAddVelocityAt(int, int, const float *, const float *) {}
int Phys_RagdollAwake(int) { return 0; }
void Phys_RagdollSleep(int) {}
void Phys_RagdollWake(int) {}
void Phys_RagdollGrab(int, int, const float *) {}
void Phys_RagdollGrabMove(int, const float *, float) {}
void Phys_RagdollRelease(int) {}
void Phys_RagdollDrive(int h, const float *axis, const float *strength, float) {
    RecordedRagdoll &r = recordedRagdolls[h-1];
    r.driven = axis != nullptr;
    if (axis) std::memcpy(r.target, axis, sizeof(float) * 9 * r.count);
    for (int i = 0; i < r.count; ++i) r.strength[i] = strength ? strength[i] : 0;
}
void Phys_Step(float, float) {}
void Phys_Stats(int *b, int *a, int *h, int *t) { *b = *a = *h = *t = 0; }
}
