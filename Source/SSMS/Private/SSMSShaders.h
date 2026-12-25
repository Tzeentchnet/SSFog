// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "SceneTexturesConfig.h"
#include "SceneView.h"
#include "ScreenPass.h"
#include "ShaderParameterStruct.h"

class FSSMSGlobalFogPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSGlobalFogPS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSGlobalFogPS, FGlobalShader);

	class FDistanceFog : SHADER_PERMUTATION_BOOL("SSMS_DISTANCE_FOG");
	class FHeightFog : SHADER_PERMUTATION_BOOL("SSMS_HEIGHT_FOG");
	enum EOutput { MaskOnly, ColorAndMask, ColorOnly };
	class FOutput : SHADER_PERMUTATION_INT("SSMS_FOG_OUTPUT", 3);
	using FPermutationDomain = TShaderPermutationDomain<FDistanceFog, FHeightFog, FOutput>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_RDG_UNIFORM_BUFFER(FSceneTextureUniformParameters, SceneTexturesStruct)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneColorTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, SceneColorSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, SceneColorViewport)
		SHADER_PARAMETER(FVector4f, HeightParams)
		SHADER_PARAMETER(FVector4f, DistanceParams)
		SHADER_PARAMETER(FVector4f, SceneFogParams)
		SHADER_PARAMETER(FIntVector4, SceneFogMode)
		SHADER_PARAMETER(FVector4f, FogColorAndMaxDensity)
		SHADER_PARAMETER(FVector4f, FogTintAndEnergyLoss)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};

class FSSMSMaskDebugPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSMaskDebugPS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSMaskDebugPS, FGlobalShader);

	class FFadeRampMode : SHADER_PERMUTATION_INT("SSMS_FADE_RAMP_MODE", 3);
	using FPermutationDomain = TShaderPermutationDomain<FFadeRampMode>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FogMaskTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FogMaskSampler)
		SHADER_PARAMETER_TEXTURE(Texture2D, FadeRampTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FadeRampSampler)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, FadeRampLUT)
		SHADER_PARAMETER(uint32, FadePresetIndex)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};

class FSSMSPrefilterPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSPrefilterPS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSPrefilterPS, FGlobalShader);

	class FAntiFlicker : SHADER_PERMUTATION_BOOL("SSMS_ANTI_FLICKER");
	class FFadeRampMode : SHADER_PERMUTATION_INT("SSMS_FADE_RAMP_MODE", 3);
	using FPermutationDomain = TShaderPermutationDomain<FAntiFlicker, FFadeRampMode>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FogMaskTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FogMaskSampler)
		SHADER_PARAMETER_TEXTURE(Texture2D, FadeRampTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FadeRampSampler)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, FadeRampLUT)
		SHADER_PARAMETER(FVector4f, ThresholdCurve)
		SHADER_PARAMETER(FVector4f, PrefilterParams)
		SHADER_PARAMETER(FVector4f, BlurTint)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};

class FSSMSDownsamplePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSDownsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSDownsamplePS, FGlobalShader);

	class FAntiFlicker : SHADER_PERMUTATION_BOOL("SSMS_ANTI_FLICKER");
	using FPermutationDomain = TShaderPermutationDomain<FAntiFlicker>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};

class FSSMSUpsamplePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSUpsamplePS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSUpsamplePS, FGlobalShader);

	class FHighQuality : SHADER_PERMUTATION_BOOL("SSMS_HIGH_QUALITY");
	using FPermutationDomain = TShaderPermutationDomain<FHighQuality>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BaseTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, BaseSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Base)
		SHADER_PARAMETER(FVector2f, SampleScaleAndBlend)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};

class FSSMSFinalCombinePS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FSSMSFinalCombinePS);
	SHADER_USE_PARAMETER_STRUCT(FSSMSFinalCombinePS, FGlobalShader);

	class FHighQuality : SHADER_PERMUTATION_BOOL("SSMS_HIGH_QUALITY");
	class FFadeRampMode : SHADER_PERMUTATION_INT("SSMS_FADE_RAMP_MODE", 3);
	using FPermutationDomain = TShaderPermutationDomain<FHighQuality, FFadeRampMode>;

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, InputSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Input)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BaseTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, BaseSampler)
		SHADER_PARAMETER_STRUCT(FScreenPassTextureViewportParameters, Base)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FogMaskTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FogMaskSampler)
		SHADER_PARAMETER_TEXTURE(Texture2D, FadeRampTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, FadeRampSampler)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, FadeRampLUT)
		SHADER_PARAMETER(FVector4f, CombineParams)
		SHADER_PARAMETER(uint32, DebugViewMode)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};
