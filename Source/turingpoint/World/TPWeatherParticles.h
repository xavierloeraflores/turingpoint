#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/TPWeather.h"
#include "TPWeatherParticles.generated.h"

class UInstancedStaticMeshComponent;

/** Local, view-owned field. Drops trace a flight path once, then advance to the impact point. */
UCLASS(NotPlaceable, Transient)
class ATPWeatherParticles : public AActor
{
	GENERATED_BODY()
public:
	ATPWeatherParticles();
	virtual void Tick(float DeltaSeconds) override;

private:
	virtual void BeginPlay() override;
	struct FParticle
	{
		FVector Start, Velocity;
		float Age = 0, Lifetime = 0, ImpactTime = 0, Size = 1, Phase = 0;
	};
	void Seed(FParticle& Particle, FVector Eye, bool bDistribute);
	void Configure();
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Field;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<APlayerController> Viewer;
	TWeakObjectPtr<ATPWeather> Weather;
	TArray<FParticle> Particles;
	TArray<FTransform> Transforms;
	TOptional<ETPWeather> Active;
	FVector PreviousEye = FVector::ZeroVector;
};
