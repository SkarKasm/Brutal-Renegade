// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the dying-reaction poses against a recording physics layer (no Jolt needed):
// direction of every joint bend, valid rotations, timing, budget and cancellation.
#include "active_ragdoll.h"
#include "human_skeleton.h"
#include "physics_recorder.h"
#include <array>
#include <cmath>
#include <cstdio>

static int failures;
static void Check(bool result, const char *message) {
    std::printf("%s %s\n", result ? "PASS" : "FAIL", message);
    if (!result) ++failures;
}

using Vec = std::array<float, 3>;
[[maybe_unused]] static Vec Add(Vec a, Vec b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
static Vec Sub(Vec a, Vec b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
static float Dot(Vec a, Vec b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

// A body frame: forward, character's left, up. Bones are placed in that frame.
struct Frame { Vec forward, left, up, origin; };
static Vec At(const Frame &f, float x, float y, float z) {
    Vec p = f.origin;
    for (int k = 0; k < 3; ++k) p[k] += f.forward[k]*x + f.left[k]*y + f.up[k]*z;
    return p;
}

static std::array<physPart_t, BRRagdoll::HumanPartCount> Human(const Frame &f) {
    // a = joint, b = next joint (metres): x forward, y character's left, z up.
    const Vec joints[][2] = {
        {At(f,0,0,1.00f),    At(f,0,0,1.20f)},      // pelvis -> spine1
        {At(f,0,0,1.20f),    At(f,0,0,1.55f)},      // spine1 -> neck
        {At(f,0,0,1.60f),    At(f,0,0,1.78f)},      // head
        {At(f,0,.2f,1.50f),  At(f,0,.2f,1.22f)},    // left upper arm
        {At(f,0,.2f,1.22f),  At(f,0,.2f,.97f)},     // left forearm
        {At(f,0,-.2f,1.50f), At(f,0,-.2f,1.22f)},   // right upper arm
        {At(f,0,-.2f,1.22f), At(f,0,-.2f,.97f)},    // right forearm
        {At(f,0,.1f,.95f),   At(f,0,.1f,.50f)},     // left thigh
        {At(f,0,.1f,.50f),   At(f,0,.1f,.06f)},     // left calf
        {At(f,0,-.1f,.95f),  At(f,0,-.1f,.50f)},    // right thigh
        {At(f,0,-.1f,.50f),  At(f,0,-.1f,.06f)},    // right calf
    };
    std::array<physPart_t, BRRagdoll::HumanPartCount> parts{};
    for (int i = 0; i < BRRagdoll::HumanPartCount; ++i) {
        physPart_t &p = parts[i];
        p.parent = BRRagdoll::HumanSegments[i].parent;
        p.shape = PHYS_SHAPE_CAPSULE;
        p.radius = BRRagdoll::HumanSegments[i].radius;
        p.mass = BRRagdoll::HumanSegments[i].mass;
        p.joint = p.parent < 0 ? PHYS_JOINT_NONE : PHYS_JOINT_SWINGTWIST;
        for (int k = 0; k < 3; ++k) { p.a[k] = joints[i][0][k]; p.b[k] = joints[i][1][k]; }
    }
    return parts;
}

static Vec Direction(const float *axes, int part) {     // capsule axis, joint to next joint
    return { axes[part*9+3], axes[part*9+4], axes[part*9+5] };
}

static bool Orthonormal(const float *axes, int count) {
    for (int i = 0; i < count; ++i) {
        for (int a = 0; a < 3; ++a) {
            for (int b = 0; b < 3; ++b) {
                float d = 0;
                for (int k = 0; k < 3; ++k) d += axes[i*9+a*3+k] * axes[i*9+b*3+k];
                if (!std::isfinite(d) || std::fabs(d - (a == b)) > 1e-3f) return false;
            }
        }
    }
    return true;
}

static void Run(BRRagdoll::World &world, float seconds) {
    for (float t = 0; t < seconds; t += 1.f/60.f) world.Advance(1.f/60.f);
}

enum { Pelvis, Spine, Head, LUpper, LFore, RUpper, RFore, LThigh, LCalf, RThigh, RCalf };

static void PoseChecks(const Frame &f, const char *label) {
    using namespace BRRagdoll;
    World world;
    world.Init();
    auto parts = Human(f);
    const auto body = world.Create(parts.data(), HumanPartCount);
    const RecordedRagdoll &r = recordedRagdolls[0];
    world.BeginDeath(body, HitRegion::Abdomen, Spine);
    Run(world, 2.6f + 1.5f);      // past the fall, into the writhe
    char text[160];
    std::snprintf(text, sizeof(text), "%s: gut wound writhes after the fall", label);
    Check(world.Writhing(body) && r.driven, text);
    std::snprintf(text, sizeof(text), "%s: writhe targets are valid rotations", label);
    Check(Orthonormal(r.target, HumanPartCount), text);
    const float *t = r.target;
    const Vec forward = f.forward, left = f.left;
    std::snprintf(text, sizeof(text), "%s: spine curls forward and the chin drops", label);
    Check(Dot(Direction(t, Spine), forward) > .2f && Dot(Direction(t, Head), forward) > Dot(Direction(t, Spine), forward), text);
    std::snprintf(text, sizeof(text), "%s: both knees draw up (hips flex forward)", label);
    Check(Dot(Direction(t, LThigh), forward) > .15f && Dot(Direction(t, RThigh), forward) > .15f, text);
    std::snprintf(text, sizeof(text), "%s: knees bend the right way (feet trail back)", label);
    Check(Dot(Sub(Direction(t, LCalf), Direction(t, LThigh)), forward) < -.1f &&
          Dot(Sub(Direction(t, RCalf), Direction(t, RThigh)), forward) < -.1f, text);
    // Hands: shoulder + upper arm + forearm, relative to the shoulder line, averaged over a second.
    float handForward = 0, leftAcross = 0, rightAcross = 0;
    for (int i = 0; i < 60; ++i) {
        Run(world, 1.f/60.f);
        handForward += Dot(Add(Direction(t, LUpper), Direction(t, LFore)), forward) +
                       Dot(Add(Direction(t, RUpper), Direction(t, RFore)), forward);
        leftAcross += Dot(Add(Direction(t, LUpper), Direction(t, LFore)), left);
        rightAcross += Dot(Add(Direction(t, RUpper), Direction(t, RFore)), left);
    }
    std::snprintf(text, sizeof(text), "%s: both hands come forward and across to the wound", label);
    Check(handForward / 120 > .5f && leftAcross / 60 < -.3f && rightAcross / 60 > .3f, text);
    std::snprintf(text, sizeof(text), "%s: elbows bend forward", label);
    Check(Dot(Sub(Direction(t, LFore), Direction(t, LUpper)), forward) > .1f &&
          Dot(Sub(Direction(t, RFore), Direction(t, RUpper)), forward) > .1f, text);
    float start = r.strength[LThigh];
    world.Shutdown();
    (void)start;
}

int main() {
    using namespace BRRagdoll;
    // Standing, then lying on his back (as most death animations end), then face down.
    PoseChecks({{1,0,0}, {0,1,0}, {0,0,1}, {0,0,0}}, "standing");
    PoseChecks({{0,0,1}, {0,1,0}, {-1,0,0}, {5,2,0}}, "on his back");
    PoseChecks({{0,0,-1}, {0,1,0}, {1,0,0}, {-3,1,0}}, "face down");

    World world;
    world.Init();
    const Frame standing{{1,0,0}, {0,1,0}, {0,0,1}, {0,0,0}};
    auto parts = Human(standing);

    // Strength fades to limp at the end of the writhe.
    auto body = world.Create(parts.data(), HumanPartCount);
    RecordedRagdoll *r = &recordedRagdolls[0];
    world.BeginDeath(body, HitRegion::Chest, Spine);
    Run(world, .9f + .8f);
    const float early = r->strength[LThigh];
    Run(world, 3.f);
    const float later = r->strength[LThigh];
    Check(early > .1f && later < early, "writhing weakens as he dies");
    Run(world, 15.f);
    Check(!world.Writhing(body) && !r->driven && world.ActiveCount() == 0, "writhing ends limp within its time");
    world.Clear();

    // Headshot kills never writhe; a later headshot ends the struggle at once.
    body = world.Create(parts.data(), HumanPartCount);
    world.BeginDeath(body, HitRegion::Head, Head);
    Run(world, 1.f);
    Check(!world.Writhing(body) && world.ActiveCount() == 0, "headshot kill goes limp without writhing");
    world.Clear();
    body = world.Create(parts.data(), HumanPartCount);
    r = &recordedRagdolls[0];
    world.BeginDeath(body, HitRegion::Leg, LThigh);
    Run(world, 2.f + 1.f);
    Check(world.Writhing(body), "leg wound writhes");
    const float dir[] = {1,0,0}, point[] = {0,0,1.7f};
    world.BulletHit(body, Head, dir, point, 30);
    Run(world, 1.f/60.f);
    Check(!world.Writhing(body) && !r->driven, "a shot to the head of a writhing body ends it");
    world.Clear();

    // A body shot again keeps writhing but for less time.
    body = world.Create(parts.data(), HumanPartCount);
    world.BeginDeath(body, HitRegion::Abdomen, Spine);
    Run(world, 3.f);
    world.BulletHit(body, Spine, dir, point, 30);
    Check(world.Writhing(body), "a body shot again still writhes");
    world.Clear();

    // Wound side: a right-leg wound draws the right leg up more than the left on average.
    body = world.Create(parts.data(), HumanPartCount);
    r = &recordedRagdolls[0];
    world.BeginDeath(body, HitRegion::Leg, RCalf);
    Run(world, 2.f);
    float right = 0, leftLeg = 0;
    for (int i = 0; i < 120; ++i) {
        Run(world, 1.f/60.f);
        right += Dot(Direction(r->target, RThigh), standing.forward);
        leftLeg += Dot(Direction(r->target, LThigh), standing.forward);
    }
    Check(right > leftLeg, "the wounded leg is the one drawn up");
    world.Clear();

    // Budget: ten motor-driven corpses; a new death takes over the writher closest to done.
    std::array<World::Handle, 12> many{};
    for (int i = 0; i < 10; ++i) {
        auto p = Human({{1,0,0}, {0,1,0}, {0,0,1}, {float(i * 2), 0, 0}});
        many[i] = world.Create(p.data(), HumanPartCount);
        world.BeginDeath(many[i], HitRegion::Chest, Spine);
    }
    Run(world, 2.f);
    Check(world.ActiveCount() == World::MaxActive && world.WrithingCount() == 10, "ten bodies writhe together");
    auto p = Human({{1,0,0}, {0,1,0}, {0,0,1}, {30, 0, 0}});
    many[10] = world.Create(p.data(), HumanPartCount);
    world.BeginDeath(many[10], HitRegion::Chest, Spine);
    Check(world.ActiveCount() == World::MaxActive && world.WrithingCount() == 9,
          "an eleventh death reacts by retiring one writher");
    Run(world, 1.5f);
    Check(world.Writhing(many[10]), "the newest death writhes");
    world.Clear();

    // Settings: writhing can be switched off.
    World::Settings off;
    off.writhe = false;
    world.Configure(off);
    body = world.Create(parts.data(), HumanPartCount);
    world.BeginDeath(body, HitRegion::Abdomen, Spine);
    Run(world, 3.f);
    Check(!world.Writhing(body) && world.ActiveCount() == 0, "Writhe=0 keeps the plain fall");
    world.Clear();

    // Non-human bodies are unaffected.
    World::Settings on;
    world.Configure(on);
    std::array<physPart_t, 2> pair{};
    for (int i = 0; i < 2; ++i) {
        pair[i] = parts[i];
        pair[i].parent = i - 1;
    }
    body = world.Create(pair.data(), 2);
    world.BeginDeath(body, HitRegion::Abdomen, 1);
    Run(world, 3.f);
    Check(!world.Writhing(body) && world.ActiveCount() == 0, "two-part test bodies keep the original fade");
    world.Shutdown();
    return failures ? 1 : 0;
}
