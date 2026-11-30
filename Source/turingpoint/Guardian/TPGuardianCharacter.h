#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameFramework/Character.h"
#include "Guardian/TPGuardianTypes.h"
#include "TPGuardianCharacter.generated.h"

class ATPGuardianCharacter;
class UAnimSequence;
class UAbilitySystemComponent;
class UCameraComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UGameplayEffect;
class UInputMappingContext;
class UStaticMeshComponent;
class UTPGuardianAttributes;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTPGuardianDowned, ATPGuardianCharacter*, Guardian, AController*, InstigatorController);

enum class ETPGuardianInput : uint8
{
	Jump, Sprint, Crouch, Aim, Fire, Reload, First, Second, Third, Next, Previous, Melee, Grenade, Class, Ultimate
};

UCLASS()
class TURINGPOINT_API ATPGuardianCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATPGuardianCharacter();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Profile operations are authority-only and safe to repeat. Unknown IDs leave the corresponding selection intact.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Guardian|Loadout")
	void ApplyProfileLoadout(FName ClassId, FName WeaponId, int32 Power);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Guardian|Loadout")
	bool SetWeaponRoll(FName WeaponId, int32 RollSeed, int32 Upgrade, ETPWeaponRarity Rarity, ETPAttachment Attachment);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Guardian|Loadout")
	void SetSlotModifiers(int32 Slot, float DamageMultiplier, float ReloadMultiplier, float ShieldBonus,
		int32 UpgradeRank = 0, ETPWeaponRarity Rarity = ETPWeaponRarity::Common, FName WeaponId = NAME_None);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Guardian|Abilities")
	void SetAbilityUnlocked(ETPAbilitySlot Slot, bool bUnlocked);
	UFUNCTION(BlueprintPure, Category="Guardian|Abilities") bool IsAbilityUnlocked(ETPAbilitySlot Slot) const;
	UFUNCTION(BlueprintPure, Category="Guardian|Abilities") float GetAbilityCooldownRemaining(ETPAbilitySlot Slot) const;
	UFUNCTION(BlueprintPure, Category="Guardian|HUD") FTPGuardianHUDState GetGuardianHUDState() const;
	UFUNCTION(BlueprintPure, Category="Guardian|Loadout") TArray<FTPWeaponSlot> GetWeaponSlots() const { return WeaponSlots; }
	UFUNCTION(BlueprintPure, Category="Guardian") bool IsDowned() const { return bDowned; }
	UFUNCTION(BlueprintCallable, Category="Guardian|Camera") void SetBaseFOV(float Degrees);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Guardian|Animation") void PlayInteraction();
	UPROPERTY(BlueprintAssignable, Category="Guardian") FTPGuardianDowned OnGuardianDowned;

	UAnimSequence* GetPortraitIdle() const { return PortraitIdle; }
	const FTPWeaponDefinition* FindWeapon(FName Id) const;

	int32 MagazineCapacity(const FTPWeaponSlot& Slot, const FTPWeaponDefinition& Def) const;

	// Native server-side primitives also used by the granted GAS abilities.
	void FinishGuardianAbility(ETPAbilitySlot Slot, float Seconds);
	bool LaunchFlux(float BaseDamage, float Radius, float Speed, float Gravity, UMaterialInterface* ProjectileMaterial = nullptr);
	void StrikeForward();
	static bool IsCombatTarget(const AActor* Target);
	void ApplyGuardianEffect(TSubclassOf<UGameplayEffect> Effect, float Magnitude, float Seconds = 0.f,
		FGameplayTag GrantedTag = FGameplayTag(), AActor* Source = nullptr);
	UFUNCTION(Client, Unreliable) void ConfirmHit(bool bCritical);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_Controller() override;
	virtual void UnPossessed() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

	UPROPERTY(EditDefaultsOnly, Category="Guardian|Classes") TArray<FTPGuardianClassDefinition> Classes;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Weapons") TArray<FTPWeaponDefinition> Weapons;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Weapons") TArray<FName> StartingWeapons;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Camera", meta=(ClampMin="60", ClampMax="120")) float BaseFOV = 96.f;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Camera") float AimedFOV = 68.f;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Camera") float MovementBob = 1.2f;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Animation") TMap<ETPGuardianAction, TObjectPtr<UAnimationAsset>> ActionAnimations;
	UPROPERTY(EditDefaultsOnly, Category="Guardian|Combat") float ShieldRechargeDelay = 5.f;

private:
	friend class FTPGuardianNetworkTest;
	UPROPERTY() TObjectPtr<UAnimSequence> PortraitIdle;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<UAbilitySystemComponent> Abilities;
	UPROPERTY() TObjectPtr<UTPGuardianAttributes> Attributes;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<UStaticMeshComponent> ViewWeapon;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<USkeletalMeshComponent> TriggerArm;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<USkeletalMeshComponent> SupportArm;
	UPROPERTY(VisibleAnywhere, Category="Guardian") TObjectPtr<UStaticMeshComponent> WorldWeapon;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Tracer;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> InputContext;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> BoundInputSubsystem;

	UPROPERTY(ReplicatedUsing=OnRep_Class) FName EquippedClass = TEXT("Warden");
	UPROPERTY(Replicated) int32 EquipmentPower = 1;
	UPROPERTY(Replicated) TArray<FTPWeaponSlot> WeaponSlots;
	UPROPERTY(ReplicatedUsing=OnRep_Weapon) FName EquippedWeapon = TEXT("PulseCarbine");
	UPROPERTY(Replicated) int32 ActiveSlot = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Stance) FTPGuardianStance Stance;
	UPROPERTY(Replicated) bool bReloading = false;
	UPROPERTY(ReplicatedUsing=OnRep_Downed) bool bDowned = false;
	UPROPERTY(Replicated) uint8 UnlockedAbilityMask = 0x0f;

	TArray<FGameplayAbilitySpecHandle> AbilityHandles;
	FTimerHandle FireTimer, ReloadTimer, SlideTimer, MantleTimer, RechargeTimer, RespawnTimer;
	bool bInitializedLoadout = false;
	bool bTriggerHeld = false;
	bool bCrouchHeld = false;
	FVector MantleDestination = FVector::ZeroVector;
	float NextShotTime = 0.f;
	float LastDamageTime = -100.f;
	float LastHitTime = -100.f;
	bool bLastHitCritical = false;

	// Cosmetic state is local to each viewer.
	ETPGuardianAction CurrentAction = ETPGuardianAction::Equip;
	float ActionStart = -10.f;
	float ActionSeconds = 0.f;
	float BobPhase = 0.f;
	float Kick = 0.f;
	float AimAlpha = 0.f;
	float TracerUntil = -1.f;
	TWeakObjectPtr<UAnimationAsset> PlayingLocomotion;

	void BuildCatalog();
	void InitializeLoadout();
	const FTPGuardianClassDefinition* FindClassDefinition(FName Id) const;
	const FTPWeaponSlot* CurrentSlot() const;
	void ApplyClassPassives(bool bInitial);
	void GrantAbilities();
	void UpdateMovement();
	void RegenerateShield();
	void BecomeDowned(AController* InstigatorController);
	void DefaultRespawn();
	UFUNCTION() void OnRep_Class();
	UFUNCTION() void OnRep_Stance();
	UFUNCTION() void OnRep_Weapon();
	UFUNCTION() void OnRep_Downed();

	void RemoveInputContext();
	void Move(const FInputActionValue& Value);
	void MouseLook(const FInputActionValue& Value);
	void StickLook(const FInputActionValue& Value);
	void InputCommand(ETPGuardianInput Command, bool bPressed);
	UFUNCTION(Server, Reliable) void ServerSetStance(bool bSprint, bool bAim);
	UFUNCTION(Server, Reliable) void ServerCrouchInput(bool bPressed);
	UFUNCTION(Server, Reliable) void ServerTryMantle();
	bool FindMantleTarget(FVector& Out) const;
	void EndSlide();
	void FinishMantleCrossing();
	void EndMantle();

	UFUNCTION(Server, Reliable) void ServerTrigger(bool bHeld);
	UFUNCTION(Server, Reliable) void ServerReload();
	UFUNCTION(Server, Reliable) void ServerEquipSlot(int32 Index);
	UFUNCTION(Server, Reliable) void ServerUseAbility(ETPAbilitySlot Slot);
	void EndFire();
	void FireShot();
	void CompleteReload();
	void CancelReload();
	void EquipSlot(int32 Index);
	void ReturnExcessAmmo(FTPWeaponSlot& Slot, const FTPWeaponDefinition& Def);
	float PowerMultiplier() const;
	FHitResult TraceShot(const FVector& Start, const FVector& Direction, const FTPWeaponDefinition& Def) const;
	UFUNCTION(NetMulticast, Unreliable) void MulticastAction(ETPGuardianAction Action, float Seconds);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(FVector_NetQuantize EndPoint, bool bImpact);
	void Animate(float DeltaSeconds);
};
