// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "SSMSSettings.h"

class USSMSWorldSubsystem;

/**
 * Per-world scene view extension that injects OCASM/SSMS global fog and multiple scattering
 * into the UE 5.8 RDG post-processing pipeline.
 */
class FSSMSSceneViewExtension : public FWorldSceneViewExtension
{
public:
	FSSMSSceneViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld, USSMSWorldSubsystem* InSubsystem);

	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override;
	virtual void SubscribeToPostProcessingPass(
		EPostProcessingPass Pass,
		const FSceneView& InView,
		FPostProcessingPassDelegateArray& InOutPassCallbacks,
		bool bIsPassEnabled) override;

private:
	FScreenPassTexture RenderSSMS_RenderThread(
		FRDGBuilder& GraphBuilder,
		const FSceneView& View,
		const FPostProcessMaterialInputs& Inputs);

	TWeakObjectPtr<USSMSWorldSubsystem> Subsystem;
	FSSMSRenderSettings CachedRenderSettings_RenderThread;
	FTextureRHIRef FadeRampTexture_RenderThread;
};
