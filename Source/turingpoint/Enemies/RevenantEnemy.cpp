#include "Enemies/RevenantEnemy.h"
#include "Enemies/RevenantAnimInstance.h"
#include "Enemies/TPEnemyRound.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
#include "ShooterGameMode.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr float RollDistance = 175.f;
	constexpr float RollTravelStart = .15f;
	constexpr float RollTravelEnd = .82f;

	bool IsAttack(ERevenantMotion Motion)
	{
		return Motion == ERevenantMotion::Attack || Motion == ERevenantMotion::AlternateAttack;
	}

	bool IsRoll(ERevenantMotion Motion)
	{
		return Motion == ERevenantMotion::RollLeft || Motion == ERevenantMotion::RollRight;
	}

	bool IsLivePlayer(const APawn* Pawn)
	{
		return IsValid(Pawn) && Pawn->IsPlayerControlled() && Pawn->CanBeDamaged() && !Pawn->ActorHasTag(TEXT("Dead"));
	}

	FVector AimPoint(const APawn* Pawn)
	{
		return Pawn->GetActorLocation() + FVector::UpVector * Pawn->BaseEyeHeight * .4f;
	}
}

ARevenantEnemy::ARevenantEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 480, 0);
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(68.f);
	GetCapsuleComponent()->InitCapsuleSize(30.f, 96.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	GetMesh()->SetRelativeLocation(FVector(0, 0, -96));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GetMesh()->SetCollisionObjectType(ECC_Pawn);
	GetMesh()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	// Server-side strikes and incoming projectiles need the current bones even off camera.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	EquipmentMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Equipment"));
	EquipmentMesh->SetupAttachment(GetMesh());
	EquipmentMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquipmentMesh->SetCanEverAffectNavigation(false);
	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(GetMesh());
	MuzzleLight->SetIntensity(0.f);
	MuzzleLight->SetAttenuationRadius(280.f);
	MuzzleLight->SetCastShadows(false);
}

void ARevenantEnemy::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
	if (Loadout && Loadout->Idle && !GetWorld()->IsGameWorld())
	{
		GetMesh()->OverrideAnimationData(Loadout->Idle, true, false);
	}
}

void ARevenantEnemy::ApplyAppearance()
{
	if (Loadout)
	{
		if (EquipmentMesh->GetSkeletalMeshAsset() != Loadout->Equipment || GetMesh()->GetSkeletalMeshAsset() != Loadout->Body)
		{
			EquipmentMesh->SetLeaderPoseComponent(nullptr);
		}
		GetMesh()->SetSkeletalMesh(Loadout->Body);
		EquipmentMesh->SetSkeletalMesh(Loadout->Equipment);
		EquipmentMesh->SetLeaderPoseComponent(Loadout->Equipment ? GetMesh() : nullptr, true);
		GetCharacterMovement()->MaxWalkSpeed = Loadout->MoveSpeed;
		MuzzleLight->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Loadout->AttackSocket);
	}
}

void ARevenantEnemy::BeginPlay()
{
	Super::BeginPlay();
	const AShooterGameMode* ShooterMode = GetWorld()->GetAuthGameMode<AShooterGameMode>();
	if (ShooterMode && !ShooterMode->ShouldSpawnEnemyNPCs())
	{
		Destroy();
		return;
	}
	if (!ensure(Loadout && Loadout->Body && Loadout->Attack))
	{
		SetActorTickEnabled(false);
		return;
	}
	ApplyAppearance();
	Health = Loadout->MaxHealth;
	RoundsLeft = Loadout->MagazineSize;
	if (HasAuthority() && Loadout->Idle)
	{
		Playback.StartedAt = ServerTime() - FMath::FRandRange(0.f, Loadout->Idle->GetPlayLength());
	}
	GetMesh()->SetAnimInstanceClass(URevenantAnimInstance::StaticClass());
	OnRep_Playback();
}

void ARevenantEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ARevenantEnemy, Loadout, COND_InitialOnly);
	DOREPLIFETIME(ARevenantEnemy, Playback);
	DOREPLIFETIME(ARevenantEnemy, VisiblePlayer);
}

float ARevenantEnemy::ServerTime() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ARevenantEnemy::SetMotion(ERevenantMotion NewMotion)
{
	if (Playback.Motion == NewMotion)
	{
		return;
	}
	Playback.Motion = NewMotion;
	Playback.StartedAt = ServerTime();
	const bool bLow = NewMotion == ERevenantMotion::Crouch || NewMotion == ERevenantMotion::Reload ||
		IsRoll(NewMotion) || (NewMotion == ERevenantMotion::AlternateAttack && !Loadout->FireTimes.IsEmpty());
	if (bLow) Crouch();
	else UnCrouch();
	OnRep_Playback();
	ForceNetUpdate();
}

float ARevenantEnemy::GetMotionAge() const
{
	return FMath::Max(0.f, ServerTime() - Playback.StartedAt);
}

UAnimSequence* ARevenantEnemy::GetMotionClip() const
{
	if (!Loadout) return nullptr;
	switch (Playback.Motion)
	{
	case ERevenantMotion::Idle: return Loadout->Idle;
	case ERevenantMotion::Walk: return Loadout->Walk;
	case ERevenantMotion::Run: return Loadout->Run;
	case ERevenantMotion::Sprint: return Loadout->Sprint;
	case ERevenantMotion::Attack: return Loadout->Attack;
	case ERevenantMotion::AlternateAttack: return Loadout->AlternateAttack;
	case ERevenantMotion::Crouch: return Loadout->CrouchIdle;
	case ERevenantMotion::Reload: return Loadout->Reload;
	case ERevenantMotion::RollLeft: return Loadout->RollLeft;
	case ERevenantMotion::RollRight: return Loadout->RollRight;
	case ERevenantMotion::Trip: return Loadout->Trip;
	case ERevenantMotion::Flinch: return Loadout->HitReaction;
	case ERevenantMotion::Dead: return Loadout->Death;
	}
	return nullptr;
}

void ARevenantEnemy::OnRep_Playback()
{
	if (IsDefeated())
	{
		GetCharacterMovement()->RemoveRootMotionSource(TEXT("RevenantDodge"));
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MuzzleLight->SetIntensity(0.f);
		GetCharacterMovement()->DisableMovement();
	}
}

bool ARevenantEnemy::CanSee(const APawn* Pawn) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RevenantSight), false, this);
	Query.AddIgnoredActor(Pawn);
	return !GetWorld()->LineTraceTestByChannel(GetMesh()->GetSocketLocation(TEXT("head")), AimPoint(Pawn), ECC_Visibility, Query);
}

void ARevenantEnemy::StopApproach()
{
	bDirectApproach = false;
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	GetCharacterMovement()->StopMovementImmediately();
}

void ARevenantEnemy::Approach()
{
	AAIController* AI = Cast<AAIController>(GetController());
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	// Some template maps have no navmesh. Character movement still sweeps the capsule
	// against the graybox as the enemy closes along a visible lane.
	bDirectApproach = !AI || !Nav || !Nav->GetDefaultNavDataInstance();
	if (!bDirectApproach)
	{
		bDirectApproach = AI->MoveToLocation(LastSeenLocation, 8.f, false) == EPathFollowingRequestResult::Failed;
	}
}

void ARevenantEnemy::Decide(float Now)
{
	APawn* Visible = nullptr;
	APawn* Nearest = nullptr;
	double NearestDistance = DBL_MAX;
	double BestDistance = FMath::Square(Loadout->SightRange);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Candidate = It->IsValid() ? It->Get()->GetPawn() : nullptr;
		if (!IsLivePlayer(Candidate))
		{
			continue;
		}
		const double Distance = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
		if (bHuntPlayers && Distance < NearestDistance)
		{
			Nearest = Candidate;
			NearestDistance = Distance;
		}
		if (Distance <= BestDistance && CanSee(Candidate))
		{
			Visible = Candidate;
			BestDistance = Distance;
		}
	}
	VisiblePlayer = Visible;
	if (Visible)
	{
		Target = Visible;
		LastSeenLocation = Visible->GetActorLocation();
		LostTargetAt = Now;
		if (BestDistance <= FMath::Square(Loadout->AttackRange))
		{
			StopApproach();
			const FVector Bearing = (LastSeenLocation - GetActorLocation()).GetSafeNormal2D();
			if (Now >= NextAttack && FVector::DotProduct(GetActorForwardVector(), Bearing) > .96f)
			{
				bMadeContact = false;
				ShotIndex = 0;
				PreviousContact = GetMesh()->GetSocketLocation(Loadout->AttackSocket);
				SetMotion(bAlternateNext && Loadout->AlternateAttack ? ERevenantMotion::AlternateAttack : ERevenantMotion::Attack);
				bAlternateNext = !bAlternateNext;
				NextAttack = Now + GetMotionClip()->GetPlayLength() + Loadout->RecoveryTime;
			}
			else
			{
				SetMotion(Loadout->CrouchIdle && bAlternateNext ? ERevenantMotion::Crouch : ERevenantMotion::Idle);
			}
			return;
		}
	}
	if (bHuntPlayers && Nearest)
	{
		APawn* Pursuit = Visible ? Visible : Nearest;
		if (auto* AI = Cast<AAIController>(GetController()); AI && (AI->GetMoveStatus() != EPathFollowingStatus::Moving || AI->GetPathFollowingComponent()->GetMoveGoal() != Pursuit))
		{
			AI->MoveToActor(Pursuit, 8.f);
		}
	}
	else if (IsLivePlayer(Target.Get()) && Now - LostTargetAt < 2.5f && FVector::DistSquared2D(GetActorLocation(), LastSeenLocation) > FMath::Square(10.f))
	{
		Approach();
	}
	else
	{
		Target.Reset();
		StopApproach();
	}
	const FVector Destination = bHuntPlayers && Nearest && !Visible ? Nearest->GetActorLocation() : LastSeenLocation;
	UpdateGait(FVector::Dist2D(GetActorLocation(), Destination) - Loadout->AttackRange);
}

void ARevenantEnemy::UpdateGait(double DistanceBeyondRange)
{
	const float RunSpeed = Loadout->MoveSpeed;
	const float WalkSpeed = Loadout->Run ? FMath::Clamp(.54f * RunSpeed, 90.f, 148.f) : RunSpeed;
	// Hysteresis keeps a target hovering at a threshold from chattering between gaits.
	const bool bSprint = Loadout->Sprint && DistanceBeyondRange > (Playback.Motion == ERevenantMotion::Sprint ? 670.f : 850.f);
	const bool bRun = Loadout->Run && DistanceBeyondRange > (Playback.Motion == ERevenantMotion::Run ? 160.f : 240.f);
	GetCharacterMovement()->MaxWalkSpeed = bSprint ? RunSpeed * 1.56f : bRun ? RunSpeed : WalkSpeed;
	const double Speed = GetVelocity().Size2D();
	if (Loadout->Sprint && Speed > RunSpeed * 1.10f) SetMotion(ERevenantMotion::Sprint);
	else if (Loadout->Run && Speed > WalkSpeed * 1.08f) SetMotion(ERevenantMotion::Run);
	else SetMotion(Speed > 5.f ? ERevenantMotion::Walk : ERevenantMotion::Idle);
}

void ARevenantEnemy::FaceTarget(float DeltaSeconds)
{
	if (!Target.IsValid()) return;
	const float Yaw = GetActorRotation().Yaw;
	const float Desired = (LastSeenLocation - GetActorLocation()).Rotation().Yaw;
	const float TurnRate = IsAttack(Playback.Motion) ? 55.f : 320.f;
	SetActorRotation(FRotator(0, FMath::FixedTurn(Yaw, Desired, TurnRate * DeltaSeconds), 0));
}

void ARevenantEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Loadout || Playback.Motion == ERevenantMotion::Dead)
	{
		return;
	}
	const float Now = ServerTime();
	const float Age = Now - Playback.StartedAt;
	if (GetNetMode() != NM_DedicatedServer && Now - LastShotFX > .07f)
	{
		const bool bCharging = Loadout->bChargeOptic && IsAttack(Playback.Motion)
			&& !Loadout->FireTimes.IsEmpty() && Age < Loadout->FireTimes[0];
		if (bCharging)
		{
			MuzzleLight->SetLightColor(FLinearColor(1.f, .012f, .004f));
		}
		MuzzleLight->SetIntensity(bCharging ? 650.f * Age : 0.f);
	}
	if (!HasAuthority())
	{
		return;
	}
	const ERevenantMotion Motion = Playback.Motion;
	if (IsAttack(Motion) || Motion == ERevenantMotion::Idle || Motion == ERevenantMotion::Crouch || Motion == ERevenantMotion::Reload)
	{
		FaceTarget(DeltaSeconds);
	}
	if (IsAttack(Motion) || IsRoll(Motion) || Motion == ERevenantMotion::Reload || Motion == ERevenantMotion::Trip || Motion == ERevenantMotion::Flinch)
	{
		if (IsAttack(Motion)) AdvanceAttack(Age);
		if (IsRoll(Motion)) AdvanceRoll(Age);
		if (Age < GetMotionClip()->GetPlayLength())
		{
			return;
		}
		if (Motion == ERevenantMotion::Reload) RoundsLeft = Loadout->MagazineSize;
		SetMotion(ERevenantMotion::Idle);
		NextDecision = Now;
	}
	if (Loadout->MagazineSize > 0 && Loadout->Reload && RoundsLeft <= 0)
	{
		StopApproach();
		SetMotion(ERevenantMotion::Reload);
		return;
	}
	if (Now >= NextDecision)
	{
		Decide(Now);
		NextDecision = Now + .18f;
	}
	if (bDirectApproach)
	{
		AddMovementInput((LastSeenLocation - GetActorLocation()).GetSafeNormal2D());
	}
}

void ARevenantEnemy::AdvanceAttack(float Age)
{
	if (Loadout->FireTimes.IsEmpty())
	{
		const FVector Contact = GetMesh()->GetSocketLocation(Loadout->AttackSocket);
		if (!bMadeContact && Age >= Loadout->ContactStart && Age <= Loadout->ContactEnd)
		{
			Strike(PreviousContact, Contact);
			if (!bMadeContact)
			{
				Strike(GetMesh()->GetSocketLocation(TEXT("hand_r")), Contact);
			}
		}
		PreviousContact = Contact;
		return;
	}
	while (Loadout->FireTimes.IsValidIndex(ShotIndex) && Age >= Loadout->FireTimes[ShotIndex])
	{
		++ShotIndex;
		FireVolley();
	}
}

void ARevenantEnemy::Strike(const FVector& Start, const FVector& End)
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RevenantStrike), false, this);
	// The nearest blocking surface wins, including walls between the fist and the player.
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(Loadout->ContactRadius), Query))
	{
		return;
	}
	const APawn* HitPawn = Cast<APawn>(Hit.GetActor());
	if (IsLivePlayer(HitPawn) && CanSee(HitPawn))
	{
		bMadeContact = true;
		UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Loadout->Damage, GetActorForwardVector(), Hit, GetController(), this, nullptr);
	}
}

void ARevenantEnemy::FireVolley()
{
	APawn* Pawn = Target.Get();
	if (!IsLivePlayer(Pawn) || !CanSee(Pawn))
	{
		return;
	}
	const FVector Muzzle = GetMesh()->GetSocketLocation(Loadout->AttackSocket);
	if (Loadout->MagazineSize > 0 && Loadout->Reload && RoundsLeft <= 0) return;
	const FVector Aim = AimPoint(Pawn) - Muzzle;
	if (Aim.SizeSquared() > FMath::Square(Loadout->AttackRange + 100.f) || FVector::DotProduct(Aim.GetSafeNormal2D(), GetActorForwardVector()) < .75f)
	{
		return;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RevenantFire), false, this);
	if (GetWorld()->LineTraceTestByChannel(GetMesh()->GetSocketLocation(TEXT("chest")), Muzzle, ECC_Visibility, Query))
	{
		return;
	}
	if (Loadout->MagazineSize > 0 && Loadout->Reload) --RoundsLeft;
	MulticastShot();
	for (int32 Pellet = 0; Pellet < Loadout->Pellets; ++Pellet)
	{
		const FVector Dir = FMath::VRandCone(Aim.GetSafeNormal(), FMath::DegreesToRadians(Loadout->SpreadDegrees));
		ATPEnemyRound::Fire(this, Muzzle, Dir, Loadout->AttackRange + 100.f, Loadout->Damage);
	}
}

void ARevenantEnemy::MulticastShot_Implementation()
{
	if (!Loadout || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	LastShotFX = ServerTime();
	MuzzleLight->SetLightColor(FLinearColor(1.f, .41f, .12f));
	MuzzleLight->SetIntensity(4200.f);
	if (Loadout->ShotSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Loadout->ShotSound, MuzzleLight->GetComponentLocation(), .55f, FMath::FRandRange(.94f, 1.06f));
	}
}

bool ARevenantEnemy::TryRoll()
{
	auto* Movement = GetCharacterMovement();
	if (!Loadout->RollLeft || !Loadout->RollRight || !Target.IsValid() ||
		ServerTime() < NextDodge || !Movement->IsMovingOnGround()) return false;

	const auto* Capsule = GetCapsuleComponent();
	const FVector Start = GetActorLocation();
	const float Height = Capsule->GetScaledCapsuleHalfHeight();
	const FCollisionShape Clearance = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Height - 2.f);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RevenantDodge), false, this);
	const FVector Side = GetActorRightVector() * (FMath::RandBool() ? 1.f : -1.f);
	for (const FVector& Direction : {Side, -Side})
	{
		const FVector Travel = Direction * RollDistance;
		if (GetWorld()->SweepTestByChannel(Start, Start + Travel, FQuat::Identity, Capsule->GetCollisionObjectType(),
			Clearance, Query, Responses))
			continue;

		bool bHasFloor = true;
		for (int32 Step = 1; Step <= 4; ++Step)
		{
			const FVector Foot = Start + Travel * (Step / 4.f) - FVector::UpVector * Height;
			const FVector Margin = FVector::UpVector * Movement->MaxStepHeight;
			FHitResult Ground;
			if (!GetWorld()->LineTraceSingleByChannel(Ground, Foot + Margin, Foot - Margin, ECC_Visibility, Query) ||
				!Movement->IsWalkable(Ground))
			{
				bHasFloor = false;
				break;
			}
		}
		if (!bHasFloor) continue;
		StopApproach();
		RollDirection = Direction;
		bRollTravelling = false;
		SetMotion(FVector::DotProduct(Direction, GetActorRightVector()) > 0 ? ERevenantMotion::RollRight : ERevenantMotion::RollLeft);
		NextDodge = ServerTime() + 6.f;
		return true;
	}
	return false;
}

void ARevenantEnemy::AdvanceRoll(float Age)
{
	const float Length = GetMotionClip()->GetPlayLength();
	if (bRollTravelling || Age < Length * RollTravelStart || Age >= Length * RollTravelEnd) return;
	bRollTravelling = true;
	// CharacterMovement sweeps and replicates the displacement, including on simulated proxies.
	auto Source = MakeShared<FRootMotionSource_MoveToForce>();
	Source->InstanceName = TEXT("RevenantDodge");
	Source->Priority = 500;
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->StartLocation = GetActorLocation();
	Source->Duration = Length * RollTravelEnd - Age;
	const float TravelFraction = Source->Duration / (Length * (RollTravelEnd - RollTravelStart));
	Source->TargetLocation = Source->StartLocation + RollDirection * RollDistance * TravelFraction;
	Source->bRestrictSpeedToExpected = true;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Source->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	GetCharacterMovement()->ApplyRootMotionSource(Source);
}

float ARevenantEnemy::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority() || !Loadout || Amount <= 0.f || Health <= 0.f)
	{
		return 0.f;
	}
	bool bLegHit = false;
	if (Event.IsOfType(FPointDamageEvent::ClassID))
	{
		const FHitResult& Hit = static_cast<const FPointDamageEvent&>(Event).HitInfo;
		if (Hit.Component.Get() == GetMesh() && Hit.BoneName == TEXT("head"))
		{
			Amount *= Loadout->HeadshotMultiplier;
		}
		bLegHit = Hit.Component.Get() == GetMesh() && (Hit.BoneName == TEXT("thigh_l") || Hit.BoneName == TEXT("thigh_r") ||
			Hit.BoneName == TEXT("shin_l") || Hit.BoneName == TEXT("shin_r") || Hit.BoneName == TEXT("foot_l") || Hit.BoneName == TEXT("foot_r"));
	}
	const float Applied = Super::TakeDamage(Amount, Event, InstigatorController, Causer);
	Health -= Applied;
	if (Health <= 0.f)
	{
		StopApproach();
		Tags.AddUnique(TEXT("Dead"));
		SetMotion(ERevenantMotion::Dead);
		OnDefeated.Broadcast(this, InstigatorController);
		if (AShooterGameMode* Mode = GetWorld()->GetAuthGameMode<AShooterGameMode>())
		{
			Mode->IncrementTeamScore(1);
		}
		SetLifeSpan(8.f);
	}
	else if (Applied > 0.f && ServerTime() >= NextStagger && !IsRoll(Playback.Motion) && Playback.Motion != ERevenantMotion::Trip)
	{
		const bool bMovingFast = GetVelocity().Size2D() > Loadout->MoveSpeed * .85f;
		const bool bTrip = Loadout->Trip && GetCharacterMovement()->IsMovingOnGround() && bMovingFast &&
			(bLegHit || Applied >= Loadout->MaxHealth * .12f);
		if (bTrip)
		{
			const FVector Momentum = GetVelocity();
			StopApproach();
			GetCharacterMovement()->Velocity = .65f * Momentum;
			SetMotion(ERevenantMotion::Trip);
		}
		else if (!TryRoll() && Loadout->HitReaction)
		{
			StopApproach();
			SetMotion(ERevenantMotion::Flinch);
		}
		NextStagger = ServerTime() + (bTrip ? 3.5f : 1.25f);
	}
	return Applied;
}
