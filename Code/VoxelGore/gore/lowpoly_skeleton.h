// The anatomical gore skeleton: "Lowpoly Skeleton by 606tom" (RenderHub) fitted
// into a character's voxel body at load time.
//
// Each bone group of the source model (pelvis + spine + ribcage, skull + jaw,
// femur, tibia/fibula, foot, humerus, radius/ulna, hand) is stretched between
// the character's own joints (femur from hip to knee, skull and jaw on the head
// bone, ...). Only flesh cells at least `margin` under the skin become BONE, so
// a bone can never reach the skin; where the flesh is too thin the group is
// slimmed (down to 50 %) and whatever still does not fit is left out.
#pragma once
#include "gorecore.h"
#include <string>

namespace gore {
namespace skeleton {

// True when the bone data was compiled in (lowpoly_skeleton_data.inc present).
bool Available();

// A standard Renegade biped (Character Studio "C ..." bones), rest pose, metres.
// owner* are the bone indices that carry the limb cells when the body moves.
struct BipedRig {
    V3 pelvis, neck, head;
    V3 thigh[2], calf[2], foot[2], toe[2];          // [0] = left, [1] = right
    V3 upperarm[2], forearm[2], hand[2];
    bool hasToe[2] = {false, false};
    int ownerThigh[2], ownerCalf[2], ownerFoot[2];
    int ownerUpperarm[2], ownerForearm[2], ownerHand[2];
};

struct FitReport {
    int bodyCells = 0;       // cells turned to BONE
    int groups = 0;          // groups that placed any cell
    std::string text;        // one line per group, for the log
};

// Fit the trunk, legs and arms into a body template. Returns false (and
// changes nothing) when the data is missing.
bool FitBody(VoxelBody& vb, const BipedRig& rig, float margin, FitReport* report);

// Fit skull and jaw into a separate rigid head. origin = the head bone's
// pivot (base of the skull), up / forward = the head's axes, top = height of
// the head above origin (m). Cells keep their own owners (head, jaw).
bool FitHead(VoxelBody& vb, V3 origin, V3 up, V3 forward, float top, float margin,
             FitReport* report);

} // namespace skeleton
} // namespace gore
