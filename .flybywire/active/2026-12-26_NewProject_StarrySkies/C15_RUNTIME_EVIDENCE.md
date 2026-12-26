# C15 OG Runtime Evidence — 2026-12-26

## Corrected plugin run

- DLL SHA-256: `7bc6f2f4986f8dfccbcc6622150388dab704a48794dd14b697330e02cbc07301`.
- Community Shaders was disabled. The run used the corrected Starry Skies context reader, not a CS compatibility configuration.
- `StarrySkies.log` confirms initialization and `[PassThrough] OG hook installed`.
- First dispatch: sequence `1`, thread `26076`, original enabled.
- First eligible star pass: sequence `530327`, thread `26076`.
- Frame diagnostic: `valid=true`, `readerStateEqual=true`, `boundTargetsMatch=true`.
- User visual review: scene looked correct, with no crash.

## RenderDoc capture

- File: `D:/FalloutRenderDocDumps/StarrySkies_01.rdc`.
- D3D11, 2560x1440, 1,980 root actions, 1,534 draw calls.
- Star draw: event `15171`, `DrawIndexed`, 2,304 indices, one instance.
- Star texture: `ResourceId::27449`, 2048x2048 `BC3_SRGB`; its only usage is event `15171`. This provides no duplicate textured star draw in the capture.
- Outputs: scene `ResourceId::107` (`R11G11B10_FLOAT`), motion `ResourceId::208` (`R16G16_FLOAT`), depth `ResourceId::118` (`D24S8_TYPELESS`).
- Shaders: vertex `ResourceId::2576`, pixel `ResourceId::2585`. Pixel DXBC preserves texture × vertex color, capture-specific RGB scale `1.5`, alpha/fade handling, and current-minus-previous motion XY scaled by `(-0.5,+0.5)`.
- Existing downstream reduced-resolution bloom and final post-processing remain in the frame (events `16074` through `16331`). No Starry Skies catalog or custom bloom pass exists in C15.
- Final image export was inspected: stars are visible with skyline occlusion and normal scene output. Export used only as an ignored analysis artifact under `build/captures/`.

## Verdict

Milestone G4 PASS: exact OG support gating, type-5 identification, original-once pass-through, frame validity, reader state equality, bound-target equality, and vanilla visual/pipeline behavior are verified. C15's pass-through is ready to be replaced by C16 catalog rendering.

The capture uses a different angle from the original vanilla research capture. The user will reuse this save and approximate this scene/angle for future implementation comparisons.
