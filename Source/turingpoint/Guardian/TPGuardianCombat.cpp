#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPFluxProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	bool IsCritical(const FHitResult& Hit)
	{
		if (Hit.BoneName == TEXT("head") || (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("WeakPoint")))) return true;
		const auto* Target = Cast<ACharacter>(Hit.GetActor());
		if (!Target || Target->GetCapsuleComponent() != Hit.GetComponent()) return false;
		const auto* Capsule = Target->GetCapsuleComponent();
		return Hit.ImpactPoint.Z > Capsule->GetComponentLocation().Z + Capsule->GetScaledCapsuleHalfHeight() * .67f;
	}

}

bool ATPGuardianCharacter::IsCombatTarget(const AActor* Target)
{
	return Target && (Target->IsA<APawn>() || Target->ActorHasTag(TEXT("Enemy")) || Target->ActorHasTag(TEXT("Damageable")));
}

void ATPGuardianCharacter::EndFire()
{
	bTriggerHeld = false;
	GetWorldTimerManager().ClearTimer(FireTimer);
}

void ATPGuardianCharacter::ServerTrigger_Implementation(bool bHeld)
{
	if (!bHeld)
	{
		EndFire();
		return;
	}
	if (bTriggerHeld || bDowned || bReloading || Stance.bMantling) return;
	bTriggerHeld = true;
	FireShot();
}

FHitResult ATPGuardianCharacter::TraceShot(const FVector& Start, const FVector& Direction, const FTPWeaponDefinition& Def) const
{
	const FVector End = Start + Direction * Def.Range;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(GuardianShot), true, this);
	FHitResult Direct;
	GetWorld()->LineTraceSingleByChannel(Direct, Start, End, ECC_Visibility, Query);
	if (!Stance.bAiming || Def.AimAssistRadius <= 0.f || Def.Mode == ETPShotMode::ScatterTrace || IsCombatTarget(Direct.GetActor())) return Direct;

	// The assist corridor stops at the first obstruction. A second visibility
	// trace must hit the candidate itself before it can receive the shot.
	const FVector Limit = Direct.bBlockingHit ? FVector(Direct.ImpactPoint) : End;
	TArray<FHitResult> Nearby;
	GetWorld()->SweepMultiByObjectType(Nearby, Start, Limit, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Def.AimAssistRadius), Query);
	for (const auto& Candidate : Nearby)
	{
		auto* Target = Candidate.GetActor();
		if (!IsCombatTarget(Target)) continue;
		FHitResult Visible;
		if (GetWorld()->LineTraceSingleByChannel(Visible, Start, Target->GetActorLocation(), ECC_Visibility, Query)
			&& Visible.GetActor() == Target) return Visible;
	}
	return Direct;
}

void ATPGuardianCharacter::FireShot()
{
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!bTriggerHeld || !Controller || bDowned || bReloading || Stance.bMantling || !Def || !WeaponSlots.IsValidIndex(ActiveSlot))
	{
		EndFire();
		return;
	}
	const bool bAutomatic = Def->Mode == ETPShotMode::AutomaticTrace;
	const float Now = GetWorld()->GetTimeSeconds();
	const float Wait = NextShotTime - Now;
	if (Wait > KINDA_SMALL_NUMBER)
	{
		if (bAutomatic) GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::FireShot, Wait);
		return;
	}
	auto& Slot = WeaponSlots[ActiveSlot];
	if (Slot.Magazine <= 0)
	{
		EndFire();
		ServerReload();
		return;
	}

	const float PerkDamage = Slot.Perk == ETPWeaponPerk::Capacitor ? 1.09f : 1.f;
	const float GearBonus = 1.f + Slot.Upgrade * .035f + static_cast<uint8>(Slot.Rarity) * .025f;
	const float BaseDamage = Def->Damage * GearBonus * PerkDamage * Slot.DamageMultiplier;
	const FVector Start = GetPawnViewLocation();
	const FVector Aim = GetBaseAimRotation().Vector();
	FVector Endpoint = Start + Aim * Def->Range;
	bool bImpact = false;
	if (Def->Mode == ETPShotMode::FluxProjectile)
	{
		if (!LaunchFlux(BaseDamage, Def->SplashRadius, Def->ProjectileSpeed, Def->ProjectileGravity, Def->Presentation.ProjectileMaterial))
		{
			EndFire();
			return;
		}
	}
	else
	{
		const float Spread = Def->SpreadDegrees * (Stance.bAiming ? .32f : 1.f)
			* (Slot.Attachment == ETPAttachment::FocusLens ? .7f : 1.f)
			* (GetCharacterMovement()->IsFalling() ? 1.5f : 1.f);
		const int32 Rays = Def->Mode == ETPShotMode::ScatterTrace ? FMath::Clamp(Def->Pellets, 1, 24) : 1;
		bool bHitTarget = false;
		bool bAnyCritical = false;
		for (int32 Index = 0; Index < Rays; ++Index)
		{
			const FVector Direction = FMath::VRandCone(Aim, FMath::DegreesToRadians(Spread));
			const FHitResult Hit = TraceShot(Start, Direction, *Def);
			if (Index == 0)
			{
				Endpoint = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : Start + Direction * Def->Range;
				bImpact = Hit.bBlockingHit;
			}
			if (!Hit.GetActor()) continue;
			const bool bCritical = IsCritical(Hit);
			const float Fade = FMath::GetMappedRangeValueClamped(FVector2D(Def->FalloffStarts, Def->Range),
				FVector2D(1.f, .38f), FVector::Distance(Start, Hit.ImpactPoint));
			const float Damage = BaseDamage * PowerMultiplier() * Fade * (bCritical ? Def->CriticalMultiplier : 1.f);
			const bool bRegistered = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Damage, Direction, Hit, Controller, this,
				UDamageType::StaticClass()) > 0.f && IsCombatTarget(Hit.GetActor());
			bHitTarget |= bRegistered;
			bAnyCritical |= bRegistered && bCritical;
		}
		if (bHitTarget) ConfirmHit(bAnyCritical);
	}
	--Slot.Magazine;
	const float Cycle = FMath::Max(.06f, Def->SecondsPerShot * (Slot.Perk == ETPWeaponPerk::QuickCycle ? .91f : 1.f));
	NextShotTime = Now + Cycle;
	MulticastShot(Endpoint, bImpact);
	ForceNetUpdate();
	if (bAutomatic) GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::FireShot, Cycle);
}

bool ATPGuardianCharacter::LaunchFlux(float BaseDamage, float Radius, float Speed, float Gravity, UMaterialInterface* ProjectileMaterial)
{
	if (!HasAuthority() || bDowned) return false;
	const FTransform Spawn(GetBaseAimRotation(), GetPawnViewLocation());
	auto* Bolt = GetWorld()->SpawnActorDeferred<ATPFluxProjectile>(ATPFluxProjectile::StaticClass(), Spawn, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Bolt) return false;
	Bolt->Configure(BaseDamage * PowerMultiplier(), Radius, Speed, Gravity, Controller, ProjectileMaterial);
	Bolt->FinishSpawning(Spawn);
	return true;
}

void ATPGuardianCharacter::StrikeForward()
{
	if (!HasAuthority() || bDowned) return;
	const FVector Start = GetPawnViewLocation();
	const FVector Aim = GetBaseAimRotation().Vector();
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Start, Start + Aim * 195.f, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(32.f), FCollisionQueryParams(SCENE_QUERY_STAT(GuardianMelee), false, this)) && Hit.GetActor())
	{
		if (UGameplayStatics::ApplyPointDamage(Hit.GetActor(), 48.f * PowerMultiplier(), Aim, Hit, Controller, this,
			UDamageType::StaticClass()) > 0.f && IsCombatTarget(Hit.GetActor())) ConfirmHit(false);
	}
}

void ATPGuardianCharacter::ServerReload_Implementation()
{
	const auto* Def = FindWeapon(EquippedWeapon);
	const auto* Slot = CurrentSlot();
	if (bDowned || bReloading || Stance.bMantling || !Def || !Slot || Slot->Reserve <= 0 || Slot->Magazine >= MagazineCapacity(*Slot, *Def)) return;
	EndFire();
	bReloading = true;
	const float Duration = FMath::Max(.1f, Def->ReloadSeconds * Slot->ReloadMultiplier * (Slot->Perk == ETPWeaponPerk::QuickCycle ? .85f : 1.f));
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &ThisClass::CompleteReload, Duration);
	MulticastAction(ETPGuardianAction::Reload, Duration);
	ForceNetUpdate();
}

void ATPGuardianCharacter::CompleteReload()
{
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!bReloading || bDowned || !Def || !WeaponSlots.IsValidIndex(ActiveSlot)) return;
	auto& Slot = WeaponSlots[ActiveSlot];
	const int32 Transfer = FMath::Clamp(MagazineCapacity(Slot, *Def) - Slot.Magazine, 0, Slot.Reserve);
	Slot.Magazine += Transfer;
	Slot.Reserve -= Transfer;
	CancelReload();
}

void ATPGuardianCharacter::CancelReload()
{
	bReloading = false;
	GetWorldTimerManager().ClearTimer(ReloadTimer);
	ForceNetUpdate();
}

void ATPGuardianCharacter::ServerEquipSlot_Implementation(int32 Index)
{
	if (!bDowned && !Stance.bMantling) EquipSlot(Index);
}

void ATPGuardianCharacter::EquipSlot(int32 Index)
{
	if (!WeaponSlots.IsValidIndex(Index) || (Index == ActiveSlot && WeaponSlots[Index].WeaponId == EquippedWeapon)) return;
	EndFire();
	CancelReload();
	ActiveSlot = Index;
	EquippedWeapon = WeaponSlots[Index].WeaponId;
	ApplyClassPassives(false);
	NextShotTime = FMath::Max(NextShotTime, GetWorld()->GetTimeSeconds() + .23f);
	OnRep_Weapon();
	MulticastAction(ETPGuardianAction::Equip, .25f);
	ForceNetUpdate();
}
