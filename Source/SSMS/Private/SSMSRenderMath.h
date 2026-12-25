// Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"

namespace SSMS
{
	// Track the old constant-field response separately so the FP16 chain stays normalized.
	struct FPyramidBlend
	{
		float Gain = 1.0f;

		float AddFinerLevel(float Weight)
		{
			const float Coarse = (1.0f + Weight) * Gain;
			Gain = (1.0f + Coarse) / (1.0f + 0.735f * Weight);
			return Coarse / (1.0f + Coarse);
		}
	};

	inline FVector4f FogParameters(float Density, float StartCm, float EndCm)
	{
		const float Start = FMath::Max(0.0f, StartCm) * 0.01f;
		const float Range = EndCm * 0.01f - Start;
		Density = FMath::Clamp(Density, 0.0f, 1.0f);
		return FVector4f(Density * 1.2011224087f, Density * 1.4426950408f, Start,
			Range > 0.0f ? 1.0f / Range : 0.0f);
	}
}
