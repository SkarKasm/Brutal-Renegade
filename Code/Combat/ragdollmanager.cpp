// Copyright (C) 2026 Brutal Renegade contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Death ragdolls on HitReact (Code/HitReact), shared by flatscreen and VR, single player only.
// HitReact decides what a dying soldier does from where he was hit: a gut-shot man doubles
// over and fights for his feet, a chest shot reels, a shot leg gives under him; then he goes
// down, breaks his fall, writhes with fading gasps and goes limp. Headshots drop limp at once,
// blasts throw him limp. Cosmetic only: the soldier's game logic, damage and saves are untouched.
#include "../HitReact/hitreact.h"
#include "hitreact_rig.h"
#include "ragdollmanager.h"
#include "soldier.h"
#include "combat.h"
#include "gametype.h"
#include "humanphys.h"
#include "damage.h"
#include "goremanager.h"
#include "gameobjmanager.h"
#include "pscene.h"
#include "phys.h"
#include "mesh.h"
#include "meshmdl.h"
#include "hlod.h"
#include "htree.h"
#include "rendobj.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace HitReactRig;

constexpr int MaxBodies = 32;
constexpr float StepSeconds = .008f;        // HitReact's tuning: 8 ms physics steps (realWeights)
constexpr int MaxStepsPerFrame = 4;         // after a hitch, catch up at most this much
constexpr float Gravity = 10.16f;           // 400 in/s^2, what HitReact's reactions are tuned for
constexpr float ShotSpeed = 7.62f;          // m/s a bullet gives the part it hits (300 in/s)
constexpr float KillPush = 2.8f;            // m/s a dying man falls away from his killer (110 in/s)
constexpr float BlastSpeed = 11.4f;         // m/s a blast throws at its centre (450 in/s)
constexpr float BlastRadius = 7.6f;         // m (300 in)

bool enabled = false;
FILE *logFile = NULL;
int clockMs = 0;
float stepAccumulator = 0;
float shotScale = 1;
int logged = 0;

struct Entry {
    int id = 0;
    RenderObjClass *model = NULL;
    bool used = false;
    int bone[BoneCount] = {};
    int segment[BoneCount] = {};
    float bone0Axis[BoneCount][9] = {};
    float bone0Pos[BoneCount][3] = {};
};
Entry entries[MaxBodies];
// Static storage: zero before first use and never moved, as HitReact requires.
hrBody_t bodies[MaxBodies];

void Log(const char *text) {
    if (!logFile) return;
    fputs(text, logFile);
    if (!*text || text[strlen(text) - 1] != '\n') fputc('\n', logFile);
    fflush(logFile);
}

void Print(const char *text) { Log(text); }

Matrix3D Transform(const float *position, const float *axes) {
    Matrix3D result(1);
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) result[row][column] = axes[column * 3 + row];
    }
    result.Set_Translation(Vector3(position[0], position[1], position[2]));
    return result;
}

void Axes(const Matrix3D &transform, float *axes) {
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) axes[column * 3 + row] = transform[row][column];
    }
}

float IniFloat(const char *path, const char *key, float fallback) {
    char text[32];
    GetPrivateProfileStringA("Ragdolls", key, "", text, sizeof(text), path);
    char *end = NULL;
    const double value = strtod(text, &end);
    return end != text ? static_cast<float>(value) : fallback;
}

void AddTerrain(RenderObjClass *object) {
    if (!object) return;
    if (object->Class_ID() == RenderObjClass::CLASSID_MESH &&
        (object->Get_Collision_Type() & COLLISION_TYPE_PHYSICAL)) {
        MeshModelClass *mesh = static_cast<MeshClass *>(object)->Peek_Model();
        const Vector3 *vertices = mesh->Get_Vertex_Array();
        const TriIndex *triangles = mesh->Get_Polygon_Array();
        const Matrix3D &transform = object->Get_Transform();
        for (int i = 0; i < mesh->Get_Polygon_Count(); ++i) {
            Vector3 a, b, c;
            Matrix3D::Transform_Vector(transform, vertices[triangles[i][0]], &a);
            Matrix3D::Transform_Vector(transform, vertices[triangles[i][1]], &b);
            Matrix3D::Transform_Vector(transform, vertices[triangles[i][2]], &c);
            if (Vector3::Cross_Product(b-a, c-a).Length2() > .00000001f)
                HRP_AddWorldTriangle(&a.X, &b.X, &c.X);
        }
    }
    if (object->Class_ID() == RenderObjClass::CLASSID_HLOD) {
        HLodClass *lod = static_cast<HLodClass *>(object);
        const int detail = lod->Get_Lod_Count() - 1;
        if (detail >= 0) {
            for (int i = 0; i < lod->Get_Lod_Model_Count(detail); ++i)
                AddTerrain(lod->Peek_Lod_Model(detail, i));
        }
        for (int i = 0; i < lod->Get_Additional_Model_Count(); ++i)
            AddTerrain(lod->Peek_Additional_Model(i));
        return;
    }
    for (int i = 0; i < object->Get_Num_Sub_Objects(); ++i) {
        RenderObjClass *child = object->Get_Sub_Object(i);
        AddTerrain(child);
        if (child) child->Release_Ref();
    }
}

int Index(const Entry &entry) { return static_cast<int>(&entry - entries); }

void RemoveEntry(Entry &entry) {
    if (!entry.used) return;
    for (int b = 0; b < BoneCount; ++b) {
        if (entry.bone[b] > 0) entry.model->Release_Bone(entry.bone[b]);
    }
    HR_BodyFree(&bodies[Index(entry)]);
    memset(&bodies[Index(entry)], 0, sizeof(hrBody_t));
    entry.model->Release_Ref();
    entry = Entry{};
}

Entry *Find(int id) {
    for (Entry &entry : entries) if (entry.used && entry.id == id) return &entry;
    return NULL;
}

void Origin(RenderObjClass *model, float *origin) {
    const Vector3 at = model->Get_Transform().Get_Translation();
    origin[0] = at.X; origin[1] = at.Y; origin[2] = at.Z;
}

void Skin(Entry &entry) {
    const hrBody_t &body = bodies[Index(entry)];
    Matrix3D inverse;
    entry.model->Get_Transform().Get_Orthogonal_Inverse(inverse);
    for (int b = 0; b < BoneCount; ++b) {
        if (entry.bone[b] <= 0) continue;
        float axis[9], pos[3];
        SkinBone(body, entry.segment[b], entry.bone0Axis[b], entry.bone0Pos[b], axis, pos);
        Matrix3D relative;
        Matrix3D::Multiply(inverse, Transform(pos, axis), &relative);
        entry.model->Control_Bone_Root_Relative(entry.bone[b], relative);
    }
}

// A HitReact body from the soldier's current (animated) pose. push: away from the killer.
Entry *Create(SoldierGameObj *soldier, const Vector3 &shotDirection) {
    Entry *entry = NULL;
    for (Entry &candidate : entries) {
        if (!candidate.used) { entry = &candidate; break; }
    }
    if (!entry) return NULL;
    RenderObjClass *model = soldier->Peek_Model();
    if (!model || !model->Get_HTree()) return NULL;

    Skeleton skeleton = {};
    for (int b = 0; b < BoneCount; ++b) {
        const int index = model->Get_Bone_Index(BoneName(b));
        if (index <= 0) continue;
        const Vector3 p = model->Get_Bone_Transform(index).Get_Translation();
        skeleton.has[b] = true;
        skeleton.pos[b][0] = p.X; skeleton.pos[b][1] = p.Y; skeleton.pos[b][2] = p.Z;
    }
    float points[HR_P_COUNT][3];
    unsigned char has[HR_P_COUNT];
    if (!Points(skeleton, points, has)) {
        Log("Ragdoll skipped: the model lacks the pelvis, spine, neck, head, shoulder or hip bones.");
        return NULL;
    }
    Vector3 velocity(0, 0, 0);
    if (soldier->Peek_Human_Phys()) soldier->Peek_Human_Phys()->Get_Velocity(&velocity);
    const float vel[3] = { velocity.X, velocity.Y, velocity.Z };
    float push[3] = { shotDirection.X, shotDirection.Y, 0 };
    const float horizontal = sqrtf(push[0] * push[0] + push[1] * push[1]);
    if (horizontal > 1e-4f) { push[0] *= KillPush / horizontal; push[1] *= KillPush / horizontal; }
    else push[0] = push[1] = 0;
    float origin[3];
    Origin(model, origin);

    hrBody_t &body = bodies[Index(*entry)];
    HR_BodySetSkeleton(&body, entry, soldier->Get_ID(), points[0], has, NULL, vel, push, origin);
    if (!HR_BodyBuild(&body, 1)) {
        HR_BodyFree(&body);
        memset(&body, 0, sizeof(body));
        Log("Ragdoll skipped: HitReact could not build the body.");
        return NULL;
    }
    HR_BodyReadPose(&body);
    entry->used = true;
    entry->id = soldier->Get_ID();
    entry->model = model;
    model->Add_Ref();
    for (int b = 0; b < BoneCount; ++b) {
        if (!skeleton.has[b]) continue;
        entry->bone[b] = model->Get_Bone_Index(BoneName(b));
        entry->segment[b] = BoneSegment(skeleton, b);
        const Matrix3D &transform = model->Get_Bone_Transform(entry->bone[b]);
        Axes(transform, entry->bone0Axis[b]);
        memcpy(entry->bone0Pos[b], skeleton.pos[b], sizeof(entry->bone0Pos[b]));
    }
    // The physics owns these bones from now until the corpse goes (released in RemoveEntry).
    for (int b = 0; b < BoneCount; ++b) {
        if (entry->bone[b] > 0) model->Capture_Bone(entry->bone[b]);
    }
    Skin(*entry);
    return entry;
}

// The part a hit box names (W3D collision boxes carry the bone names).
int HitPart(const hrBody_t &body, const char *box) {
    int segment = HR_S_CHEST;
    if (box) {
        if (strstr(box,"HEAD") || strstr(box,"NECK")) segment = HR_S_HEAD;
        else if (strstr(box,"L UPPERARM")) segment = HR_S_LUPPER;
        else if (strstr(box,"L FOREARM")) segment = HR_S_LFORE;
        else if (strstr(box,"L HAND")) segment = HR_S_LHAND;
        else if (strstr(box,"R UPPERARM")) segment = HR_S_RUPPER;
        else if (strstr(box,"R FOREARM")) segment = HR_S_RFORE;
        else if (strstr(box,"R HAND")) segment = HR_S_RHAND;
        else if (strstr(box,"L THIGH")) segment = HR_S_LTHIGH;
        else if (strstr(box,"L CALF")) segment = HR_S_LCALF;
        else if (strstr(box,"L FOOT")) segment = HR_S_LFOOT;
        else if (strstr(box,"R THIGH")) segment = HR_S_RTHIGH;
        else if (strstr(box,"R CALF")) segment = HR_S_RCALF;
        else if (strstr(box,"R FOOT")) segment = HR_S_RFOOT;
        else if (strstr(box,"PELVIS") || strstr(box,"ABDOMEN")) segment = HR_S_TORSO;
    }
    return body.segPart[segment];
}

void Report(const Entry &entry, const char *what) {
    if (!logFile || logged >= 400) return;
    ++logged;
    const hrBody_t &body = bodies[Index(entry)];
    static const char *const regions[] = { "limp", "gut shot", "chest shot", "arm shot", "leg shot" };
    fprintf(logFile, "Soldier %d, %d parts: %s%s\n", entry.id, body.numParts,
            what ? what : (body.euRegion >= 0 && body.euRegion <= 4 ? regions[body.euRegion] : "shot"),
            body.active ? ", fighting for his feet" : "");
    fflush(logFile);
}
}

RagdollManager::BulletImpact *RagdollManager::CurrentImpact = NULL;

RagdollManager::BulletImpact::BulletImpact(SoldierGameObj *victim, const OffenseObjectClass &damage,
    const Vector3 &velocity, const Vector3 &contact)
    : previous(CurrentImpact), soldier(victim), offense(&damage), consumed(false) {
    for (int axis = 0; axis < 3; ++axis) { point[axis] = contact[axis]; direction[axis] = velocity[axis]; }
    CurrentImpact = this;
}

RagdollManager::BulletImpact::~BulletImpact() {
    CurrentImpact = previous;
}

void RagdollManager::Load_Level() {
    Unload_Level();
    if (!IS_SOLOPLAY || !COMBAT_SCENE) return;
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, sizeof(path));
    char *slash = strrchr(path, '\\');
    if (!slash || slash - path + 1 + 12 >= MAX_PATH) return;
    strcpy(slash + 1, "ragdoll.ini");
    if (!GetPrivateProfileIntA("Ragdolls", "Enabled", 0, path)) return;
    hrOptions_t options;
    options.gravity = Gravity;
    options.active = 1;
    options.euphoria = GetPrivateProfileIntA("Ragdolls", "DyingReactions", 1, path) != 0;
    options.strength = WWMath::Clamp(IniFloat(path, "Strength", 1.f), 0.f, 3.f);
    options.maxActive = GetPrivateProfileIntA("Ragdolls", "MaxFighting", 12, path);
    options.debug = GetPrivateProfileIntA("Ragdolls", "Debug", 0, path) != 0;
    shotScale = WWMath::Clamp(IniFloat(path, "ShotForce", 1.f), 0.f, 4.f);
    strcpy(slash + 1, "ragdoll.log");
    logFile = fopen(path, "w");

    HR_SetHostSpace(0.0254f, 0);        // Renegade: metres, Z up
    if (!HRP_Init(Print)) { Log("HitReact physics could not start."); return; }
    hrHost_t host;
    memset(&host, 0, sizeof(host));
    host.print = Print;                 // (no trace: HitReact traces the level it is given)
    HR_SetHost(&host);
    HR_SetOptions(&options);
    clockMs = 0;
    stepAccumulator = 0;
    logged = 0;
    HR_SetTime(clockMs);

    HRP_BeginWorld();
    RefPhysListIterator iterator = COMBAT_SCENE->Get_Static_Object_Iterator();
    for (iterator.First(); !iterator.Is_Done(); iterator.Next()) AddTerrain(iterator.Peek_Obj()->Peek_Model());
    HRP_EndWorld();
    int physicsBodies, active, hulls, triangles;
    HRP_Stats(&physicsBodies, &active, &hulls, &triangles);
    if (!triangles) {
        Log("No physical terrain triangles were exported; retaining native corpse animation.");
        HRP_Shutdown();
        return;
    }
    enabled = true;
    if (logFile) {
        fprintf(logFile, "HitReact %d: %d level collision triangles. Dying reactions %s, strength %.2f, "
                "at most %d fighting at once, shot force %.2f.\n", HR_VERSION, triangles,
                options.euphoria ? "on" : "off", options.strength, options.maxActive, shotScale);
        fflush(logFile);
    }
}

void RagdollManager::Unload_Level() {
    for (Entry &entry : entries) RemoveEntry(entry);
    if (enabled || HRP_Active()) HRP_Shutdown();
    enabled = false;
    if (logFile) fclose(logFile);
    logFile = NULL;
}

void RagdollManager::Remove(SoldierGameObj *soldier) {
    if (!soldier) return;
    Entry *entry = Find(soldier->Get_ID());
    if (entry) RemoveEntry(*entry);
}

void RagdollManager::Damaged(SoldierGameObj *soldier, const OffenseObjectClass &damage,
    const Vector3 &direction, const char *box, float before, float after) {
    if (!enabled || !IS_SOLOPLAY || !soldier || soldier == COMBAT_STAR ||
        after > 0 || damage.Get_Damage() <= 0) return;
    const ArmorWarheadManager::SpecialDamageType type = ArmorWarheadManager::Get_Special_Damage_Type(damage.Get_Warhead());
    if (type == ArmorWarheadManager::SPECIAL_DAMAGE_TYPE_CHEM ||
        type == ArmorWarheadManager::SPECIAL_DAMAGE_TYPE_CNC_CHEM || GoreManager::Keep_Chemical_Corpse(soldier)) {
        Remove(soldier);
        return;
    }

    // Where and which way the hit went: the projectile's own contact when there is one.
    Vector3 dir = direction, point;
    bool exact = false;
    BulletImpact *impact = CurrentImpact;
    if (impact && !impact->consumed && impact->soldier == soldier && impact->offense == &damage) {
        impact->consumed = true;
        dir = Vector3(impact->direction[0], impact->direction[1], impact->direction[2]);
        point = Vector3(impact->point[0], impact->point[1], impact->point[2]);
        exact = true;
    }
    if (dir.Length2() > .000001f) dir.Normalize();

    const bool killing = before > 0;
    Entry *entry = Find(soldier->Get_ID());
    const bool fresh = !entry;
    if (!entry) entry = Create(soldier, killing && !damage.ExplosionDamage ? dir : Vector3(0, 0, 0));
    if (!entry) return;
    hrBody_t &body = bodies[Index(*entry)];
    if (!exact) {
        // No projectile contact (splash, a beam): the middle of the part the box names.
        float p[3];
        HR_GetPart(&body, HitPart(body, box), p, NULL);
        point = Vector3(p[0], p[1], p[2]);
    }
    const float strength = WWMath::Clamp(.75f + damage.Get_Damage() / 200.f, .75f, 1.6f) * shotScale;
    const float hit[3] = { point.X, point.Y, point.Z };
    const float velocity[3] = { dir.X * ShotSpeed * strength, dir.Y * ShotSpeed * strength, dir.Z * ShotSpeed * strength };
    const bool headshot = box && (strstr(box, "HEAD") || strstr(box, "NECK"));

    if (damage.ExplosionDamage) {
        // Thrown from a point behind the hit, along the blast's direction.
        const float from[3] = { point.X - dir.X, point.Y - dir.Y, point.Z - dir.Z - .3f };
        body.blasted = 1;
        HR_BodyBlast(&body, from, BlastRadius, BlastSpeed * WWMath::Clamp(damage.Get_Damage() / 100.f, .5f, 1.5f) * shotScale);
        if (killing || fresh) { HR_Die(&body, -1, NULL); Report(*entry, "blast: thrown limp"); }
        return;
    }
    int part = HR_BodyShot(&body, hit, velocity);
    if (headshot && body.segValid[HR_S_HEAD]) part = body.segPart[HR_S_HEAD];
    if (killing) {
        HR_Die(&body, part, headshot ? NULL : hit);
        Report(*entry, headshot ? "headshot: limp" : NULL);
    } else if (fresh) {
        // A corpse that had no body yet (a loaded game): limp, carried by the shot.
        body.blasted = 1;
        HR_Die(&body, -1, NULL);
        Report(*entry, "corpse shot: limp");
    }
}

void RagdollManager::Update(float seconds) {
    if (!enabled || !IS_SOLOPLAY || CombatManager::Is_Game_Paused()) return;
    if (!(seconds > 0)) return;
    clockMs += static_cast<int>(seconds * 1000.f + .5f);
    HR_SetTime(clockMs);
    for (Entry &entry : entries) {
        if (!entry.used) continue;
        PhysicalGameObj *object = GameObjManager::Find_PhysicalGameObj(entry.id);
        if (!object || object->Peek_Model() != entry.model || object->Get_Defense_Object()->Get_Health() > 0) {
            RemoveEntry(entry);
            continue;
        }
        hrBody_t &body = bodies[Index(entry)];
        float origin[3];
        Origin(entry.model, origin);
        bool hidden[BoneCount] = {};
        for (int b = 0; b < BoneCount; ++b)
            hidden[b] = entry.bone[b] > 0 && entry.model->Is_Bone_Skin_Hidden(entry.bone[b]);
        HR_Settle(&body, 0, origin);
        if (HR_Frame(&body, origin, 0, NULL, LimbsOff(hidden), hidden[Head])) Skin(entry);
    }
    // Fixed 8 ms steps, with bounded catch-up so a slow frame cannot snowball.
    stepAccumulator += seconds;
    if (stepAccumulator > StepSeconds * MaxStepsPerFrame) stepAccumulator = StepSeconds * MaxStepsPerFrame;
    while (stepAccumulator >= StepSeconds) {
        HRP_Step(StepSeconds, Gravity);
        stepAccumulator -= StepSeconds;
    }
}
