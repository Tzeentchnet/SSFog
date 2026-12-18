// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSFogComponent.h"

#include "Engine/World.h"
#include "SSMSWorldSubsystem.h"

USSMSFogComponent::USSMSFogComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void USSMSFogComponent::OnRegister()
{
	Super::OnRegister();

	if (UWorld* World = GetWorld())
	{
		if (USSMSWorldSubsystem* Subsystem = World->GetSubsystem<USSMSWorldSubsystem>())
		{
			Subsystem->RegisterComponent(this);
		}
	}
}

void USSMSFogComponent::OnUnregister()
{
	if (UWorld* World = GetWorld())
	{
		if (USSMSWorldSubsystem* Subsystem = World->GetSubsystem<USSMSWorldSubsystem>())
		{
			Subsystem->UnregisterComponent(this);
		}
	}

	Super::OnUnregister();
}
