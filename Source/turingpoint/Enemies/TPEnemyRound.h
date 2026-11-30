#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "TPEnemyRound.generated.h"

class ATPActivityDirector;

UCLASS()
class UEnemyRoundTracer : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UEnemyRoundTracer();
};

UCLASS()
class ATPEnemyRound : public AActor
{
	GENERATED_BODY()

public:
	ATPEnemyRound();
	static void Fire(APawn* Shooter, FVector Origin, FVector Direction, float Range, float Damage,
		ATPActivityDirector* Encounter = nullptr);
	virtual void Tick(float DeltaSeconds) override;

private:
	TWeakObjectPtr<AController> DamageController;
	TWeakObjectPtr<ATPActivityDirector> Director;
	float RemainingRange = 0.f;
	float ImpactDamage = 0.f;
};
