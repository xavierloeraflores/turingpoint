#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TPFluxProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UProjectileMovementComponent;

UCLASS()
class TURINGPOINT_API ATPFluxProjectile : public AActor
{
	GENERATED_BODY()
public:
	ATPFluxProjectile();
	// Configure a deferred spawn before FinishSpawning. Heading comes from the spawn transform.
	void Configure(float InDamage, float InRadius, float InSpeed, float Gravity, AController* InController, UMaterialInterface* Material);
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
	virtual void BeginPlay() override;
private:
	UPROPERTY() TObjectPtr<USphereComponent> Collision;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(ReplicatedUsing=OnRep_Material) TObjectPtr<UMaterialInterface> ProjectileMaterial;
	UFUNCTION() void OnRep_Material();
	UPROPERTY() TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY() TObjectPtr<AController> DamageController;
	float Damage = 35.f;
	float Radius = 150.f;
	bool bImpacted = false;
	bool ApplySplash(const FVector& Origin);
	UFUNCTION() void OnStopped(const FHitResult& Hit);
};
