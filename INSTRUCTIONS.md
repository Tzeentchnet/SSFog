# SSMS for Unreal Engine 5.8 — User Instructions

This guide covers installing, configuring, and debugging **Screen Space Multiple Scattering (SSMS)** in Unreal Engine 5.8.

---

## 1. Prerequisites & Installation

- **Engine**: Unreal Engine **5.8** (Win64; SM5 / SM6).
- **Toolchain**: Visual Studio 2022 (MSVC) if building from source in a C++ project.

### Adding the Plugin to Your Project

1. Copy or clone the repository folder into your project's `Plugins` directory so the descriptor sits at:
   `<YourProject>/Plugins/SSMS/SSMS.uplugin`
2. Right-click `<YourProject>.uproject` -> **Generate Visual Studio project files** and build, or open the `.uproject` in Unreal Engine 5.8 and allow it to compile the `SSMS` module.
3. Verify the plugin is enabled under **Edit -> Plugins -> Rendering -> Screen Space Multiple Scattering (SSMS)**.

> **Important**: `SSMS.uplugin` uses `"LoadingPhase": "PostConfigInit"` so the `/Plugin/SSMS` virtual shader directory is registered before Unreal compiles global shaders. Do not change this loading phase.

---

## 2. Opening or Regenerating the Sample Scene

The plugin ships sample content under `/SSMS/`:

- **Sample Map**: `/SSMS/Maps/SSMSSample` (`Content/Maps/SSMSSample.umap`)
- **Sample Materials**: `/SSMS/Materials/` (`M_SSMS_DarkStone`, `M_SSMS_EmissiveBeacon`, `MI_Beacon_Warm`, `MI_Beacon_Cyan`, `MI_Beacon_White`)

### Opening in Unreal Editor

1. In the **Content Browser**, click **Settings** (gear icon) and enable **Show Plugin Content**.
2. Navigate to **Plugins -> SSMS Content -> Maps** and open **`SSMSSample`**.
3. The level includes:
   - `SSMSFogVolume` pre-configured with distance + height fog and multiple scattering.
   - `SSMS_MainCamera` looking down an architectural corridor with warm, cyan, and white HDR light beacons at staggered depths and heights.
   - `SSMS_ExposureLockPPV` (fixed exposure so lighting and fog changes remain consistent).

![SSMS Sample Scene](docs/images/03_fog_plus_ssms.png)

### Regenerating the Sample Scene & Capturing Screenshots via Python

If you want to rebuild `/SSMS/Maps/SSMSSample` or re-capture the comparison screenshots automatically (requires `PythonScriptPlugin` and `EditorScriptingUtilities` enabled):

```powershell
"E:\EpicGames\UE_5.8\Engine\Build\BatchFiles\..." # or directly:
"E:\EpicGames\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "<PathToProject>.uproject" -ExecCmds="py f:/GitHub/SSFog/Scripts/build_and_capture_sample.py" -Unattended -NoSplash -NoSound -ResX=1280 -ResY=720 -Windowed
```

> Note: Use `-ExecCmds="py ..."` rather than `-ExecutePythonScript=...` so the editor remains open across Slate ticks while `AutomationLibrary.take_high_res_screenshot` completes each shot.

---

## 3. Adding SSMS to Your Own Level

You have two equivalent ways to enable SSMS in a level:

1. **Placeable Volume Actor (`ASSMSFogVolume`)**:
   - Open **Place Actors**, search for **`SSMS Fog Volume`**, and drag it into your level.
2. **Component (`USSMSFogComponent`)**:
   - Click **+ Add** on any actor (e.g., a lighting controller or camera manager) and add **`SSMSFog` (`USSMSFogComponent`)**.

### Multiple Components & Priority

- `USSMSWorldSubsystem` tracks all registered `USSMSFogComponent`s in the current world (Editor, PIE, Game, and Editor Preview).
- The enabled component (`bEnabled = true`) with the highest **`Priority`** drives SSMS for that world.

---

## 4. Configuring Global Fog vs. Native Exponential Height Fog

Under **`SSMS | Global Fog`** on `USSMSFogComponent`:

### Option A: All-in-One SSMS Global Fog (Default, matches Unity `SSMSGlobalFog`)
Keep **`bApplyGlobalFog = true`**:
- **`bDistanceFog` / `bHeightFog`**: Enable distance attenuation, Lengyel half-space height fog (UE Z-up), or both.
- **`bExcludeFarPixels`**: Prevents fogging sky/far-plane pixels (`DeviceZ == 0`).
- **`bUseRadialDistance`**: Uses Euclidean camera-to-pixel distance instead of view-space Z depth.
- **`Height`** (cm) & **`HeightDensity`**: Controls the Z-plane top of the height fog and its falloff steepness.
- **`StartDistance`** (cm): Pushes fog away from the camera.
- **`FogMode`** (`Linear`, `Exponential`, `Exponential2`), **`FogDensity`** (per meter), **`FogStart`** / **`FogEnd`** (cm).
- **`MaxDensity`** (`0..1`): Caps maximum fog opacity. Values slightly below `1.0` (e.g., `0.88–0.96`) let bright emissive lights punch through dense fog for strong scattering halos.
- **`EnergyLoss`** (`0..100`): Artistic darkening of scene color inside fog (`pow(fogFac, EnergyLoss)`).
- **`FogColor`** & **`FogTint`**: Base linear fog color and multiplicative tint (automatically scaled by `View.PreExposure` in the shader).

### Option B: Pair Scattering with Unreal's Native `ExponentialHeightFog`
Set **`bApplyGlobalFog = false`**:
- SSMS skips modifying scene color in the fog pass and only computes the optical `FogMask` texture (`1 - FogFactor`) to drive the multiple scattering pass.
- Match **`GlobalFog`** parameters (`FogDensity`, `Height`, `HeightDensity`, `StartDistance`) approximately to your `ExponentialHeightFog` actor so the scattering mask aligns with Unreal's native fog.

---

## 5. Tuning Multiple Scattering

Under **`SSMS | Scattering`** on `USSMSFogComponent`:

- **`bEnableScattering`**: Toggles the prefilter + mip-pyramid scattering passes.
- **`Radius`** (`1..7`): Resolution-independent spread of the veiling glow. Higher values add more mip levels.
- **`BlurWeight`** (`0.1..100`): Boosts lower-mip blur energy during the upsample combiner loop (`(base + blur * (1 + BlurWeight)) / (1 + BlurWeight * 0.735)`). Increase (`2.0–6.0`) for soft, wide atmospheric glow; watch for blocky artifacts at extreme values if `bHighQuality` is off.
- **`Intensity`** (`0..1`): Clamps the final blend factor between the scene color and scattered light.
- **`Threshold`** & **`SoftKnee`**: Linear brightness threshold and smooth knee before scattering; leave `Threshold = 0.0` for physically motivated all-light scattering through fog.
- **`bHighQuality`**: Uses a full-resolution prefilter buffer and 9-tap tent upsampler (`true`) vs. half-resolution prefilter and 4-tap box upsampler (`false`).
- **`bAntiFlicker`**: Enables a 5-tap median prefilter and Karis luma-weighted first downsample to suppress sub-pixel specular/emissive shimmering.
- **`BlurTint`**: Tints the scattered light buffer.

### Visual Effect of Fog & Scattering Modes

| No Fog (`r.SSMS.Enable 0`) | Global Fog Only (`bEnableScattering = false`) |
| :---: | :---: |
| ![No Fog](docs/images/01_no_fog.png) | ![Global Fog Only](docs/images/02_global_fog_only.png) |

| Distance + Height Fog + SSMS | Low-Lying Height Fog Only (`bDistanceFog = false`) |
| :---: | :---: |
| ![Distance + Height Fog + SSMS](docs/images/03_fog_plus_ssms.png) | ![Height Fog + SSMS](docs/images/04_height_fog_plus_ssms.png) |

---

## 6. Fade Ramps (Distance-to-Scattering Falloff)

`FadeRampPreset` maps the optical `FogMask` `[0..1]` to the scattering blend weight:

- **`Linear`**: `d`
- **`NonLinear1`**: `d^2` (strong scattering even in mid-density fog)
- **`NonLinear2`** *(Default)*: `d^3` (matches OCASM's default `nonLinear2.png` ramp, concentrating scattering in denser fog)
- **`NonLinear3`**: `d^4` (scattering restricted to very dense/distant fog)
- **`CustomTexture`**: Samples **`CustomFadeRampTexture`** (`UTexture2D`) horizontally at `(d, 0.5)` using its red channel.
- **`CustomCurve`**: Evaluates **`CustomFadeRampCurve`** (`UCurveFloat`) over `[0, 1]` into a 256-entry GPU `StructuredBuffer<float>` LUT with linear interpolation.

---

## 7. Injection Stage (`InjectionStage`)

Choose where SSMS executes in Unreal's post-processing chain:

- **`BeforeBloom`** *(Default, `EPostProcessingPass::MotionBlur` / `BL_SceneColorBeforeBloom`)*: Matches Unity's `GlobalFog -> SSMS -> Bloom -> Tonemap` pipeline and runs after TSR/upscaling at output resolution.
- **`AfterDOF`**: Injects after Depth of Field (pre-upscale under TSR).
- **`BeforeDOF`**: Injects before Depth of Field so out-of-focus bokeh blurs the scattered fog.

---

## 8. Console Variables & Debugging

Run these in the UE Editor Output Log / console (`~`):

- `r.SSMS.Enable` (default `-1`):
  - `-1`: Driven by the highest-priority active `USSMSFogComponent`
  - `0`: Force SSMS off
  - `1`: Force SSMS on (uses default settings if no component exists)
- `r.SSMS.DebugView` (default `0`):
  - `0`: Normal final output
  - `1`: **Fog Mask** (`1 - FogFactor`, grayscale optical density)
  - `2`: **Fade-Adjusted Depth** (Fog Mask after applying the active Fade Ramp)
  - `3`: **Scattering Blur Buffer** (final upsampled multiple-scattering light buffer)

| Fog Mask (`r.SSMS.DebugView 1`) | Scattering Blur Buffer (`r.SSMS.DebugView 3`) |
| :---: | :---: |
| ![Debug Fog Mask](docs/images/05_debug_fog_mask.png) | ![Debug Scattering Buffer](docs/images/06_debug_scattering_buffer.png) |

---

## 9. Troubleshooting

- **Nothing changes when placing `ASSMSFogVolume`**:
  - Verify `bEnabled = true` on `USSMSFogComponent`, `r.SSMS.Enable` is `-1` or `1`, and the viewport's **Show -> Post Processing** and **Show -> Fog** flags are enabled.
- **Strong lights vanish in dense fog instead of glowing**:
  - Lower `GlobalFog.MaxDensity` from `0.999` to `0.85–0.94`, increase emissive/light intensity, or switch `FadeRampPreset` from `NonLinear2` to `NonLinear1`.
- **Fog looks too bright or dark under auto-exposure**:
  - SSMS scales `FogColor` by `View.PreExposure`. If your level uses extreme EV100 auto-exposure settings, adjust `FogColor` brightness or lock exposure in a `PostProcessVolume` while tuning.
- **Screen-percentage / TSR mismatch**:
  - SSMS maps post-process `SceneColor` viewport UVs through `ViewportUVToBufferUV` to sample `SceneDepthTexture`, so both pre-upscale (`BeforeDOF`/`AfterDOF`) and post-upscale (`BeforeBloom`) injection stages align cleanly with scene geometry.
