// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"
#include "SSMSSettings.generated.h"

class UCurveFloat;
class UTexture2D;

/** Fog attenuation curve matching Unity's FogMode values (mapped +1 in shader). */
UENUM(BlueprintType)
enum class ESSMSFogMode : uint8
{
	Linear = 0 UMETA(DisplayName = "Linear"),
	Exponential = 1 UMETA(DisplayName = "Exponential"),
	Exponential2 = 2 UMETA(DisplayName = "Exponential Squared")
};

/** Fade ramp distribution controlling how scattering falls off across fog depth. */
UENUM(BlueprintType)
enum class ESSMSFadeRampPreset : uint8
{
	Linear = 0 UMETA(DisplayName = "Linear"),
	NonLinear1 = 1 UMETA(DisplayName = "Non-Linear 1 (d^2)"),
	NonLinear2 = 2 UMETA(DisplayName = "Non-Linear 2 (d^3)"),
	NonLinear3 = 3 UMETA(DisplayName = "Non-Linear 3 (d^4)"),
	CustomTexture = 4 UMETA(DisplayName = "Custom 1D Texture"),
	CustomCurve = 5 UMETA(DisplayName = "Custom Float Curve")
};

/** Post-processing pipeline injection point for SSMS. */
UENUM(BlueprintType)
enum class ESSMSInjectionStage : uint8
{
	BeforeDOF = 0 UMETA(DisplayName = "Before DOF"),
	AfterDOF = 1 UMETA(DisplayName = "After DOF"),
	BeforeBloom = 2 UMETA(DisplayName = "Before Bloom (Recommended)")
};

/** Global fog parameters ported from OCASM/SSMS Global Fog. */
USTRUCT(BlueprintType)
struct SSMS_API FSSMSGlobalFogSettings
{
	GENERATED_BODY()

	/**
	 * When enabled, SSMS applies its own distance/height fog directly to scene color.
	 * Disable this to only compute the fog optical mask for scattering (useful when pairing with UE's ExponentialHeightFog).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	bool bApplyGlobalFog = true;

	/** Apply distance-based fog? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	bool bDistanceFog = true;

	/** Exclude clear-depth pixels (DeviceZ == 0) from both distance and height fog. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	bool bExcludeFarPixels = true;

	/** Use radial Euclidean distance from camera instead of view-space Z depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	bool bUseRadialDistance = false;

	/** Apply half-space height-based fog? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	bool bHeightFog = true;

	/** Fog top Z world coordinate in centimeters (UE Z-up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (EditCondition = "bHeightFog"))
	float Height = 100.0f;

	/** Height fog falloff density. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.001", ClampMax = "100.0", UIMin = "0.001", UIMax = "100.0", EditCondition = "bHeightFog"))
	float HeightDensity = 2.0f;

	/** Push fog away from the camera by this distance (in centimeters). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float StartDistance = 0.0f;

	/** Caps fog color opacity. The scattering mask is independent of this limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float MaxDensity = 0.999f;

	/** How much light is absorbed/darkened by the fog (non-physical artistic darkening). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", ClampMax = "100.0", UIMin = "0.0", UIMax = "100.0"))
	float EnergyLoss = 0.0f;

	/** Base fog color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	FLinearColor FogColor = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);

	/** Additional tint multiplied with FogColor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	FLinearColor FogTint = FLinearColor::White;

	/** Fog distance attenuation formula. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog")
	ESSMSFogMode FogMode = ESSMSFogMode::Exponential2;

	/** Fog density (per meter) for Exponential and Exponential Squared modes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0", EditCondition = "FogMode != ESSMSFogMode::Linear"))
	float FogDensity = 0.02f;

	/** Linear fog start distance (in centimeters). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "FogMode == ESSMSFogMode::Linear"))
	float FogStart = 0.0f;

	/** Linear fog end distance (cm). An end at or before the start gives a hard step at the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Global Fog", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "FogMode == ESSMSFogMode::Linear"))
	float FogEnd = 30000.0f;
};

/** Multiple scattering mip-pyramid parameters ported from OCASM/SSMS. */
USTRUCT(BlueprintType)
struct SSMS_API FSSMSScatteringSettings
{
	GENERATED_BODY()

	/** Enable the screen-space multiple scattering pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	bool bEnableScattering = true;

	/** Filters out pixels below this linear brightness level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "0.0", UIMin = "0.0", UIMax = "10.0"))
	float Threshold = 0.0f;

	/** Makes the transition between under-threshold and over-threshold gradual. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float SoftKnee = 0.5f;

	/** Changes the extent of the veiling scatter effect in a resolution-independent way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "1.0", ClampMax = "7.0", UIMin = "1.0", UIMax = "7.0"))
	float Radius = 7.0f;

	/** Relative strength of the coarser levels in the blur pyramid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "0.1", ClampMax = "100.0", UIMin = "0.1", UIMax = "100.0"))
	float BlurWeight = 1.0f;

	/** Restore the original resolution-dependent scattering gain for scenes tuned to SSMS 1.0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	bool bLegacyGain = false;

	/** Multiplier on the scattered light, independent of the number of blur levels in normalized mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float ScatteringGain = 1.0f;

	/** Final blend factor of the scattered result image. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0"))
	float Intensity = 1.0f;

	/** Controls filter quality (9-tap tent vs 4-tap box) and full-resolution prefilter buffer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	bool bHighQuality = true;

	/** Reduces temporal flashing noise using a 5-tap median prefilter and Karis luma-weighted downsample. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	bool bAntiFlicker = true;

	/** 1D distribution controlling how scattering fades across fog optical depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	ESSMSFadeRampPreset FadeRampPreset = ESSMSFadeRampPreset::NonLinear2;

	/** Optional 1D gradient texture used when FadeRampPreset is CustomTexture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (EditCondition = "FadeRampPreset == ESSMSFadeRampPreset::CustomTexture"))
	TObjectPtr<UTexture2D> CustomFadeRampTexture = nullptr;

	/** Optional float curve (evaluated on [0, 1]) used when FadeRampPreset is CustomCurve. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering", meta = (EditCondition = "FadeRampPreset == ESSMSFadeRampPreset::CustomCurve"))
	TObjectPtr<UCurveFloat> CustomFadeRampCurve = nullptr;

	/** Tints the resulting scattered blur buffer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS|Scattering")
	FLinearColor BlurTint = FLinearColor::White;
};

/** Thread-safe render-thread snapshot of active SSMS settings for a view family. */
struct FSSMSRenderSettings
{
	static constexpr int32 CurveLUTSize = 256;

	bool bEnabled = false;
	ESSMSInjectionStage InjectionStage = ESSMSInjectionStage::BeforeBloom;
	FSSMSGlobalFogSettings GlobalFog;
	FSSMSScatteringSettings Scattering;
	TArray<float> CustomCurveLUT;
};
