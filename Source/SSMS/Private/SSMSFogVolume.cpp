// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSFogVolume.h"

#include "SSMSFogComponent.h"

ASSMSFogVolume::ASSMSFogVolume()
{
	FogComponent = CreateDefaultSubobject<USSMSFogComponent>(TEXT("SSMSFogComponent"));
	RootComponent = FogComponent;
}
