// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "physics.h"

constexpr int RecorderMaxRagdolls = 64;

struct RecordedRagdoll {
    bool inUse = false;
    int count = 0;
    float pos[PHYS_MAX_PARTS * 3]{};
    float axes[PHYS_MAX_PARTS * 9]{};
    bool driven = false;                    // last drive held a pose (false: limp)
    float target[PHYS_MAX_PARTS * 9]{};
    float strength[PHYS_MAX_PARTS]{};
};

extern RecordedRagdoll recordedRagdolls[RecorderMaxRagdolls];
