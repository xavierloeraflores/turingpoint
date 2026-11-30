#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/Character.h"
#include "World/TPActivityContent.h"
#include "TPEncounterEnemy.generated.h"

class ATPActivityDirector;
class UTextRenderComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UAIPerceptionComponent;

UCLASS()
class ATPEncounterController : public AAIController
{
	GENERATED_BODY()
public:
	ATPEncounterController();
	APawn* SelectTarget(const ATPActivityDirector* Director) const;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAIPerceptionComponent> Senses;
};

UCLASS()
class TURINGPOINT_API ATPEncounterEnemy : public ACharacter
{
	GENERATED_BODY()
public:
	ATPEncounterEnemy();
	void Configure(ATPActivityDirector* OwnerDirector, ETPEnemyRole InRole, int32 Tier, int32 Players, int32 InOrdinal, bool bEncounterBoss);
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* Source, AActor* Causer) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void DisarmShield();

	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) ETPEnemyRole CombatRole = ETPEnemyRole::Rifle;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) bool bIsBoss = false;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) float Health = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) float MaxHealth = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) bool bShielded = false;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) bool bWindingUp = false;
	UPROPERTY(ReplicatedUsing=OnRep_Appearance, BlueprintReadOnly) FName Faction;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 Phase = 0;

private:
	UFUNCTION() void OnRep_Appearance();
	void Think(float Now);
	void ResolveAttack(float Now);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Nameplate;
	UPROPERTY() TObjectPtr<UMaterialInterface> ShapeMaterial;
	UPROPERTY(Transient) TObjectPtr<ATPActivityDirector> Director;
	TWeakObjectPtr<APawn> CurrentTarget;
	FVector Waypoint = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	FVector AimPoint = FVector::ZeroVector;
	FVector LastSeen = FVector::ZeroVector;
	float LastSeenAt = -100;
	float NextThink = 0;
	float NextAction = 0;
	float ReleaseTime = 0;
	float DamageScale = 1;
	int32 Ordinal = 0;
	bool bMoving = false;
};
