#include "Guardian/TPGuardianCharacter.h"
#include "Animation/AnimationAsset.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"

void ATPGuardianCharacter::OnRep_Weapon()
{
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!Def) return;
	const auto& Style = Def->Presentation;
	ViewWeapon->SetStaticMesh(Style.Model);
	WorldWeapon->SetStaticMesh(Style.Model);
	ViewWeapon->SetRelativeScale3D(Style.ModelScale);
	WorldWeapon->SetRelativeScale3D(Style.ModelScale);
	WorldWeapon->SetRelativeRotation(FRotator(0.f, 90.f, -90.f).Quaternion() * Style.ModelRotation.Quaternion());
	if (GetNetMode() != NM_DedicatedServer && Style.Idle)
	{
		// Quinn faces +Y in mesh space. Keep the authored finger curl and place
		// the center of each grasp on its contact point before weapon handling runs.
		const FQuat ViewToModel = Style.ModelRotation.Quaternion().Inverse();
		auto FitArm = [&](USkeletalMeshComponent* Arm, FName Knuckle, FName Thumb, const FVector& Grip, float ArmPitch)
		{
			Arm->SetAnimation(Style.Idle);
			Arm->SetPosition(0.f, false);
			Arm->TickAnimation(0.f, false);
			Arm->RefreshBoneTransforms();
			const FVector Palm = (Arm->GetSocketTransform(Knuckle, RTS_Component).GetLocation()
				+ Arm->GetSocketTransform(Thumb, RTS_Component).GetLocation()) * .5f;
			// Lower the elbow around the grip so the shoulder stays outside the camera frame.
			const FQuat ArmRotation = ViewToModel * FRotator(ArmPitch, 0, 0).Quaternion() * FRotator(0, -90, 0).Quaternion();
			Arm->SetRelativeLocationAndRotation(Grip - ArmRotation.RotateVector(Palm), ArmRotation);
			Arm->SetComponentTickEnabled(false);
		};
		FitArm(TriggerArm, TEXT("middle_01_r"), TEXT("thumb_03_r"), Style.TriggerGrip, 18.f);
		FitArm(SupportArm, TEXT("middle_01_l"), TEXT("thumb_03_l"), Style.SupportGrip, 38.f);
	}
	PlayingLocomotion.Reset();
}

void ATPGuardianCharacter::MulticastAction_Implementation(ETPGuardianAction Action, float Seconds)
{
	if (GetNetMode() == NM_DedicatedServer || bDowned) return;
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!Def) return;
	CurrentAction = Action;
	ActionStart = GetWorld()->GetTimeSeconds();
	ActionSeconds = FMath::Max(.01f, Seconds);
	UAnimationAsset* Clip = ActionAnimations.FindRef(Action);
	switch (Action)
	{
	case ETPGuardianAction::Fire: Clip = Def->Presentation.Fire; break;
	case ETPGuardianAction::Equip: Clip = Def->Presentation.Equip; break;
	case ETPGuardianAction::Reload:
		Clip = Def->Presentation.Reload;
		if (Def->Presentation.ReloadSound) UGameplayStatics::PlaySoundAtLocation(this, Def->Presentation.ReloadSound, GetActorLocation());
		break;
	default: break;
	}
	if (Clip && !Clip->IsValidAdditive())
	{
		GetMesh()->PlayAnimation(Clip, false);
		GetMesh()->SetPlayRate(FMath::Clamp(Clip->GetPlayLength() / ActionSeconds, .2f, 4.f));
	}
	PlayingLocomotion.Reset();
}

void ATPGuardianCharacter::MulticastShot_Implementation(FVector_NetQuantize EndPoint, bool bImpact)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!Def) return;
	MulticastAction_Implementation(ETPGuardianAction::Fire, FMath::Min(.2f, Def->SecondsPerShot));
	Kick = FMath::Min(Kick + Def->Recoil, 5.f);
	if (IsLocallyControlled()) AddControllerPitchInput(-Def->Recoil * (Stance.bAiming ? .32f : .55f));
	if (Def->Presentation.FireSound) UGameplayStatics::PlaySoundAtLocation(this, Def->Presentation.FireSound, GetActorLocation());
	if (bImpact && Def->Presentation.ImpactFX)
	{
		UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), Def->Presentation.ImpactFX, EndPoint);
	}
	if (Def->Mode != ETPShotMode::FluxProjectile)
	{
		const auto* Model = IsLocallyControlled() ? ViewWeapon.Get() : WorldWeapon.Get();
		const FVector Muzzle = Model->GetComponentLocation() + GetBaseAimRotation().Vector() * 40.f;
		const FVector Path = FVector(EndPoint) - Muzzle;
		Tracer->SetWorldLocationAndRotation(Muzzle + Path * .5f, Path.Rotation());
		Tracer->SetWorldScale3D(FVector(Path.Size() / 100.f, .009f, .009f));
		Tracer->SetVisibility(true);
		TracerUntil = GetWorld()->GetTimeSeconds() + .045f;
	}
}

void ATPGuardianCharacter::Animate(float DeltaSeconds)
{
	const auto* Def = FindWeapon(EquippedWeapon);
	if (!Def) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Tracer->IsVisible() && Now >= TracerUntil) Tracer->SetVisibility(false);
	if (bDowned) return;
	const float Speed = GetVelocity().Size2D();
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	const bool bBusy = Now < ActionStart + ActionSeconds;
	if (!bBusy)
	{
		const auto& Style = Def->Presentation;
		UAnimationAsset* Locomotion = Style.Idle;
		if (!bGrounded) Locomotion = Style.Fall;
		else if (Speed > 650.f) Locomotion = Style.Run;
		else if (Speed > 8.f) Locomotion = Style.Walk;
		if (Locomotion && PlayingLocomotion.Get() != Locomotion)
		{
			GetMesh()->PlayAnimation(Locomotion, true);
			GetMesh()->SetPlayRate(1.f);
			PlayingLocomotion = Locomotion;
		}
	}
	Kick = FMath::FInterpTo(Kick, 0.f, DeltaSeconds, 13.f);
	if (!IsLocallyControlled())
	{
		WorldWeapon->SetRelativeRotation(FRotator(Kick * 1.8f, 90.f, -90.f).Quaternion() * Def->Presentation.ModelRotation.Quaternion());
		return;
	}
	AimAlpha = FMath::FInterpTo(AimAlpha, Stance.bAiming ? 1.f : 0.f, DeltaSeconds, 14.f);
	BobPhase = FMath::Fmod(BobPhase + DeltaSeconds * Speed * .019f, 2.f * PI);
	const float Bob = bGrounded ? MovementBob * FMath::Clamp(Speed / 680.f, 0.f, 1.f) * (1.f - AimAlpha) : 0.f;
	const float Vertical = FMath::Sin(2.f * BobPhase) * Bob;
	const FVector Eye(0.f, 0.f, BaseEyeHeight + Vertical);
	Camera->SetRelativeLocation(FMath::VInterpTo(Camera->GetRelativeLocation(), Eye, DeltaSeconds, 18.f));
	Camera->SetFieldOfView(FMath::Lerp(BaseFOV, FMath::Min(AimedFOV, BaseFOV - 5.f), AimAlpha));

	FVector Offset = FMath::Lerp(Def->Presentation.HipOffset, Def->Presentation.AimedOffset, AimAlpha);
	Offset += FVector(-Kick * 2.4f, Bob * FMath::Cos(BobPhase), Vertical);
	FRotator Rotation = FRotator::ZeroRotator;
	Rotation.Pitch += Kick * 1.8f;
	if (bBusy)
	{
		const float Progress = FMath::Clamp((Now - ActionStart) / ActionSeconds, 0.f, 1.f);
		const float Phase = FMath::Sin(PI * Progress);
		switch (CurrentAction)
		{
		case ETPGuardianAction::Reload:
			Offset.Z -= 10.f * Phase;
			Rotation.Roll += 48.f * Phase;
			Offset += Def->Presentation.ReloadTranslation.GetValue(Progress);
			Rotation += FRotator::MakeFromEuler(Def->Presentation.ReloadEuler.GetValue(Progress));
			break;
		case ETPGuardianAction::Melee: Offset.X += 24.f * Phase; Rotation.Yaw -= 25.f * Phase; break;
		case ETPGuardianAction::Equip: Offset.Z -= (1.f - Progress) * 18.f; break;
		case ETPGuardianAction::Grenade:
		case ETPGuardianAction::Ultimate: Offset.Y += 9.f * Phase; Rotation.Pitch += 26.f * Phase; break;
		case ETPGuardianAction::Interact:
		case ETPGuardianAction::Class:
		case ETPGuardianAction::Mantle: Offset.Z -= 17.f * Phase; Rotation.Pitch -= 22.f * Phase; break;
		default: break;
		}
	}
	ViewWeapon->SetRelativeLocationAndRotation(Offset, Rotation.Quaternion() * Def->Presentation.ModelRotation.Quaternion());
}
