#include "World/TPEncounterEnemy.h"
#include "World/TPActivityDirector.h"
#include "World/TPGrayboxLayout.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "UObject/ConstructorHelpers.h"

ATPEncounterController::ATPEncounterController()
{
	Senses = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SetPerceptionComponent(*Senses);
	auto* Sight = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("Sight"));
	Sight->SightRadius = 2800;
	Sight->LoseSightRadius = 3200;
	Sight->PeripheralVisionAngleDegrees = 85;
	Sight->DetectionByAffiliation.bDetectEnemies = true;
	Sight->DetectionByAffiliation.bDetectNeutrals = true;
	Sight->DetectionByAffiliation.bDetectFriendlies = true;
	Sight->SetMaxAge(4);
	Senses->ConfigureSense(*Sight);
	Senses->SetDominantSense(UAISense_Sight::StaticClass());
}

APawn* ATPEncounterController::SelectTarget(const ATPActivityDirector* Director) const
{
	if (!GetPawn()) return nullptr;
	TArray<AActor*> Seen;
	Senses->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(),Seen);
	APawn* Best = nullptr;
	double Distance = DBL_MAX;
	for (auto* Actor : Seen)
	{
		auto* Candidate = Cast<APawn>(Actor);
		if (!Director->IsLivePlayer(Candidate)) continue;
		const double D = FVector::DistSquared(GetPawn()->GetActorLocation(),Candidate->GetActorLocation());
		if (D < Distance) { Distance = D; Best = Candidate; }
	}
	return Best;
}

ATPEncounterEnemy::ATPEncounterEnemy()
{
	bReplicates = true;
	SetReplicateMovement(true);
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = ATPEncounterController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	GetCapsuleComponent()->InitCapsuleSize(40,88);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0,560,0);
	GetCharacterMovement()->bUseRVOAvoidance = true;
	GetCharacterMovement()->AvoidanceConsiderationRadius = 180;
	bUseControllerRotationYaw = false;
	Tags.Add(TEXT("Enemy"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Orb(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	ShapeMaterial = Mat.Object;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chassis"));
	Body->SetupAttachment(GetRootComponent());
	Body->SetStaticMesh(Box.Object);
	Body->SetRelativeLocation(FVector(0,0,-12));
	Body->SetRelativeScale3D(FVector(.60,.72,1.42));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Core->SetupAttachment(GetRootComponent());
	Core->SetStaticMesh(Orb.Object);
	Core->SetRelativeLocation(FVector(14,0,66));
	Core->SetRelativeScale3D(FVector(.49));
	Core->SetCollisionProfileName(TEXT("NoCollision"));
	Core->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Core->SetCollisionObjectType(ECC_Pawn);
	Core->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
	Nameplate = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Identification"));
	Nameplate->SetupAttachment(GetRootComponent());
	Nameplate->SetRelativeLocation(FVector(0,0,145));
	Nameplate->SetHorizontalAlignment(EHTA_Center);
	Nameplate->SetWorldSize(23);
	Nameplate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ATPEncounterEnemy::Configure(ATPActivityDirector* OwnerDirector, ETPEnemyRole InRole, int32 Tier, int32 Players, int32 InOrdinal, bool bEncounterBoss)
{
	Director = OwnerDirector;
	CombatRole = InRole;
	bIsBoss = bEncounterBoss;
	Ordinal = InOrdinal;
	Home = GetActorLocation();
	const auto* Content = GetDefault<UTPActivityContent>();
	const auto& Profile = Content->GetEnemy(CombatRole);
	MaxHealth = FMath::Max(1.f,Profile.Health*(1+(Tier-1)*Content->HealthPerDifficulty+(Players-1)*Content->HealthPerAlly));
	Health = MaxHealth;
	DamageScale = 1+(Tier-1)*Content->DamagePerDifficulty;
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(40.f,Profile.Speed);
	const auto* Entry = ATPActivityDirector::Definition(Director->ActivityId);
	Faction = Entry ? Entry->Faction : NAME_None;
	NextThink = GetWorld()->GetTimeSeconds()+.05f*(Ordinal%6);
	NextAction = NextThink+1;
	OnRep_Appearance();
	ForceNetUpdate();
}

void ATPEncounterEnemy::OnRep_Appearance()
{
	if (!Faction.IsNone()) Tags.AddUnique(Faction);
	if (bIsBoss)
	{
		Tags.AddUnique(TEXT("Boss"));
		Body->SetRelativeScale3D(FVector(.95,1.02,1.55));
		Core->SetRelativeLocation(FVector(22,0,78));
		Core->SetRelativeScale3D(FVector(.70));
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	const FLinearColor Chassis = Faction == TEXT("Continuity") ? FLinearColor(.13f,.29f,.32f) : FLinearColor(.39f,.21f,.15f);
	const FLinearColor Lamp = bShielded ? FLinearColor(.05f,.55f,.95f) :
		bWindingUp ? FLinearColor(1.f,.78f,.06f) : FLinearColor(.95f,.13f,.035f);
	auto Tint = [this](UStaticMeshComponent* Component, FLinearColor Color)
	{
		if (!ShapeMaterial) return;
		auto* MID = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
		if (!MID) MID = Component->CreateDynamicMaterialInstance(0,ShapeMaterial);
		if (MID) MID->SetVectorParameterValue(TEXT("Color"),Color);
	};
	Tint(Body,Chassis);
	Tint(Core,Lamp);
	const FString Label = FString::Printf(TEXT("%s %s   %d%s"),*Faction.ToString(),*GetDefault<UTPActivityContent>()->GetEnemy(CombatRole).Name,
		FMath::CeilToInt(Health),bShielded ? TEXT("   SHIELD") : bWindingUp ? TEXT("   FIRING") : TEXT(""));
	Nameplate->SetText(FText::FromString(Label));
	Nameplate->SetTextRenderColor(bWindingUp ? FColor::Yellow : FColor::White);
}

void ATPEncounterEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
		{
			FVector Eye; FRotator Rot;
			PC->GetPlayerViewPoint(Eye,Rot);
			const FVector Offset = Eye-Nameplate->GetComponentLocation();
			Nameplate->SetVisibility(Offset.SizeSquared() < FMath::Square(2600.f));
			Nameplate->SetWorldRotation(FRotator(0,Offset.Rotation().Yaw,0));
		}
	}
	if (!HasAuthority() || !Director || Health <= 0) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (bWindingUp && Now >= ReleaseTime) ResolveAttack(Now);
	if (Now >= NextThink)
	{
		NextThink = Now+.42f;
		Think(Now);
	}
	if (bMoving && !bWindingUp)
	{
		const FVector Delta = Waypoint-GetActorLocation();
		if (Delta.SizeSquared2D() > FMath::Square(32.f)) AddMovementInput(Delta.GetSafeNormal2D());
	}
}

void ATPEncounterEnemy::Think(float Now)
{
	if (bWindingUp) return;
	auto* AI = Cast<ATPEncounterController>(GetController());
	if (!AI) return;
	APawn* Target = AI->SelectTarget(Director);
	if (Target) Director->ShareContact(Target);
	else Target = Director->SquadContact(GetActorLocation());
	if (!Target && Director->IsLivePlayer(CurrentTarget.Get()) && Now-LastSeenAt < 5) Target = CurrentTarget.Get();
	CurrentTarget = Target;
	bMoving = false;
	const FVector Here = GetActorLocation();
	const auto& P = GetDefault<UTPActivityContent>()->GetEnemy(CombatRole);
	FVector Destination = Home;
	if (Target)
	{
		const FVector TargetLocation = Target->GetActorLocation();
		const FVector Eye = Here+FVector(0,0,49);
		const FVector Aim = TargetLocation+FVector(0,0,12);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TPEnemySight),false,this);
		FHitResult Hit;
		const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit,Eye,Aim,ECC_Visibility,Query) && Hit.GetActor() != Target;
		if (!bBlocked)
		{
			LastSeenAt = Now;
			LastSeen = TargetLocation;
		}
		else if (Now-LastSeenAt >= 5)
		{
			// Investigate the location communicated by the squad; firing still requires sight.
			LastSeen = TargetLocation;
		}
		const float Range = FVector::Dist2D(Here,TargetLocation);
		if (!bBlocked && !bShielded && Range <= P.Range && Now >= NextAction)
		{
			AimPoint = Aim;
			ReleaseTime = Now+FMath::Max(.15f,P.Windup);
			bWindingUp = true;
			SetActorRotation(FRotator(0,(Aim-Here).Rotation().Yaw,0));
			OnRep_Appearance();
			ForceNetUpdate();
			return;
		}
		Destination = bBlocked ? LastSeen : TargetLocation;
		if (CombatRole == ETPEnemyRole::Flank && Range > P.Range*.65f)
		{
			const FVector Side = FVector::CrossProduct((TargetLocation-Here).GetSafeNormal2D(),FVector::UpVector);
			Destination += Side*((Ordinal%2 ? 1 : -1)*430);
		}
		else if (CombatRole != ETPEnemyRole::Rush && !bBlocked && Range < P.Range*.85f)
		{
			const bool bSeekCover = (CombatRole == ETPEnemyRole::Rifle || CombatRole == ETPEnemyRole::Heavy) && NextAction-Now > .85f;
			if (!bSeekCover) return;
			Destination = Director->Layout->NearestCover(Here,TargetLocation);
		}
	}
	else
	{
		// Patrol towards the objective, then sweep a neighboring lane.
		const float Cycle = FMath::FloorToFloat((Now+Ordinal)/5);
		Destination += FVector(-360,FMath::Fmod(Cycle,2.f) < 1 ? 200 : -200,0);
	}
	Waypoint = Director->Layout->NextWaypoint(Here,Destination);
	bMoving = FVector::DistSquared2D(Here,Waypoint) > FMath::Square(32.f);
}

void ATPEncounterEnemy::ResolveAttack(float Now)
{
	bWindingUp = false;
	const auto& P = GetDefault<UTPActivityContent>()->GetEnemy(CombatRole);
	NextAction = Now+FMath::Max(.35f,P.AttackInterval*(1-.14f*Phase));
	if (!bShielded && Director->IsLivePlayer(CurrentTarget.Get()))
	{
		const FVector Start = GetActorLocation()+FVector(0,0,49);
		const FVector Direction = (AimPoint-Start).GetSafeNormal();
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TPEnemyShot),false,this);
		FHitResult Hit;
		// The windup locks an aim point. Movement or solid cover can avoid the shot.
		FCollisionObjectQueryParams Solid;
		Solid.AddObjectTypesToQuery(ECC_WorldStatic);
		Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
		Solid.AddObjectTypesToQuery(ECC_Pawn);
		if (GetWorld()->LineTraceSingleByObjectType(Hit,Start,Start+Direction*(P.Range+75),Solid,Query) &&
			Director->IsLivePlayer(Cast<APawn>(Hit.GetActor())))
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(),P.Damage*DamageScale,Direction,Hit,GetController(),this,nullptr);
		}
	}
	OnRep_Appearance();
	ForceNetUpdate();
}

float ATPEncounterEnemy::TakeDamage(float Amount, const FDamageEvent& Event, AController* Source, AActor* Causer)
{
	if (!HasAuthority() || !Director || !Source || !Source->IsPlayerController() || !FMath::IsFinite(Amount) || Amount <= 0 || Health <= 0 || bShielded) return 0;
	const auto* Content = GetDefault<UTPActivityContent>();
	if (Event.IsOfType(FPointDamageEvent::ClassID))
	{
		const auto& Hit = static_cast<const FPointDamageEvent&>(Event).HitInfo;
		if (Hit.GetComponent() == Core || Hit.ImpactPoint.Z > GetActorLocation().Z+45)
			Amount *= FMath::Max(1.f,Content->WeakPointMultiplier);
	}
	const float Before = Health;
	float NextHealth = FMath::Max(0.f,Before-Amount);
	if (bIsBoss && Phase < 2)
	{
		const float First = FMath::Clamp(Content->BossFirstPhase,.15f,.9f);
		const float Threshold = MaxHealth*(Phase == 0 ? First : FMath::Clamp(Content->BossSecondPhase,.05f,First-.05f));
		if (NextHealth <= Threshold)
		{
			NextHealth = Threshold;
			++Phase;
			bShielded = true;
			bWindingUp = false;
			Director->BossPhaseChanged(this,Phase);
		}
	}
	Health = NextHealth;
	const float Applied = Before-Health;
	Super::TakeDamage(Applied,Event,Source,Causer);
	Director->EnemyHit(Source);
	if (APawn* Attacker = Source->GetPawn())
	{
		CurrentTarget = Attacker;
		LastSeen = Attacker->GetActorLocation();
		LastSeenAt = GetWorld()->GetTimeSeconds();
		Director->ShareContact(Attacker);
	}
	if (Health <= 0)
	{
		Director->EnemyDied(this,Source);
		Destroy();
	}
	else { OnRep_Appearance(); ForceNetUpdate(); }
	return Applied;
}

void ATPEncounterEnemy::DisarmShield()
{
	if (!HasAuthority()) return;
	bShielded = false;
	OnRep_Appearance();
	ForceNetUpdate();
}

void ATPEncounterEnemy::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority())
	{
		if (auto* AI = Cast<ATPEncounterController>(GetController()))
		{
			AI->UnPossess();
			AI->Destroy();
		}
	}
	Super::EndPlay(Reason);
}

void ATPEncounterEnemy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPEncounterEnemy,CombatRole);
	DOREPLIFETIME(ATPEncounterEnemy,bIsBoss);
	DOREPLIFETIME(ATPEncounterEnemy,Health);
	DOREPLIFETIME(ATPEncounterEnemy,MaxHealth);
	DOREPLIFETIME(ATPEncounterEnemy,bShielded);
	DOREPLIFETIME(ATPEncounterEnemy,bWindingUp);
	DOREPLIFETIME(ATPEncounterEnemy,Faction);
	DOREPLIFETIME(ATPEncounterEnemy,Phase);
}
