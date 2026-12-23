# HitReact in Brutal Renegade

This folder is HitReact 2026-11-11b with the 2026-11-15 additions (from the Godfather Reborn
port), unchanged. Renegade's side is `Code/Combat/ragdollmanager.cpp` and
`Code/Combat/hitreact_rig.h`.

- Space: `HR_SetHostSpace(0.0254f, 0)` (metres, Z up), gravity 10.16 m/s², 8 ms steps with at most
  four catch-up steps a frame.
- Level: the static physical collision meshes of the level as triangles, at level load.
- Skeleton: the W3D biped bones (`C PELVIS`, `C SPINE`/`SPINE1`/`SPINE2`, `C NECK`, `C HEAD`, and
  clavicle, upper arm, forearm, hand, thigh, calf, foot on each side). The top of the head, hand
  ends and toes are extended from the bones when the model has no bone for them. All found bones
  are captured and skinned from their part every posed frame (README, Skinning).
- Deaths: the projectile's exact contact and direction (`RagdollManager::BulletImpact`) go to
  `HR_BodyShot`, then `HR_Die`. A push of 2.8 m/s away from the shooter. Headshots go limp;
  explosions set `blasted` and use `HR_BodyBlast`. Later hits on a corpse call `HR_BodyShot`.
  Chemical deaths keep their own presentation. The tether origin is the soldier's position.
- Gore: bones the voxel gore hides become `limbsOff` / `headOff`.
- Not wired yet: living stagger (`HR_Stun`, `HR_EV_POSITION`), knockdowns and get-ups, doors and
  lifts as movers, the player's own body.
- Settings: `ragdoll.ini` beside Renegade.exe (copy from this folder). The log is `ragdoll.log`.

Offline check, no Jolt or game: `cmake --build <build> --target hitreact_rig_check`, or
`g++ -std=c++17 -I. test/renegade_rig_check.cpp test/hr_physics_stub.cpp -x c hr_humanoid.c`.
It builds a Renegade-sized body through the real reaction code and checks the 21 points, exact
skinning at rest and when turned, the gore limb bits, and a twelve-second gut-shot death.
