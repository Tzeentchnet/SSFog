# SSMS rendering audit and research notes

## Implementation status

The sections under **Original audit** describe [the initial port](https://github.com/Tzeentchnet/SSFog/tree/9ea88eb085d29e60921d4e3ce75a5b277bf393e1). The implementation has since changed.

| Area | Change |
| --- | --- |
| View rectangles | The final target comes from Unreal's override or the original scene input. Fog-only draws straight to that target. Intermediate mask and blur buffers remain local. |
| Brightness | [FPyramidBlend](../Source/SSMS/Private/SSMSRenderMath.h) carries the former gain separately. Each upsample is a convex blend. The final pass applies `ScatteringGain` and optionally restores the original gain divided by radius. Existing assets use normalized gain unless `bLegacyGain` is enabled. |
| Exposure and flicker | Threshold and Karis weights use scene-linear brightness. The five-sample median is symmetric. Prefilter and scattered output are bounded before FP16 storage. |
| Fog | Parallel rays use per-pixel origins. Linear fog handles invalid ranges as a step, zero energy loss disables darkening and far exclusion only rejects clear depth. `MaxDensity` still affects color independently of the mask. |
| Debug and resources | Mask and fade debug modes skip the scattering pyramid. Zero intensity bypasses it in normal rendering. Curve buffers are allocated only in curve permutations. The render thread retains an RHI texture reference. |
| Samples | Capture and asset regeneration are separate. Each capture gets a new output directory, a task timeout and file checks. See the [capture instructions](../INSTRUCTIONS.md#regenerating-the-sample-scene--capturing-screenshots-via-python). |
| Distribution | [FilterPlugin.ini](../Config/FilterPlugin.ini) includes the MIT license. Win64 Editor, Development and Shipping builds passed on UE 5.8.4. Packaged source, shaders and license matched the workspace byte for byte. |

The analytic ramp shapes remain unchanged for content compatibility. Use a custom ramp when matching OCASM. The depth-guided and spatially varying filters below are research options. They need separate visual and performance comparisons.

### Verification after implementation

Both `SSMS.Rendering` automation tests passed. The packaged plugin also completed the [19-image validation run](../Scripts/build_and_capture_sample.py) in the UE 5.8.4 Win64 editor on D3D12 SM5 at 1280 × 720. The [comparison script](../Scripts/check_captures.py) measures mean absolute RGB differences on the saved PNGs, in units of 1/255.

| Comparison | Mean difference |
| --- | ---: |
| Disabled vs pass-through | 0.109 |
| Fog-only vs zero scattering intensity | 0.123 |
| AfterDOF vs offset AfterDOF | 0.135 |
| Fog-only at BeforeBloom vs offset fog-only at AfterDOF | 0.258 |

The orthographic wall mask varied by at most one code value per channel. The offset checks used a single view with `r.Test.ViewRectOffset 5`. Simultaneous split-screen views, moving-camera HDR measurements, GPU timing and SM6 rendering remain unverified.

## Original audit

Reviewed commit `9ea88eb` against UE 5.8.4, changelist 58902052, on Win64. Line references below refer to that revision. The numerical checks model shader arithmetic in isolation.

**Fix the pre-upscale view rectangle first.** Then stabilize brightness across resolutions and exposure changes before comparing new scattering kernels. Keep a compatibility option for scenes tuned to the current look.

## Build and distribution check

**Passed.** Unreal Automation Tool `BuildPlugin -TargetPlatforms=Win64` completed with exit code 0 in an isolated temporary package. UnrealEditor Development, UnrealGame Development and UnrealGame Shipping compiled. The package contained all three shader files, the map and five materials. This run did not cook a game or execute GPU shaders.

**Before distributing the build**, include the [MIT notice](../LICENSE). The inspected package omitted the root LICENSE file. UE 5.8.4's `BuildPluginCommand.Automation.cs:457–472` includes source, shaders and content by default. [FilterPlugin.ini](../Config/FilterPlugin.ini) contains only commented examples. Add `/LICENSE` under `[FilterPlugin]`, rebuild and compare the packaged file with the source. The sample generator and user guides are also absent from this package. Include those only if they are intended for packaged users.

## Rendering findings

### 1. High · Pre-upscale passes can return the wrong view rectangle

The [view extension](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L184) uses the input rectangle's **size**, then builds a zero-origin fogged scene at lines 208–218. With global fog on, the fog-only path returns that scene directly at lines 283–292. The scattering path also inherits its rectangle via `CreateFromInput` at lines 460–468 when no override is supplied.

In the installed engine, `Renderer/Private/ScreenPass.cpp:141–153` preserves the input rectangle in that helper. `Renderer/Private/PostProcess/PostProcessing.cpp:1009–1012,1106–1151` runs the AfterDOF callback and later checks that the temporal upscaler's color rectangle equals `View.ViewRect`. For a second view spanning x = 960…1919, SSMS can return x = 0…959. If that result reaches the check, a checked build can assert. Other downstream passes can also sample mismatched color and depth. This is a source-level failure path, pending an in-engine reproduction.

**Fix and verify.** Keep the small, local mask and blur targets. Return scene color in the original extent and rectangle, respecting any override. For scattering, create the final target from the original scene input. For fog-only, copy the local result back into the correct rectangle or draw directly to a correctly positioned color target. If changing the two-target fog draw, keep both render targets aligned and update mask UVs. Test a two-player horizontal and vertical split with TSR, global fog on, scattering on/off, and each injection stage. Compare the incoming and outgoing rectangles and depth edges in each view.

The default BeforeBloom hook is sensible. UE 5.8.4 invokes the MotionBlur after-pass callbacks after temporal upscaling and before the before-bloom material chain even when motion blur is disabled (`PostProcessing.cpp:1244–1317`). Adding a blanket guard on `bIsPassEnabled` would lose this case. The README's blanket TSR claim still needs coverage for offset views and moving depth edges.

### 2. High · The number of levels changes brightness and FP16 headroom

[Level selection](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L305) uses prefilter height. [UpsamplePS](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMS.usf#L152) adds energy on each iteration. [FinalCombinePS](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMS.usf#L189) divides by the artistic radius, which does not compensate for changing level count. This behavior is inherited from [OCASM's shader](https://github.com/OCASM/SSMS/blob/06653da7b5ed56c1f9bc219da2f4c6463655980a/Resources/Shaders/SSMS.cginc).

For a uniform unit input **after global fog**, full mask, white tint, threshold zero, HQ on, radius 7, blur weight 1 and intensity 1, all spatial filters preserve a constant before combining. One extra level from 1023 to 1024 pixels raises output by **21.6%**. The same change happens when toggling HQ at 1080p because the low-quality prefilter is 540p.

| Prefilter height | Down levels | SSMS draws | Blur before final division | Final / input |
| ---: | ---: | ---: | ---: | ---: |
| 720 or 1023 | 8 | 18 | 9.1374 | 1.3053 |
| 1024, 1080 or 1440 | 9 | 20 | 11.1094 | 1.5871 |
| 2160 | 10 | 22 | 13.3825 | 1.9118 |

Reproduce with Python for normal landscape view sizes. Draw counts include fog, prefilter, N down, N−1 up and final combine. They exclude possible copies and engine passes.

```python
from math import floor, log2

def response(height, radius=7, weight=1, intensity=1):
    n = min(16, max(1, floor(log2(height) + radius - 8)))
    gain = 1.0
    for _ in range(n - 1):
        gain = (1 + (1 + weight) * gain) / (1 + 0.735 * weight)
    return n, 2*n + 2, gain, 1 - intensity + intensity * gain / radius

for height in (540, 720, 1023, 1024, 1080, 1440, 2160):
    print(height, response(height))
    print("sample preset", response(height, 6.5, 3.5, 0.85))
```

The [sample preset](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Scripts/build_and_capture_sample.py#L439) also crosses a level boundary at **724 → 725** pixels. Its full-mask response changes from 1.0945 to 1.3763. These are synthetic ratios before tone mapping, not measurements of the corridor.

**Range risk.** At 2160p a constant 5,000 in one channel reaches about 66,912 before final division, beyond the largest finite FP16 value of 65,504. [SafeHDR](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSCommon.ush#L23) only bounds prefilter samples, before tint and accumulation. Actual overflow behavior depends on the render backend.

**Fix and verify.** Prototype a normalized mode. Start the coarsest level with gain 1. At each finer level compute `a = (1 + weight) * previousGain`, blend the base toward the already normalized coarse result by `a / (1 + a)`, then update `gain = (1 + a) / (1 + 0.735 * weight)`. Precompute these scalars on the CPU. Omit the final radius divisor in this mode. Expose overall strength separately.

In 1,000 randomized CPU trials with weights from 0.1 to 100 and one to 15 upsample steps, the proposed blend matched the legacy result divided by its gain within 1e-12. This preserves relative mip weights while bounding the intermediate constant response. A changing mip count may still change the **shape** of a halo, so crossfade the last level if a moving point source pops. Test unit fields, 5,000-unit patches and impulses near mip transitions. Clamp or sanitize unusually bright tinted inputs before half-float writes.

### 3. Medium · Unity fade ramp comparison

[The port](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSCommon.ush#L33) uses powers of the mask. [OCASM loads nonLinear2](https://github.com/OCASM/SSMS/blob/06653da7b5ed56c1f9bc219da2f4c6463655980a/SSMS.cs) by default. I sampled the original [256 × 1 PNG](https://github.com/OCASM/SSMS/blob/06653da7b5ed56c1f9bc219da2f4c6463655980a/Resources/Textures/nonLinear2.png) and checked its [import metadata](https://github.com/OCASM/SSMS/blob/06653da7b5ed56c1f9bc219da2f4c6463655980a/Resources/Textures/nonLinear2.png.meta). The table compares stored red values with the shader at the same normalized texel index, before any color-space conversion.

| Texel x | Source NonLinear1 / UE d² | Source NonLinear2 / UE d³ | Source NonLinear3 / UE d⁴ |
| ---: | ---: | ---: | ---: |
| 64 | 0.494 / 0.063 | 0.816 / 0.016 | 0.918 / 0.004 |
| 128 | 0.827 / 0.252 | 0.957 / 0.126 | 0.973 / 0.063 |
| 191 | 0.961 / 0.561 | 0.988 / 0.420 | 0.988 / 0.315 |

The [other ramps](https://github.com/OCASM/SSMS/tree/06653da7b5ed56c1f9bc219da2f4c6463655980a/Resources/Textures) confirm that only Linear agrees at all three sampled positions. The order of the three nonlinear presets reverses at midrange.

There is a second difference. The [Unity mask pass](https://github.com/OCASM/SSMS/blob/06653da7b5ed56c1f9bc219da2f4c6463655980a/Resources/Shaders/SSMSGlobalFog.shader) multiplies the mask by fog color and the scattering shader reads a scalar from that texture. [UE](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L129) stores an independent scalar. Matching the texture alone cannot establish frame parity. Both versions apply the ramp at the source and receiver, so differences compound.

**Fix and verify.** Keep the analytic presets stable. Describe them as UE-specific. For closer compatibility, use the existing custom texture or curve path and verify a 256-step mask sweep in debug view 2. Compare white and colored fog separately. The sample uses NonLinear1, so its captures do not test the default.

### 4. Medium · Threshold and anti-flicker weights vary with pre-exposure

[Global fog](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L134) scales fog color by pre-exposure. [The prefilter](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L336) sends a fixed threshold and knee to a shader reading pre-exposed color. With hard threshold 1, a scene-linear value of 2 passes at pre-exposure 1 and disappears at 0.25. Even with threshold 0, [Karis weights](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMS.usf#L69) change with exposure for mixed-brightness taps. A fixed-exposure sample hides this.

**Fix and verify.** Define the threshold in scene-linear units. Scale the threshold and knee consistently into the input domain and compute first-level brightness weights in scene-linear units. Keep the filtered color pre-exposed. Compare with [Epic's pre-exposure explanation](https://dev.epicgames.com/documentation/unreal-engine/auto-exposure-in-unreal-engine?lang=en-US) and the installed `Shaders/Private/PostProcessBloom.usf` function `BloomSetupCommon`, which explicitly handles exposure. Sweep exposure on a fixed beacon and compare the blur divided by pre-exposure before tone mapping, with anti-flicker on and off.

### 5. Medium · Orthographic height and radial fog use a shared ray origin

[The orthographic branch](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L99) subtracts a common camera position from the reconstructed world position. [The C++ setup](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L221) also supplies one height and plane-side flag for the entire view. Orthographic rays are parallel and start at different positions. For a plane 10 m along the view direction, a 10 m lateral offset can give a vector length of 14.14 m even though both rays travel the same distance.

**Fix and verify.** Reconstruct each ray's start using input view coordinates, following `GetTranslatedWorldCameraPosFromView` in the installed `Shaders/Private/Common.ush`. Compute relative height and plane side per pixel, and account for the near plane once. Test a front-facing wall with distance-only radial fog for uniformity, then sweep the camera vertically with height-only fog. The existing half-space integral itself agrees with the piecewise triangle/trapezoid area to within 1e-13 in a double-precision CPU comparison of 100,000 random endpoint pairs in ±100 m, after factoring out density and path length. The shader's denominator floor can introduce small differences for crossings within 0.00001 m.

### 6. Medium · Fog parameter edge cases give surprising results

| Control | Current result | Suggested behavior and test |
| --- | --- | --- |
| [Linear start and end](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L229) | Equal endpoints produce zero coefficients, hence full fog even before the start. Reversed endpoints make fog fade away with distance. | Validate on edit and in the render snapshot, including Blueprint values. Define a step at the start for a zero-width interval. Test just below, at and above it. |
| [EnergyLoss](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L135) | The default zero is forced to 0.001. At transmittance 0.01 the darkening multiplier is about 0.9954 before compositing. | Make zero an exact identity. Check a dark fog color against an HDR gray ramp with scattering disabled. |
| [ExcludeFarPixels](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L121) | A device depth of 0.000001 or less skips **both** fog terms, including height-only mode. The public tooltip says zero and distance fog. | Decide whether the intent is sky-only rejection or a far cutoff. Test distant opaque geometry with two near planes and a sky background. |
| [MaxDensity](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L129) | It caps color blending after the mask has been written. At zero, scattering can still modify the picture. | Document the independent mask, useful with native fog. Decide explicitly whether to add a linked mode. |

### 7. Performance and validation gaps

* [Anti-flicker](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMS.usf#L117) takes the median of the horizontal triplet, then the median of that value and two vertical neighbors. This differs from a five-sample median in two of the 32 binary patterns. A bright one-pixel horizontal stripe with dark neighbors above and below vanishes at its center, while a vertical stripe survives. Compare rotated line patterns before deciding between an exact median and a wider first downsample.
* [The scattering bypass](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L283) ignores zero intensity. With debug off, bypass the pyramid at zero intensity and return untouched input before allocating targets when global fog is also off. Debug 1 and 2 only need the mask and optional ramp. Give them a small visualization pass. Clamp invalid debug values so they cannot accidentally enable scattering.
* [Custom curves](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSWorldSubsystem.cpp#L86) cost 256 evaluations per view family. [The view extension](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Source/SSMS/Private/SSMSSceneViewExtension.cpp#L320) requests a structured buffer even for analytic modes. Gate the buffer on the curve permutation and profile before adding a cache. Any cache needs invalidation on edits and runtime key changes. Stress texture replacement, streaming and map teardown because the snapshot carries a raw resource pointer. No lifetime failure was reproduced.
* [The capture script](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Scripts/build_and_capture_sample.py#L493) accepts old PNGs, can advance past an invalid task and logs success without proving six new captures exist. It [rebuilds material graphs](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Scripts/build_and_capture_sample.py#L34), saves the map and exits the editor. Separate capture from regeneration, use a unique project-relative output folder per run, time out stalled tasks and verify new files before reporting success.
* All six checked-in PNGs decode at 1280 × 720. The mean absolute channel difference between fog-only and fog-plus-scattering is about 2.67 on an 8-bit scale. This measures the difference between the two saved images. Radiometric validation requires linear HDR captures. The capture setup locks exposure, leaves engine bloom at 0.25 and skips debug 2. Add a run with bloom off and a moving camera.

## Reference implementations worth comparing

| Implementation | Specific experiment | Reuse notes |
| --- | --- | --- |
| [OCASM/SSMS](https://github.com/OCASM/SSMS/tree/06653da7b5ed56c1f9bc219da2f4c6463655980a) and [KinoBloom](https://github.com/keijiro/KinoBloom) | Use the original SSMS prefilter, fade input and combine equations as a compatibility baseline. Compare the mask independently from the glow. | [Upstream notice](https://github.com/OCASM/SSMS#license) uses MIT terms. Preserve attribution. Check provenance of bundled third-party assets separately. |
| [Bevy 0.17.3 bloom shader](https://github.com/bevyengine/bevy/blob/v0.17.3/crates/bevy_post_process/src/bloom/bloom.wgsl), [blend factors](https://github.com/bevyengine/bevy/blob/v0.17.3/crates/bevy_post_process/src/bloom/mod.rs) and [blend states](https://github.com/bevyengine/bevy/blob/v0.17.3/crates/bevy_post_process/src/bloom/upsampling_pipeline.rs) | Compare its 13-tap downsample and first-level Karis groups with the current nested medians and four taps. Evaluate its per-level interpolation separately from filtering. | [MIT option](https://github.com/bevyengine/bevy/blob/v0.17.3/LICENSE-MIT). Retain notices for adapted code. |
| [SlightlyMad/VolumetricLights bilateral shader](https://github.com/SlightlyMad/VolumetricLights/blob/master/Assets/Shaders/BilateralBlur.shader) | Try its depth-aware reconstruction pattern at the last upsample. Use bilinear interpolation in smooth regions and choose compatible samples near silhouettes. Avoid a hard cutoff that removes plausible glow in front of geometry. | [BSD 3-Clause](https://github.com/SlightlyMad/VolumetricLights/blob/master/LICENSE). Retain notices and disclaimer in source and binary distribution materials. |
| [PrettyPostProcess downsample](https://github.com/EscapeEntertainment/PrettyPostProcess/blob/master/Shaders/Downsample.usf) and [upsample](https://github.com/EscapeEntertainment/PrettyPostProcess/blob/master/Shaders/Upsample.usf), with [Froyok's Unreal walkthrough](https://www.froyok.fr/blog/2021-12-ue4-custom-bloom/) | The Unreal shaders pair a 13-tap reduction with a nine-tap reconstruction and interpolation. Keep SSMS's existing callback, as the reference plugin requires engine changes. | [BSD-3-Clause-Clear](https://github.com/EscapeEntertainment/PrettyPostProcess/blob/master/LICENSE) for the repository. Treat the article and Epic source as design references. |

## Papers mapped to the plugin

1. **Closest match** — Elek, Ritschel and Seidel, [Real-Time Screen-Space Scattering in Homogeneous Environments](https://ieeexplore.ieee.org/document/6449233/) (IEEE CG&A, 2013). Their hierarchical convolution uses a physically motivated point spread function and anisotropic filtering to reduce leakage. Start here for a quality mode. Test a beacon passing behind a foreground pillar. Final upsampling alone cannot unmix light already combined at coarse levels.
2. **Height-varying fog** — Iser, [Real-time Light Transport in Analytically Integrable Quasi-heterogeneous Media](https://elek.pub/projects/CESCG2018/Iser2018.pdf) (CESCG, 2018, student conference). Section 4 links integrated density, spatially varying blur width and hierarchical filtering. Prototype an extra spread channel from the pre-saturation density integral. Limit comparisons to optically thin fog, the paper's target regime.
3. **Halo calibration** — Narasimhan and Nayar, [Shedding Light on the Weather](https://cave.cs.columbia.edu/Statics/publications/pdfs/Narasimhan_CVPR03.pdf) (CVPR, 2003). The [original SSMS README](https://github.com/OCASM/SSMS) points to this research group's [multiple scattering project](https://www.cs.columbia.edu/CAVE/projects/ptping_media/). Use the atmospheric point spread function to compare radial profiles around a beacon with fixed apparent size at several distances and densities. Measure half-energy angle and total energy separately.
4. **Low-resolution reconstruction** — Kopf, Cohen, Lischinski and Uyttendaele, [Joint Bilateral Upsampling](https://johanneskopf.de/publications/jbu/) (SIGGRAPH, 2007). Apply the high-resolution guidance idea using linear depth or integrated density. Compare against the existing box and tent filters in the half-resolution path. The fog-specific choice of guide is an experiment.
5. **Height integral validation** — Lengyel, [Unified Distance Formulas for Halfspace Fog](https://www.terathon.com/lengyel/Lengyel-UnifiedFog.pdf). Use the linearly varying density case to verify [ComputeHalfSpace](https://github.com/Tzeentchnet/SSFog/blob/9ea88eb085d29e60921d4e3ce75a5b277bf393e1/Shaders/Private/SSMSGlobalFog.usf#L64) against numerical integration. Cover rays entirely above, entirely below, crossing in both directions and nearly parallel to the fog plane.

## Recommended experiment order

1. Preserve incoming rectangles, validate linear ranges and add bypasses. Verify the two-player case and debug outputs first.
2. Compare legacy and normalized gain at 720p, 1080p and 2160p, including the single-pixel transitions above. Use an exposure sweep, then compare all three stages at 50%, 67% and 100% screen percentage with TSR. Include an odd-sized viewport.
3. Compare one filter change at a time. Test slow subpixel beacon motion, a dark pillar, a sky boundary and a light leaving the frame. Record halo width, unwanted foreground spill, frame-to-frame brightness variation and GPU time for the SSMS event and each child pass. Keep hardware, RHI, camera path and exposure fixed.
4. Only pursue spatially varying scattering if these tests show a useful improvement over a normalized pyramid. Screen-space input lacks hidden and off-screen sources. If those sources must contribute, compare native Unreal volumetric fog with SSMS used only for the residual visible halo.
