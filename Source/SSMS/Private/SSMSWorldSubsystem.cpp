// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSWorldSubsystem.h"

#include "Curves/CurveFloat.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "SceneViewExtension.h"
#include "SSMSFogComponent.h"
#include "SSMSSceneViewExtension.h"
#include "TextureResource.h"

bool USSMSWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return Super::DoesSupportWorldType(WorldType) || WorldType == EWorldType::EditorPreview;
}

void USSMSWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ViewExtension = FSceneViewExtensions::NewExtension<FSSMSSceneViewExtension>(GetWorld(), this);
}

void USSMSWorldSubsystem::Deinitialize()
{
	ViewExtension.Reset();
	RegisteredComponents.Reset();

	Super::Deinitialize();
}

void USSMSWorldSubsystem::RegisterComponent(USSMSFogComponent* Component)
{
	if (!IsValid(Component))
	{
		return;
	}

	RegisteredComponents.AddUnique(Component);
}

void USSMSWorldSubsystem::UnregisterComponent(USSMSFogComponent* Component)
{
	RegisteredComponents.RemoveAll([Component](const TWeakObjectPtr<USSMSFogComponent>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Component;
	});
}

bool USSMSWorldSubsystem::GetActiveRenderSettings(FSSMSRenderSettings& OutSettings) const
{
	const USSMSFogComponent* BestComponent = nullptr;
	int32 BestPriority = TNumericLimits<int32>::Lowest();

	for (const TWeakObjectPtr<USSMSFogComponent>& Entry : RegisteredComponents)
	{
		const USSMSFogComponent* Component = Entry.Get();
		if (!IsValid(Component) || !Component->bEnabled)
		{
			continue;
		}

		if (BestComponent == nullptr || Component->Priority > BestPriority)
		{
			BestComponent = Component;
			BestPriority = Component->Priority;
		}
	}

	if (BestComponent == nullptr)
	{
		OutSettings = FSSMSRenderSettings();
		OutSettings.bEnabled = false;
		return false;
	}

	OutSettings.bEnabled = true;
	OutSettings.InjectionStage = BestComponent->InjectionStage;
	OutSettings.GlobalFog = BestComponent->GlobalFog;
	OutSettings.Scattering = BestComponent->Scattering;
	OutSettings.FadeRampTextureResource = nullptr;
	OutSettings.CustomCurveLUT.Reset();

	if (OutSettings.Scattering.FadeRampPreset == ESSMSFadeRampPreset::CustomTexture &&
		IsValid(OutSettings.Scattering.CustomFadeRampTexture))
	{
		OutSettings.FadeRampTextureResource = OutSettings.Scattering.CustomFadeRampTexture->GetResource();
	}
	else if (OutSettings.Scattering.FadeRampPreset == ESSMSFadeRampPreset::CustomCurve &&
		IsValid(OutSettings.Scattering.CustomFadeRampCurve))
	{
		OutSettings.CustomCurveLUT.SetNumUninitialized(FSSMSRenderSettings::CurveLUTSize);
		for (int32 Index = 0; Index < FSSMSRenderSettings::CurveLUTSize; ++Index)
		{
			const float T = static_cast<float>(Index) / static_cast<float>(FSSMSRenderSettings::CurveLUTSize - 1);
			OutSettings.CustomCurveLUT[Index] = FMath::Clamp(OutSettings.Scattering.CustomFadeRampCurve->GetFloatValue(T), 0.0f, 1.0f);
		}
	}

	return true;
}
