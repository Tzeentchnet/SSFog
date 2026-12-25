// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "SSMSSettings.h"
#include "SSMSFogComponent.generated.h"

/**
 * Scene component that drives Screen Space Multiple Scattering (SSMS) for the owning world.
 * Place via ASSMSFogVolume or attach to any actor; the highest-priority enabled component is active.
 */
UCLASS(ClassGroup = (Rendering), Blueprintable, meta = (BlueprintSpawnableComponent))
class SSMS_API USSMSFogComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	USSMSFogComponent();

	/** Enables or disables SSMS rendering from this component. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS")
	bool bEnabled = true;

	/** Higher priority components override lower priority ones when multiple exist in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS")
	int32 Priority = 0;

	/** Post-processing stage where SSMS is injected. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS")
	ESSMSInjectionStage InjectionStage = ESSMSInjectionStage::BeforeBloom;

	/** Global distance & height fog settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS")
	FSSMSGlobalFogSettings GlobalFog;

	/** Screen-space multiple scattering settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SSMS")
	FSSMSScatteringSettings Scattering;

protected:
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
};
