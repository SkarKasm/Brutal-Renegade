Alpha V0.058 makes the killing more physical: soldiers fight and fall by where they were hit, bullets tear out through exit wounds, blood sprays and lands, and the gore now has a real skeleton inside it.

## What's new

- **Death reactions.** Dying soldiers react to where they were hit before going limp: doubled over a gut wound, reeling from a chest shot, hopping on a shot leg. Headshots drop at once and blasts throw bodies. Runs on HitReact with Jolt Physics. Settings are in `ragdoll.ini` (`DyingReactions=0` for plain ragdolls).
- **Exit wounds.** A bullet that goes through pushes torn flesh out around the exit hole. `ExitWoundFlesh` in `gore.ini` (0 plain holes, up to 3 for more).
- **Blood.** Hits on soldiers now spray a jet of dark blood, heavier drops and a quick mist in place of the old red puffs. The bigger drops fall and leave splats where they land. Wound flesh, soaked clothes, splats and pools are a darker crimson.
- **Skeleton.** The gore has an anatomical skeleton (skull and jaw, spine, ribcage, pelvis, arm and leg bones) fitted between each soldier's own joints and kept under the skin. Shots now hit ribs and bone, so weaker rounds stop inside the body more often. `Skeleton=0` in `gore.ini` brings back the old simple bones. Characters without the standard skeleton keep the old bones.

## Install

Download **Brutal Renegade Alpha V0.058.zip** for the playable mod. Copy the contents of its Game folder beside Renegade.exe in a separate copy of an owned, working installation. Merge Data and accept replacements, then launch Play Brutal Renegade.exe or Play Brutal Renegade VR.exe. If you have V0.052 installed, copying V0.058 over it is enough.

The Source ZIP is the matching source snapshot. SHA-256 sidecars are included for both downloads.

## VR requirements and support

Connect your headset and start the PC VR connection before launching. This is a 32-bit OpenXR application requiring Direct3D 11 support from the active runtime. For startup failures, include renegade_vr.log, the headset, connection software, active runtime, game edition, and any error message in an issue.

Clean CD edition headset compatibility and multiplayer remain unverified. Headset 36/72 FPS timing and first-use model hitches remain under investigation.

058 counts 58 distinct retained deployed executable builds. See BUILD-HISTORY.json for the ledger.

## Credits

Gore skeleton: "Lowpoly Skeleton by 606tom" ([RenderHub](https://www.renderhub.com/606tom/lowpoly-skeleton)), built into the game as bone volumes. Physics: [Jolt Physics](https://github.com/jrouwe/JoltPhysics) (MIT).

## Support development

If you would like to support Brutal Renegade, [buy me a coffee](https://buymeacoffee.com/mrskarkasm).
