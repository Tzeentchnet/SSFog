// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSShaders.h"

#include "DataDrivenShaderPlatformInfo.h"

bool FSSMSGlobalFogPS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	const FPermutationDomain PermutationVector(Parameters.PermutationId);
	if (!PermutationVector.Get<FDistanceFog>() && !PermutationVector.Get<FHeightFog>())
	{
		return false;
	}
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

bool FSSMSMaskDebugPS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

bool FSSMSPrefilterPS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

bool FSSMSDownsamplePS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

bool FSSMSUpsamplePS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

bool FSSMSFinalCombinePS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}

IMPLEMENT_GLOBAL_SHADER(FSSMSGlobalFogPS, "/Plugin/SSMS/Private/SSMSGlobalFog.usf", "MainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FSSMSMaskDebugPS, "/Plugin/SSMS/Private/SSMS.usf", "MaskDebugPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FSSMSPrefilterPS, "/Plugin/SSMS/Private/SSMS.usf", "PrefilterPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FSSMSDownsamplePS, "/Plugin/SSMS/Private/SSMS.usf", "DownsamplePS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FSSMSUpsamplePS, "/Plugin/SSMS/Private/SSMS.usf", "UpsamplePS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FSSMSFinalCombinePS, "/Plugin/SSMS/Private/SSMS.usf", "FinalCombinePS", SF_Pixel);
