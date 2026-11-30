#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Character.h"
#include "RevenantEnemy.generated.h"

class UAnimSequence;
class UPointLightComponent;
class USoundBase;

/** Times are seconds from the beginning of the authored attack clip. */
UCLASS(BlueprintType)
class TURINGPOINT_API URevenantLoadout : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Appearance") TObjectPtr<USkeletalMesh> Body;
	/** Optional equipment bound to the same skeleton as Body. */
	UPROPERTY(EditAnywhere, Category="Appearance") TObjectPtr<USkeletalMesh> Equipment;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Idle;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Walk;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Run;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Sprint;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> CrouchIdle;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Trip;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> RollLeft;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> RollRight;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Reload;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Attack;
	/** Authored against the same contact window or volley times as Attack. */
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> AlternateAttack;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> HitReaction;
	UPROPERTY(EditAnywhere, Category="Motion") TObjectPtr<UAnimSequence> Death;
	UPROPERTY(EditAnywhere, Category="Combat") float MaxHealth = 120.f;
	UPROPERTY(EditAnywhere, Category="Combat") float HeadshotMultiplier = 3.f;
	UPROPERTY(EditAnywhere, Category="Combat") float MoveSpeed = 230.f;
	UPROPERTY(EditAnywhere, Category="Combat") float SightRange = 2000.f;
	UPROPERTY(EditAnywhere, Category="Combat") float AttackRange = 96.f;
	UPROPERTY(EditAnywhere, Category="Combat") float RecoveryTime = .65f;
	UPROPERTY(EditAnywhere, Category="Combat") float Damage = 24.f;
	UPROPERTY(EditAnywhere, Category="Combat") FName AttackSocket;
	UPROPERTY(EditAnywhere, Category="Combat|Melee") float ContactStart = .32f;
	UPROPERTY(EditAnywhere, Category="Combat|Melee") float ContactEnd = .63f;
	UPROPERTY(EditAnywhere, Category="Combat|Melee") float ContactRadius = 12.f;
	/** An empty list selects a melee strike. Each entry otherwise fires one volley. */
	UPROPERTY(EditAnywhere, Category="Combat|Ranged") TArray<float> FireTimes;
	UPROPERTY(EditAnywhere, Category="Combat|Ranged") int32 Pellets = 1;
	/** One round per volley. Zero preserves unlimited ammunition on older loadouts. */
	UPROPERTY(EditAnywhere, Category="Combat|Ranged", meta=(ClampMin="0")) int32 MagazineSize = 0;
	UPROPERTY(EditAnywhere, Category="Combat|Ranged") float SpreadDegrees = 1.f;
	UPROPERTY(EditAnywhere, Category="Combat|Ranged") TObjectPtr<USoundBase> ShotSound;
	UPROPERTY(EditAnywhere, Category="Combat|Ranged") bool bChargeOptic = false;
};

UENUM()
enum class ERevenantMotion : uint8
{
	Idle, Walk, Attack, Flinch, Dead, Run, Sprint, Crouch, Trip, RollLeft, RollRight, Reload, AlternateAttack
};

USTRUCT()
struct FRevenantMotionState
{
	GENERATED_BODY()
	UPROPERTY() ERevenantMotion Motion = ERevenantMotion::Idle;
	UPROPERTY() float StartedAt = 0.f;
};

/** One placed, authoritative combatant. The level references its loadout for cooking. */
UCLASS()
class TURINGPOINT_API ARevenantEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ARevenantEnemy();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category="Revenant") TObjectPtr<URevenantLoadout> Loadout;
	bool IsDefeated() const { return Playback.Motion == ERevenantMotion::Dead; }
	ERevenantMotion GetMotion() const { return Playback.Motion; }
	UAnimSequence* GetMotionClip() const;
	float GetMotionAge() const;
	const APawn* GetLookTarget() const { return VisiblePlayer.Get(); }
	bool bHuntPlayers = false;
	DECLARE_MULTICAST_DELEGATE_TwoParams(FDefeated, APawn*, AController*);
	FDefeated OnDefeated;

private:
	UPROPERTY(VisibleAnywhere, Category="Revenant") TObjectPtr<USkeletalMeshComponent> EquipmentMesh;
	UPROPERTY(VisibleAnywhere, Category="Revenant") TObjectPtr<UPointLightComponent> MuzzleLight;
	UPROPERTY(ReplicatedUsing=OnRep_Playback) FRevenantMotionState Playback;
	UPROPERTY(Replicated) TWeakObjectPtr<APawn> VisiblePlayer;
	TWeakObjectPtr<APawn> Target;
	FVector LastSeenLocation = FVector::ZeroVector;
	FVector PreviousContact = FVector::ZeroVector;
	float Health = 0.f;
	float LostTargetAt = -10.f;
	float NextDecision = 0.f;
	float NextAttack = 0.f;
	float NextStagger = 0.f;
	float LastShotFX = -10.f;
	float NextDodge = 0.f;
	bool bRollTravelling = false;
	FVector RollDirection = FVector::ZeroVector;
	int32 RoundsLeft = 0;
	bool bAlternateNext = false;
	int32 ShotIndex = 0;
	bool bDirectApproach = false;
	bool bMadeContact = false;

	float ServerTime() const;
	void ApplyAppearance();
	void Decide(float Now);
	void StopApproach();
	void Approach();
	void UpdateGait(double DistanceBeyondRange);
	bool TryRoll();
	void AdvanceRoll(float Age);
	void FaceTarget(float DeltaSeconds);
	bool CanSee(const APawn* Pawn) const;
	void SetMotion(ERevenantMotion Motion);
	UFUNCTION() void OnRep_Playback();
	void AdvanceAttack(float Age);
	void Strike(const FVector& Start, const FVector& End);
	void FireVolley();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot();
};
