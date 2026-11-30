#include "Enemies/RevenantEnemy.h"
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
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
#include "ShooterGameMode.h"
#include "Sound/SoundBase.h"

namespace
{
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
	PlayMotion();
}

void ARevenantEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ARevenantEnemy, Loadout, COND_InitialOnly);
	DOREPLIFETIME(ARevenantEnemy, Playback);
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
	PlayMotion();
	ForceNetUpdate();
}

void ARevenantEnemy::PlayMotion()
{
	if (!Loadout)
	{
		return;
	}
	UAnimSequence* Clip = nullptr;
	bool bLoop = false;
	switch (Playback.Motion)
	{
	case ERevenantMotion::Idle: Clip = Loadout->Idle; bLoop = true; break;
	case ERevenantMotion::Walk: Clip = Loadout->Walk; bLoop = true; break;
	case ERevenantMotion::Attack: Clip = Loadout->Attack; break;
	case ERevenantMotion::Flinch: Clip = Loadout->HitReaction; break;
	case ERevenantMotion::Dead:
		Clip = Loadout->Death;
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MuzzleLight->SetIntensity(0.f);
		GetCharacterMovement()->DisableMovement();
		break;
	}
	if (Clip)
	{
		GetMesh()->PlayAnimation(Clip, bLoop);
		const float Length = FMath::Max(Clip->GetPlayLength(), KINDA_SMALL_NUMBER);
		const float Age = FMath::Max(0.f, ServerTime() - Playback.StartedAt);
		GetMesh()->SetPosition(bLoop ? FMath::Fmod(Age, Length) : FMath::Min(Age, Length));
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
	if (Visible)
	{
		Target = Visible;
		LastSeenLocation = Visible->GetActorLocation();
		LostTargetAt = Now;
		if (BestDistance <= FMath::Square(Loadout->AttackRange))
		{
			StopApproach();
			SetActorRotation((LastSeenLocation - GetActorLocation()).GetSafeNormal2D().Rotation());
			if (Now >= NextAttack)
			{
				bMadeContact = false;
				ShotIndex = 0;
				PreviousContact = GetMesh()->GetSocketLocation(Loadout->AttackSocket);
				SetMotion(ERevenantMotion::Attack);
				NextAttack = Now + Loadout->Attack->GetPlayLength() + Loadout->RecoveryTime;
			}
			else
			{
				SetMotion(ERevenantMotion::Idle);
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
	SetMotion(GetVelocity().SizeSquared2D() > 25.f ? ERevenantMotion::Walk : ERevenantMotion::Idle);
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
		const bool bCharging = Loadout->bChargeOptic && Playback.Motion == ERevenantMotion::Attack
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
	if (Playback.Motion == ERevenantMotion::Attack)
	{
		AdvanceAttack(Age);
		if (Age < Loadout->Attack->GetPlayLength())
		{
			return;
		}
		SetMotion(ERevenantMotion::Idle);
	}
	if (Playback.Motion == ERevenantMotion::Flinch && Age < Loadout->HitReaction->GetPlayLength())
	{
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
	MulticastShot();
	for (int32 Pellet = 0; Pellet < Loadout->Pellets; ++Pellet)
	{
		const FVector Dir = FMath::VRandCone(Aim.GetSafeNormal(), FMath::DegreesToRadians(Loadout->SpreadDegrees));
		FHitResult Hit;
		// The Pawn channel includes world cover and the player movement capsule.
		if (GetWorld()->LineTraceSingleByChannel(Hit, Muzzle, Muzzle + Dir * (Loadout->AttackRange + 100.f), ECC_Pawn, Query)
			&& IsLivePlayer(Cast<APawn>(Hit.GetActor())))
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Loadout->Damage, Dir, Hit, GetController(), this, nullptr);
		}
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

float ARevenantEnemy::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority() || !Loadout || Amount <= 0.f || Health <= 0.f)
	{
		return 0.f;
	}
	if (Event.IsOfType(FPointDamageEvent::ClassID))
	{
		const FHitResult& Hit = static_cast<const FPointDamageEvent&>(Event).HitInfo;
		if (Hit.Component.Get() == GetMesh() && Hit.BoneName == TEXT("head"))
		{
			Amount *= Loadout->HeadshotMultiplier;
		}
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
	else if (Applied > 0.f && Loadout->HitReaction && ServerTime() >= NextStagger)
	{
		StopApproach();
		SetMotion(ERevenantMotion::Flinch);
		NextStagger = ServerTime() + 1.25f;
	}
	return Applied;
}
