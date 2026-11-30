#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ShooterDrone.generated.h"

class AShooterProjectile;
class URadialForceComponent;
class UStaticMeshComponent;

/** Physics-driven quadrotor. The chassis is one rigid body, with four individually hittable rotors. */
UCLASS()
class TURINGPOINT_API AShooterDrone : public APawn
{
	GENERATED_BODY()

public:
	AShooterDrone();
	float GetShotDamageMultiplier() const { return ShotDamageMultiplier; }
	DECLARE_MULTICAST_DELEGATE_TwoParams(FDefeated, APawn*, AController*);
	FDefeated OnDefeated;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved,
		FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

	UPROPERTY(EditDefaultsOnly, Category="Drone|Combat", meta=(ClampMin="1"))
	float HullHealth = 120.0f;

	UPROPERTY(EditDefaultsOnly, Category="Drone|Combat", meta=(ClampMin="1"))
	float RotorHealth = 25.0f;

	float FlightSpeedMultiplier = 1.0f;
	float ShotIntervalMultiplier = 1.0f;
	float ShotDamageMultiplier = 1.0f;
	float MassKg = 12.0f;

private:
	UPROPERTY(VisibleAnywhere, Category="Drone")
	TObjectPtr<UStaticMeshComponent> Chassis;

	UPROPERTY(VisibleAnywhere, Category="Drone")
	TArray<TObjectPtr<UStaticMeshComponent>> Rotors;

	UPROPERTY(VisibleAnywhere, Category="Drone")
	TObjectPtr<URadialForceComponent> Blast;

	UPROPERTY(EditDefaultsOnly, Category="Drone|Combat")
	TSubclassOf<AShooterProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category="Drone|Combat")
	TSubclassOf<AActor> ExplosionEffect;

	UPROPERTY(ReplicatedUsing=RefreshRotors)
	uint8 BrokenRotors = 0;

	UPROPERTY(Replicated)
	bool bCrashing = false;

	bool bExploded = false;
	float RemainingHull = 0.0f;
	float RemainingRotorHP[4] = {};
	float NextScan = 0.0f;
	float NextShot = 0.0f;
	float SpinSpeed = 0.0f;
	FVector Home;
	FVector FlightGoal;
	TWeakObjectPtr<APawn> Target;
	TWeakObjectPtr<AController> CrashInstigator;

	void UpdateTarget(float Time);
	void ApplyFlightForces();
	void FireIfAligned(float Time);
	void StartCrash();
	void Explode();

	UFUNCTION()
	void RefreshRotors();

	UFUNCTION(NetMulticast, Reliable)
	void ShowExplosion(FVector_NetQuantize Location);
};

UCLASS()
class TURINGPOINT_API ASmallShooterDrone : public AShooterDrone
{
	GENERATED_BODY()
public:
	ASmallShooterDrone();
};

UCLASS()
class TURINGPOINT_API ALargeShooterDrone : public AShooterDrone
{
	GENERATED_BODY()
public:
	ALargeShooterDrone();
};
