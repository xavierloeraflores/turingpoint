#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPGuardianAbility.h"
#include "Guardian/TPGuardianAttributes.h"
#include "Guardian/TPGuardianEffects.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ATPGuardianCharacter::ATPGuardianCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bUseControllerRotationYaw = true;
	GetCapsuleComponent()->InitCapsuleSize(36.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(56.f);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -92.f), FRotator(0, -90.f, 0));
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"));
	GetMesh()->SetSkeletalMesh(Body.Object);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("GuardianCamera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0, 0, 64.f));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(BaseFOV);
	ViewWeapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewWeapon"));
	ViewWeapon->SetupAttachment(Camera);
	ViewWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ViewWeapon->SetOnlyOwnerSee(true);
	ViewWeapon->SetCastShadow(false);
	ViewWeapon->SetRelativeLocation(FVector(25.f, 17.f, -18.f));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> RightArm(TEXT("/Game/FirstPerson/Meshes/SKM_Quinn_Arm_R"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> LeftArm(TEXT("/Game/FirstPerson/Meshes/SKM_Quinn_Arm_L"));
	TriggerArm = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("TriggerArm"));
	SupportArm = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SupportArm"));
	TriggerArm->SetSkeletalMesh(RightArm.Object);
	SupportArm->SetSkeletalMesh(LeftArm.Object);
	for (USkeletalMeshComponent* Arm : {TriggerArm.Get(), SupportArm.Get()})
	{
		Arm->SetupAttachment(ViewWeapon);
		Arm->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Arm->SetOnlyOwnerSee(true);
		Arm->SetCastShadow(false);
		Arm->SetCollisionProfileName(TEXT("NoCollision"));
		Arm->SetGenerateOverlapEvents(false);
	}
	WorldWeapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedWeapon"));
	WorldWeapon->SetupAttachment(GetMesh(), TEXT("hand_r"));
	WorldWeapon->SetOwnerNoSee(true);
	WorldWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tracer = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShotTracer"));
	Tracer->SetupAttachment(GetRootComponent());
	Tracer->SetAbsolute(true, true, true);
	Tracer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tracer->SetCastShadow(false);
	Tracer->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Beam(TEXT("/Engine/BasicShapes/Cube"));
	Tracer->SetStaticMesh(Beam.Object);

	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("GuardianAbilities"));
	Abilities->SetIsReplicated(true);
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	Attributes = CreateDefaultSubobject<UTPGuardianAttributes>(TEXT("GuardianAttributes"));
	BuildCatalog();
}

UAbilitySystemComponent* ATPGuardianCharacter::GetAbilitySystemComponent() const { return Abilities; }

void ATPGuardianCharacter::BeginPlay()
{
	Super::BeginPlay();
	Abilities->InitAbilityActorInfo(this, this);
	Abilities->GetGameplayAttributeValueChangeDelegate(UTPGuardianAttributes::GetSpeedMultiplierAttribute())
		.AddWeakLambda(this, [this](const FOnAttributeChangeData&) { UpdateMovement(); });
	InitializeLoadout();
	UpdateMovement();
	OnRep_Weapon();
	if (HasAuthority()) GetWorldTimerManager().SetTimer(RechargeTimer, this, &ThisClass::RegenerateShield, .25f, true);
}

void ATPGuardianCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	Abilities->InitAbilityActorInfo(this, this);
	InitializeLoadout();
}

void ATPGuardianCharacter::OnRep_Controller()
{
	Super::OnRep_Controller();
	Abilities->InitAbilityActorInfo(this, this);
	if (!IsLocallyControlled()) RemoveInputContext();
}

void ATPGuardianCharacter::UnPossessed()
{
	RemoveInputContext();
	EndFire();
	CancelReload();
	bCrouchHeld = false;
	EndSlide();
	EndMantle();
	UnCrouch();
	Stance = FTPGuardianStance();
	UpdateMovement();
	Super::UnPossessed();
}

void ATPGuardianCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveInputContext();
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(Reason);
}

void ATPGuardianCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, EquippedClass);
	DOREPLIFETIME(ThisClass, EquippedWeapon);
	DOREPLIFETIME(ThisClass, EquipmentPower);
	DOREPLIFETIME_CONDITION(ThisClass, WeaponSlots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, ActiveSlot, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, UnlockedAbilityMask, COND_OwnerOnly);
	DOREPLIFETIME(ThisClass, bReloading);
	DOREPLIFETIME(ThisClass, Stance);
	DOREPLIFETIME(ThisClass, bDowned);
}

void ATPGuardianCharacter::ApplyClassPassives(bool bInitial)
{
	const auto* Def = FindClassDefinition(EquippedClass);
	if (!Def) return;
	const float HealthFraction = bInitial ? 1.f : Attributes->GetHealth() / FMath::Max(1.f, Attributes->GetMaxHealth());
	const float ShieldFraction = bInitial ? 1.f : Attributes->GetShield() / FMath::Max(1.f, Attributes->GetMaxShield());
	const auto* EquippedSlot = CurrentSlot();
	const float ShieldCapacity = Def->Shields + (EquippedSlot ? EquippedSlot->ShieldBonus : 0.f);
	Attributes->SetMaxHealth(FMath::Max(1.f, Def->Health));
	Attributes->SetMaxShield(FMath::Max(0.f, ShieldCapacity));
	Attributes->SetHealth(Attributes->GetMaxHealth() * FMath::Clamp(HealthFraction, 0.f, 1.f));
	Attributes->SetShield(Attributes->GetMaxShield() * FMath::Clamp(ShieldFraction, 0.f, 1.f));
	Attributes->SetImpactResistance(Def->ImpactResistance);
	Attributes->SetFluxResistance(Def->FluxResistance);
	UpdateMovement();
}

void ATPGuardianCharacter::GrantAbilities()
{
	for (const auto Handle : AbilityHandles) Abilities->ClearAbility(Handle);
	AbilityHandles.Reset();
	const auto* Def = FindClassDefinition(EquippedClass);
	const TSubclassOf<UTPGuardianAbility> Types[] = {UTPMeleeAbility::StaticClass(), UTPGrenadeAbility::StaticClass(),
		Def ? Def->ClassAbility : TSubclassOf<UTPGuardianAbility>(), UTPUltimateAbility::StaticClass()};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Types); ++Index)
	{
		AbilityHandles.Add(Types[Index] ? Abilities->GiveAbility(FGameplayAbilitySpec(Types[Index], 1, Index, this)) : FGameplayAbilitySpecHandle());
	}
}

void ATPGuardianCharacter::SetAbilityUnlocked(ETPAbilitySlot Slot, bool bUnlocked)
{
	const uint8 Index = static_cast<uint8>(Slot);
	if (!HasAuthority() || Index > static_cast<uint8>(ETPAbilitySlot::Ultimate)) return;
	const uint8 Mask = 1 << Index;
	if (bUnlocked) UnlockedAbilityMask |= Mask;
	else UnlockedAbilityMask &= ~Mask;
	ForceNetUpdate();
}

bool ATPGuardianCharacter::IsAbilityUnlocked(ETPAbilitySlot Slot) const
{
	const uint8 Index = static_cast<uint8>(Slot);
	return Index <= static_cast<uint8>(ETPAbilitySlot::Ultimate) && (UnlockedAbilityMask & (1 << Index)) != 0;
}

void ATPGuardianCharacter::ServerUseAbility_Implementation(ETPAbilitySlot Slot)
{
	const int32 Index = static_cast<int32>(Slot);
	if (!bDowned && !Stance.bMantling && IsAbilityUnlocked(Slot) && AbilityHandles.IsValidIndex(Index))
	{
		Abilities->TryActivateAbility(AbilityHandles[Index]);
	}
}

void ATPGuardianCharacter::ApplyGuardianEffect(TSubclassOf<UGameplayEffect> Effect, float Magnitude,
	float Seconds, FGameplayTag GrantedTag, AActor* Source)
{
	if (!HasAuthority() || !Effect) return;
	auto Context = Abilities->MakeEffectContext();
	if (Source) Context.AddInstigator(Source, Source);
	const auto Spec = Abilities->MakeOutgoingSpec(Effect, 1.f, Context);
	if (!Spec.IsValid()) return;
	Spec.Data->SetSetByCallerMagnitude(TPGuardianEffects::Magnitude(), Magnitude);
	if (Seconds > 0.f) Spec.Data->SetSetByCallerMagnitude(TPGuardianEffects::Duration(), Seconds);
	if (GrantedTag.IsValid()) Spec.Data->DynamicGrantedTags.AddTag(GrantedTag);
	Abilities->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

void ATPGuardianCharacter::FinishGuardianAbility(ETPAbilitySlot Slot, float Seconds)
{
	const auto* Def = FindClassDefinition(EquippedClass);
	ApplyGuardianEffect(UTPGuardianCooldownEffect::StaticClass(), 0.f,
		FMath::Max(.05f, Seconds * (Def ? Def->CooldownScale : 1.f)), TPGuardianEffects::Cooldown(Slot));
	const ETPGuardianAction Actions[] = {ETPGuardianAction::Melee, ETPGuardianAction::Grenade, ETPGuardianAction::Class, ETPGuardianAction::Ultimate};
	MulticastAction(Actions[static_cast<uint8>(Slot)], Slot == ETPAbilitySlot::Ultimate ? .85f : .42f);
}

float ATPGuardianCharacter::GetAbilityCooldownRemaining(ETPAbilitySlot Slot) const
{
	const FGameplayTag Tag = TPGuardianEffects::Cooldown(Slot);
	if (!Tag.IsValid()) return 0.f;
	const auto Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag));
	const auto Durations = Abilities->GetActiveEffectsTimeRemaining(Query);
	float Remaining = 0.f;
	for (const float Time : Durations) Remaining = FMath::Max(Remaining, Time);
	return Remaining;
}

float ATPGuardianCharacter::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority() || bDowned || !CanBeDamaged() || !FMath::IsFinite(Amount) || Amount <= 0.f) return 0.f;
	InitializeLoadout();
	const float Delivered = Super::TakeDamage(Amount, Event, InstigatorController, Causer);
	if (Delivered <= 0.f) return 0.f;
	const bool bFlux = Event.DamageTypeClass && Event.DamageTypeClass->IsChildOf(UTPFluxDamage::StaticClass());
	const float Resistance = bFlux ? Attributes->GetFluxResistance() : Attributes->GetImpactResistance();
	const float Before = Attributes->GetShield() + Attributes->GetHealth();
	const float Damage = Delivered * (1.f - FMath::Clamp(Resistance, -.75f, .85f));
	AActor* Source = InstigatorController && InstigatorController->GetPawn() ? InstigatorController->GetPawn() : Causer;
	ApplyGuardianEffect(UTPIncomingDamageEffect::StaticClass(), Damage, 0.f, FGameplayTag(), Source);
	LastDamageTime = GetWorld()->GetTimeSeconds();
	const float Lost = Before - (Attributes->GetShield() + Attributes->GetHealth());
	if (Attributes->GetHealth() <= 0.f) BecomeDowned(InstigatorController);
	else if (bFlux) ApplyGuardianEffect(UTPGuardianExposureEffect::StaticClass(), 0.f, 3.5f, FGameplayTag(), Source);
	return Lost;
}

void ATPGuardianCharacter::RegenerateShield()
{
	const auto* Def = FindClassDefinition(EquippedClass);
	if (!bDowned && Def && Attributes->GetShield() < Attributes->GetMaxShield() &&
		GetWorld()->GetTimeSeconds() - LastDamageTime >= ShieldRechargeDelay)
	{
		ApplyGuardianEffect(UTPRestoreShieldEffect::StaticClass(), Def->ShieldRechargeRate * .25f);
	}
}

void ATPGuardianCharacter::BecomeDowned(AController* InstigatorController)
{
	if (bDowned) return;
	bDowned = true;
	EndFire();
	CancelReload();
	EndSlide();
	EndMantle();
	Stance = FTPGuardianStance();
	Abilities->CancelAllAbilities();
	OnRep_Downed();
	ForceNetUpdate();
	if (OnGuardianDowned.IsBound()) OnGuardianDowned.Broadcast(this, InstigatorController);
	else GetWorldTimerManager().SetTimer(RespawnTimer, this, &ThisClass::DefaultRespawn, 4.f);
}

void ATPGuardianCharacter::DefaultRespawn()
{
	if (auto* Mode = GetWorld()->GetAuthGameMode(); Mode && Controller)
	{
		AController* Previous = Controller;
		Previous->UnPossess();
		Mode->RestartPlayer(Previous);
	}
	Destroy();
}

void ATPGuardianCharacter::OnRep_Downed()
{
	if (!bDowned) return;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ViewWeapon->SetVisibility(false, true);
	WorldWeapon->SetVisibility(false);
	GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, -75.f));
}

void ATPGuardianCharacter::OnRep_Class() { UpdateMovement(); }
void ATPGuardianCharacter::OnRep_Stance()
{
	UpdateMovement();
	if (IsLocallyControlled() && !bCrouchHeld && !Stance.bSliding) UnCrouch();
}

void ATPGuardianCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer) Animate(DeltaSeconds);
}

void ATPGuardianCharacter::SetBaseFOV(float Degrees)
{
	if (FMath::IsFinite(Degrees)) BaseFOV = FMath::Clamp(Degrees, 60.f, 120.f);
}

void ATPGuardianCharacter::PlayInteraction()
{
	if (HasAuthority() && !bDowned) MulticastAction(ETPGuardianAction::Interact, .45f);
}

void ATPGuardianCharacter::ConfirmHit_Implementation(bool bCritical)
{
	LastHitTime = GetWorld()->GetTimeSeconds();
	bLastHitCritical = bCritical;
}

FTPGuardianHUDState ATPGuardianCharacter::GetGuardianHUDState() const
{
	FTPGuardianHUDState State;
	State.ClassId = EquippedClass;
	State.Power = EquipmentPower;
	State.Health = Attributes->GetHealth();
	State.MaxHealth = Attributes->GetMaxHealth();
	State.Shield = Attributes->GetShield();
	State.MaxShield = Attributes->GetMaxShield();
	State.ActiveSlot = ActiveSlot;
	State.WeaponId = EquippedWeapon;
	if (const auto* Def = FindWeapon(EquippedWeapon)) State.AmmoType = Def->AmmoType;
	if (const auto* Slot = CurrentSlot())
	{
		State.Magazine = Slot->Magazine;
		State.Reserve = Slot->Reserve;
	}
	State.bReloading = bReloading;
	State.bAiming = Stance.bAiming;
	State.bSliding = Stance.bSliding;
	State.bDowned = bDowned;
	State.LastHitTime = LastHitTime;
	State.bLastHitCritical = bLastHitCritical;
	return State;
}
