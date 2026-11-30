#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPGuardianAttributes.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TimerManager.h"

namespace
{
	void MoveToLedge(ATPGuardianCharacter& Guardian, FVector Target, float Duration)
	{
		auto Source = MakeShared<FRootMotionSource_MoveToForce>();
		Source->InstanceName = TEXT("GuardianMantle");
		Source->AccumulateMode = ERootMotionAccumulateMode::Override;
		Source->Priority = 900;
		Source->Duration = Duration;
		Source->StartLocation = Guardian.GetActorLocation();
		Source->TargetLocation = Target;
		Guardian.GetCharacterMovement()->ApplyRootMotionSource(Source);
	}
}

void ATPGuardianCharacter::UpdateMovement()
{
	const auto* Def = FindClassDefinition(EquippedClass);
	if (!Def) return;
	auto* Movement = GetCharacterMovement();
	const float Speed = Def->WalkSpeed * FMath::Clamp(Attributes->GetSpeedMultiplier(), .2f, 3.f);
	const float Gait = Stance.bAiming ? .65f : (Stance.bSprinting ? Def->SprintMultiplier : 1.f);
	Movement->MaxWalkSpeed = Speed * Gait;
	Movement->MaxWalkSpeedCrouched = Speed * (Stance.bSliding ? 1.95f : .57f);
	Movement->GroundFriction = Stance.bSliding ? .5f : 7.f;
	Movement->BrakingDecelerationWalking = Stance.bSliding ? 320.f : 2048.f;
	Movement->AirControl = Def->AirControl;
	Movement->GravityScale = Def->GravityScale;
	Movement->JumpZVelocity = Def->JumpVelocity;
	JumpMaxCount = FMath::Clamp(Def->JumpCount, 1, 4);
}

void ATPGuardianCharacter::ServerSetStance_Implementation(bool bSprint, bool bAim)
{
	if (bDowned) return;
	Stance.bSprinting = bSprint;
	Stance.bAiming = bAim;
	UpdateMovement();
	ForceNetUpdate();
}

void ATPGuardianCharacter::ServerCrouchInput_Implementation(bool bPressed)
{
	if (bDowned || Stance.bMantling || bCrouchHeld == bPressed) return;
	bCrouchHeld = bPressed;
	if (bPressed)
	{
		Crouch();
		if (!Stance.bSliding && Stance.bSprinting && !Stance.bAiming && GetCharacterMovement()->IsMovingOnGround()
			&& GetVelocity().Size2D() > GetCharacterMovement()->MaxWalkSpeed * .68f)
		{
			Stance.bSliding = true;
			UpdateMovement();
			auto* Movement = GetCharacterMovement();
			Movement->Velocity += GetVelocity().GetSafeNormal2D() * 180.f;
			GetWorldTimerManager().SetTimer(SlideTimer, this, &ThisClass::EndSlide, .68f);
		}
	}
	else if (!Stance.bSliding) UnCrouch();
	ForceNetUpdate();
}

void ATPGuardianCharacter::EndSlide()
{
	GetWorldTimerManager().ClearTimer(SlideTimer);
	if (!Stance.bSliding) return;
	Stance.bSliding = false;
	if (!bCrouchHeld) UnCrouch();
	UpdateMovement();
	ForceNetUpdate();
}

bool ATPGuardianCharacter::FindMantleTarget(FVector& Out) const
{
	const auto* Def = FindClassDefinition(EquippedClass);
	if (!Def || bDowned || Stance.bSliding || Stance.bMantling) return false;
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() - FVector::UpVector * HalfHeight;
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Start = Feet + FVector::UpVector * 43.f;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(GuardianMantle), false, this);
	FHitResult Wall, Top;
	if (!GetWorld()->LineTraceSingleByChannel(Wall, Start, Start + Forward * (Radius + 55.f), ECC_Visibility, Query)
		|| FMath::Abs(Wall.ImpactNormal.Z) > .35f) return false;
	const FVector OverLedge = Wall.ImpactPoint + Forward * (Radius + 9.f);
	const FVector High(OverLedge.X, OverLedge.Y, Feet.Z + Def->MantleHeight + 2.f);
	if (!GetWorld()->LineTraceSingleByChannel(Top, High, High - FVector::UpVector * Def->MantleHeight, ECC_Visibility, Query)
		|| !GetCharacterMovement()->IsWalkable(Top) || Top.ImpactPoint.Z - Feet.Z < 48.f) return false;
	Out = Top.ImpactPoint + FVector::UpVector * (HalfHeight + 3.f);
	const FVector Rise(GetActorLocation().X, GetActorLocation().Y, Out.Z);
	const auto Shape = FCollisionShape::MakeCapsule(Radius - 1.f, HalfHeight - 1.f);
	return !GetWorld()->SweepTestByChannel(GetActorLocation(), Rise, FQuat::Identity, ECC_Pawn, Shape, Query)
		&& !GetWorld()->SweepTestByChannel(Rise, Out, FQuat::Identity, ECC_Pawn, Shape, Query);
}

void ATPGuardianCharacter::ServerTryMantle_Implementation()
{
	if (!FindMantleTarget(MantleDestination)) return;
	EndFire();
	CancelReload();
	Stance.bMantling = true;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	const FVector Rise(GetActorLocation().X, GetActorLocation().Y, MantleDestination.Z);
	MoveToLedge(*this, Rise, .24f);
	GetWorldTimerManager().SetTimer(MantleTimer, this, &ThisClass::FinishMantleCrossing, .24f);
	MulticastAction(ETPGuardianAction::Mantle, .46f);
	ForceNetUpdate();
}

void ATPGuardianCharacter::FinishMantleCrossing()
{
	if (bDowned || !Stance.bMantling) return;
	GetCharacterMovement()->RemoveRootMotionSource(TEXT("GuardianMantle"));
	MoveToLedge(*this, MantleDestination, .22f);
	GetWorldTimerManager().SetTimer(MantleTimer, this, &ThisClass::EndMantle, .22f);
}

void ATPGuardianCharacter::EndMantle()
{
	GetWorldTimerManager().ClearTimer(MantleTimer);
	if (!Stance.bMantling) return;
	Stance.bMantling = false;
	GetCharacterMovement()->RemoveRootMotionSource(TEXT("GuardianMantle"));
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	ForceNetUpdate();
}
