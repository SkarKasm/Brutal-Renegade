// SPDX-License-Identifier: GPL-3.0-or-later
// Exit wounds with torn flesh pushed outward (EVERTED cells), on a torso-sized block:
// where the crown grows, that the hole stays open, that it is drawn as flesh
// standing out of the skin, carries the skin's bone, survives compaction, and
// that blind wounds and a second shot behave.
//   g++ -std=c++17 exit_crown_check.cpp gorecore.cpp
#include "gorecore.h"
#include <cstdio>
#include <cmath>

using namespace gore;
static int failures;
static void Check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++failures; }

// A closed box from lo to hi, its vertices on bone 3 (left half) / 5 (right half).
static Body Box(V3 lo, V3 hi) {
    Body b;
    for (int k = 0; k < 8; ++k) {
        b.pos.push_back({k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z});
        b.bone.push_back(k & 2 ? 5 : 3);
    }
    const uint32_t f[12][3] = {{0,2,1},{1,2,3},{4,5,6},{5,7,6},{0,1,4},{1,5,4},{2,6,3},{3,6,7},{0,4,2},{2,4,6},{1,3,5},{3,7,5}};
    for (auto &t : f) b.idx.insert(b.idx.end(), {t[0], t[1], t[2]});
    return b;
}

static int Count(const VoxelBody &vb, uint8_t s) { int n = 0; for (auto c : vb.state) n += c == s; return n; }

int main() {
    // 30 cm deep (x), 36 cm wide (y), 50 cm tall (z): a chest. Shot along +x through the middle.
    VoxelBody tmpl;
    Check(tmpl.build(Box({0, 0, 0}, {.30f, .36f, .50f}), .01f), "the chest voxelizes");
    VoxelBody vb; vb.copyStateFrom(tmpl);
    const float rin = .018f, rout = .036f;
    Wound w = vb.carve({-.2f, .10f, .25f}, {1, 0, 0}, rin, rout, 5.0f);
    std::printf("carved %d, exited %d, exit %.3f %.3f %.3f, everted %d\n", w.cellsRemoved, w.exited, w.exitPoint.x, w.exitPoint.y, w.exitPoint.z, w.evertedCells);
    Check(w.exited && std::fabs(w.exitPoint.x - .30f) < .02f, "through and through, leaving at the back");
    Check(w.evertedCells > 20 && Count(vb, EVERTED) == w.evertedCells, "torn flesh is pushed out around the exit");

    // Where it is: just outside the back, around the hole, never inside the tunnel or at the entry.
    bool outside = true, ringed = true, entrySide = false, open = true, boned = true;
    float tallest = 0;
    for (int z = 0; z < vb.nz; ++z) for (int y = 0; y < vb.ny; ++y) for (int x = 0; x < vb.nx; ++x) {
        const int i = vb.id(x, y, z);
        if (vb.state[i] != EVERTED) continue;
        const V3 p = vb.centre(x, y, z);
        const float rr = std::sqrt((p.y - .10f) * (p.y - .10f) + (p.z - .25f) * (p.z - .25f));
        outside &= p.x > .30f;
        ringed &= rr >= rout * .8f && rr <= rout * 2.f + .02f;
        entrySide |= p.x < .15f;
        tallest = std::fmax(tallest, p.x - .30f);
        boned &= vb.boneAt(i) == 3;      // y = 0.10 is the left half of the block
    }
    // the hole's axis, just past the back: still open air
    for (float x = .305f; x < .33f; x += .01f) {
        int X = (int)std::floor((x - vb.origin.x) / vb.cell), Y = (int)std::floor((.10f - vb.origin.y) / vb.cell), Z = (int)std::floor((.25f - vb.origin.z) / vb.cell);
        open &= vb.state[vb.id(X, Y, Z)] != EVERTED;
    }
    int layers[6] = {};
    for (int z = 0; z < vb.nz; ++z) for (int y = 0; y < vb.ny; ++y) for (int x = 0; x < vb.nx; ++x)
        if (vb.state[vb.id(x, y, z)] == EVERTED) { int l = (int)std::floor((vb.centre(x, y, z).x - .30f) / .01f); if (l >= 0 && l < 6) ++layers[l]; }
    std::printf("crown stands up to %.3f m out of the back; cells per 1 cm layer: %d %d %d %d %d\n", tallest, layers[0], layers[1], layers[2], layers[3], layers[4]);
    Check(outside && !entrySide, "the crown is outside the back, nothing at the entry");
    Check(ringed, "it rings the hole, from the rim to the torn edge");
    Check(open, "the hole itself stays open");
    Check(tallest >= .0145f && tallest <= .045f, "petals stand 1.5 to 4.5 cm proud of the skin");
    Check(boned, "each piece of torn flesh moves with the bone of the skin it came from");

    // Drawn as flesh: the wound layer has faces out there, facing away from the body.
    Mesh flesh = vb.remesh(true);
    int out = 0, outward = 0;
    for (size_t t = 0; t < flesh.idx.size(); t += 3) {
        V3 c = (flesh.pos[flesh.idx[t]] + flesh.pos[flesh.idx[t + 1]] + flesh.pos[flesh.idx[t + 2]]) * (1.f / 3);
        if (c.x <= .31f) continue;
        ++out;
        V3 n = cross(flesh.pos[flesh.idx[t + 1]] - flesh.pos[flesh.idx[t]], flesh.pos[flesh.idx[t + 2]] - flesh.pos[flesh.idx[t]]);
        outward += n.x > 0;
    }
    int wound = 0, shallow = 0;
    for (size_t i = 0; i < flesh.pos.size(); ++i) if (flesh.pos[i].x > .31f) { wound += flesh.wound[i]; shallow += flesh.depthCm[i] == 0; }
    std::printf("flesh faces outside the back %d (%d facing out)\n", out, outward);
    Check(out > 30 && outward > out / 3, "the crown is drawn as wound flesh standing out of the back");
    Check(wound > 0 && shallow > 0, "coloured as fresh flesh at the surface, flagged as wound");

    // Survives compaction (the host keeps the list and puts it back).
    const int before = Count(vb, EVERTED);
    auto kept = vb.takeEverted();
    VoxelBody again; again.copyStateFrom(tmpl);
    again.restoreEverted(kept);
    Check(Count(again, EVERTED) == before, "the crown survives the body being compacted and restored");

    // A piece copied from the body keeps it; crumbs of torn flesh vanish without leaving holes.
    VoxelBody piece; piece.copyStateFrom(vb);
    Check(Count(piece, EVERTED) == before && piece.everted().size() == vb.everted().size(), "a piece copied from the body keeps its crown and bones");
    const int carvedBefore = Count(vb, CARVED);
    vb.pieces(40);
    Check(Count(vb, CARVED) == carvedBefore, "sorting pieces never turns torn flesh into holes");

    // A blind wound (not enough energy to exit) pushes nothing out.
    VoxelBody blind; blind.copyStateFrom(tmpl);
    Wound b = blind.carve({-.2f, .25f, .25f}, {1, 0, 0}, rin, rout, .08f);
    Check(!b.exited && b.evertedCells == 0 && Count(blind, EVERTED) == 0, "a bullet that stays inside makes no exit crown");

    // Turned off: evertScale 0.
    VoxelBody plain; plain.copyStateFrom(tmpl);
    Wound pw = plain.carve({-.2f, .10f, .25f}, {1, 0, 0}, rin, rout, 5.0f, nullptr, 0.f);
    Check(pw.exited && Count(plain, EVERTED) == 0, "evertScale 0 keeps a plain exit hole");

    // Shot again from behind through the crown: those cells are carved like flesh.
    VoxelBody twice; twice.copyStateFrom(tmpl);
    twice.carve({-.2f, .10f, .25f}, {1, 0, 0}, rin, rout, 5.0f);
    const int crown = Count(twice, EVERTED);
    twice.carve({.6f, .10f, .25f}, {-1, 0, 0}, rin, rout, 5.0f);
    Check(Count(twice, EVERTED) < crown + 200 && twice.everted().size() == (size_t)Count(twice, EVERTED),
          "a second shot back through the crown carves it and keeps the bone list exact");

    // Oblique exit: still only on the exit side.
    VoxelBody slant; slant.copyStateFrom(tmpl);
    Wound sw = slant.carve({-.2f, .05f, .10f}, norm(V3{1, .3f, .4f}), rin, rout, 5.0f);
    bool behind = true;
    for (int z = 0; z < slant.nz; ++z) for (int y = 0; y < slant.ny; ++y) for (int x = 0; x < slant.nx; ++x) {
        if (slant.state[slant.id(x, y, z)] != EVERTED) continue;
        V3 p = slant.centre(x, y, z);
        behind &= dot(p - sw.exitPoint, norm(V3{1, .3f, .4f})) > -.05f && len(p - sw.exitPoint) < .12f;
    }
    std::printf("oblique: exited %d, everted %d\n", sw.exited, sw.evertedCells);
    Check(sw.exited && sw.evertedCells > 0 && behind, "an oblique exit grows its crown only around where it left");
    // gore.ini ExitWoundFlesh: the global scale, 0 = off, bigger = more.
    SetExitCrownScale(0);
    VoxelBody off; off.copyStateFrom(tmpl);
    off.carve({-.2f, .10f, .25f}, {1, 0, 0}, rin, rout, 5.0f);
    SetExitCrownScale(1.6f);
    VoxelBody big; big.copyStateFrom(tmpl);
    Wound bw = big.carve({-.2f, .10f, .25f}, {1, 0, 0}, rin, rout, 5.0f);
    SetExitCrownScale(1);
    Check(Count(off, EVERTED) == 0 && bw.evertedCells > w.evertedCells, "ExitWoundFlesh 0 turns crowns off; larger values grow them");
    return failures ? 1 : 0;
}
