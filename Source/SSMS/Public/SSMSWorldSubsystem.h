// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SSMSSettings.h"
#include "SSMSWorldSubsystem.generated.h"

class USSMSFogComponent;
class FSSMSSceneViewExtension;

/**
 * Per-world subsystem managing registered SSMS fog components and the world's SceneViewExtension.
 */
UCLASS()
class SSMS_API USSMSWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void RegisterComponent(USSMSFogComponent* Component);
	void UnregisterComponent(USSMSFogComponent* Component);

	/** Populates OutSettings from the highest-priority enabled component in this world. Returns true if one is active. */
	bool GetActiveRenderSettings(FSSMSRenderSettings& OutSettings) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<USSMSFogComponent>> RegisteredComponents;

	TSharedPtr<FSSMSSceneViewExtension, ESPMode::ThreadSafe> ViewExtension;
};
