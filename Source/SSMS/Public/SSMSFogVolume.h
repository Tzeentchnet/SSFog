// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "SSMSFogVolume.generated.h"

class USSMSFogComponent;

/**
 * Placeable level actor providing Screen Space Multiple Scattering (SSMS) fog and light scattering.
 */
UCLASS(Blueprintable, hidecategories = (Input, Movement, Collision, Replication, Rendering, HLOD, Physics, Networking, WorldPartition, DataLayers))
class SSMS_API ASSMSFogVolume : public AInfo
{
	GENERATED_BODY()

public:
	ASSMSFogVolume();

	USSMSFogComponent* GetFogComponent() const { return FogComponent; }

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SSMS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USSMSFogComponent> FogComponent;
};
