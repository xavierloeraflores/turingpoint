#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveVector.h"
#include "TPGuardianTypes.generated.h"

class UAnimationAsset;
class UMaterialInterface;
class UParticleSystem;
class USoundBase;
class UStaticMesh;
class UTPGuardianAbility;

UENUM(BlueprintType)
enum class ETPAbilitySlot : uint8 { Melee, Grenade, Class, Ultimate };

UENUM(BlueprintType)
enum class ETPShotMode : uint8 { SingleTrace, AutomaticTrace, ScatterTrace, FluxProjectile };

UENUM(BlueprintType)
enum class ETPWeaponPerk : uint8 { Balanced, QuickCycle, Capacitor };

UENUM(BlueprintType)
enum class ETPAttachment : uint8 { Standard, FocusLens, ExpandedCell };

UENUM(BlueprintType)
enum class ETPWeaponRarity : uint8 { Common, Uncommon, Rare, Legendary, Exotic };

UENUM(BlueprintType)
enum class ETPGuardianAction : uint8 { Fire, Reload, Equip, Melee, Grenade, Class, Ultimate, Mantle, Downed, Interact };

USTRUCT(BlueprintType)
struct FTPGuardianClassDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Health = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Shields = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ImpactResistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FluxResistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ShieldRechargeRate = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float WalkSpeed = 570.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SprintMultiplier = 1.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float JumpVelocity = 570.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 JumpCount = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float AirControl = 0.48f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float GravityScale = 1.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float MantleHeight = 140.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float CooldownScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<UTPGuardianAbility> ClassAbility;
};

USTRUCT(BlueprintType)
struct FTPWeaponPresentation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UStaticMesh> Model;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector ModelScale = FVector(1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRotator ModelRotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector HipOffset = FVector(25, 17, -18);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector AimedOffset = FVector(20, 0, -9);
	// Palm contact points in the static weapon mesh's local space (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector TriggerGrip = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector SupportGrip = FVector(0, 30, 4);
	// Additive first-person handling over normalized reload time, in cm and roll/pitch/yaw degrees.
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRuntimeVectorCurve ReloadTranslation;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FRuntimeVectorCurve ReloadEuler;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> ProjectileMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Idle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Walk;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Run;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Fall;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Fire;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Reload;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UAnimationAsset> Equip;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<USoundBase> FireSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<USoundBase> ReloadSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UParticleSystem> ImpactFX;
};

USTRUCT(BlueprintType)
struct FTPWeaponDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName AmmoType = TEXT("Cell");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETPShotMode Mode = ETPShotMode::SingleTrace;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Capacity = 20;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 StartingReserve = 100;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Pellets = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SecondsPerShot = .15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ReloadSeconds = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Range = 9000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FalloffStarts = 3600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SpreadDegrees = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Recoil = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float CriticalMultiplier = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float AimAssistRadius = 22.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SplashRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ProjectileSpeed = 2850.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ProjectileGravity = .045f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FTPWeaponPresentation Presentation;
};

USTRUCT(BlueprintType)
struct FTPWeaponSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName WeaponId;
	UPROPERTY(BlueprintReadOnly) int32 Magazine = 0;
	UPROPERTY(BlueprintReadOnly) int32 Reserve = 0;
	UPROPERTY(BlueprintReadOnly) int32 RollSeed = 0;
	UPROPERTY(BlueprintReadOnly) int32 Upgrade = 0;
	UPROPERTY(BlueprintReadOnly) float DamageMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly) float ReloadMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly) float ShieldBonus = 0.f;
	UPROPERTY(BlueprintReadOnly) ETPWeaponRarity Rarity = ETPWeaponRarity::Common;
	UPROPERTY(BlueprintReadOnly) ETPWeaponPerk Perk = ETPWeaponPerk::Balanced;
	UPROPERTY(BlueprintReadOnly) ETPAttachment Attachment = ETPAttachment::Standard;
};

USTRUCT(BlueprintType)
struct FTPGuardianHUDState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ClassId;
	UPROPERTY(BlueprintReadOnly) FName WeaponId;
	UPROPERTY(BlueprintReadOnly) FName AmmoType;
	UPROPERTY(BlueprintReadOnly) int32 Power = 1;
	UPROPERTY(BlueprintReadOnly) float Health = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) float Shield = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxShield = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 Magazine = 0;
	UPROPERTY(BlueprintReadOnly) int32 Reserve = 0;
	UPROPERTY(BlueprintReadOnly) int32 ActiveSlot = 0;
	UPROPERTY(BlueprintReadOnly) bool bReloading = false;
	UPROPERTY(BlueprintReadOnly) bool bAiming = false;
	UPROPERTY(BlueprintReadOnly) bool bSliding = false;
	UPROPERTY(BlueprintReadOnly) bool bDowned = false;
	UPROPERTY(BlueprintReadOnly) float LastHitTime = -100.f;
	UPROPERTY(BlueprintReadOnly) bool bLastHitCritical = false;
};

USTRUCT()
struct FTPGuardianStance
{
	GENERATED_BODY()

	UPROPERTY() bool bSprinting = false;
	UPROPERTY() bool bAiming = false;
	UPROPERTY() bool bSliding = false;
	UPROPERTY() bool bMantling = false;
};
