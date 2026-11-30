#include "Enemies/TPEnemyRound.h"
#include "World/TPActivityDirector.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float RoundSpeed = 2200.f;
	constexpr float RoundRadius = 2.f;
}

ATPEnemyRound::ATPEnemyRound()
{
	bReplicates = true;
	SetReplicateMovement(true);
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Flight")));

	auto* Core = CreateDefaultSubobject<UEnemyRoundTracer>(TEXT("Round"));
	Core->SetupAttachment(GetRootComponent());
	Core->SetRelativeScale3D(FVector(.04f));
	Core->SetRelativeLocation(FVector::ZeroVector);
	auto* Tracer = CreateDefaultSubobject<UEnemyRoundTracer>(TEXT("Tracer"));
	Tracer->SetupAttachment(GetRootComponent());
}

UEnemyRoundTracer::UEnemyRoundTracer()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/Weapons/GrenadeLauncher/Materials/M_ProjectileBullet"));
	SetStaticMesh(Sphere.Object);
	SetMaterial(0, Glow.Object);
	SetRelativeScale3D(FVector(.32f, .018f, .018f));
	SetRelativeLocation(FVector(-16.f, 0.f, 0.f));
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCastShadow(false);
}

void ATPEnemyRound::Fire(APawn* Shooter, FVector Origin, FVector Direction, float Range, float Damage, ATPActivityDirector* Encounter)
{
	if (!Shooter->HasAuthority() || Direction.IsNearlyZero() || Range <= 0.f) return;
	FActorSpawnParameters Params;
	Params.Owner = Shooter;
	Params.Instigator = Shooter;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Round = Shooter->GetWorld()->SpawnActor<ATPEnemyRound>(Origin, Direction.Rotation(), Params))
	{
		Round->RemainingRange = Range;
		Round->ImpactDamage = Damage;
		Round->DamageController = Shooter->GetController();
		Round->Director = Encounter;
	}
}

void ATPEnemyRound::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FVector Start = GetActorLocation();
	const FVector Direction = GetActorForwardVector();
	const float Travel = RoundSpeed * DeltaSeconds;
	if (!HasAuthority())
	{
		SetActorLocation(Start + Direction * Travel);
		return;
	}
	const float Step = FMath::Min(Travel, RemainingRange);
	const FVector End = Start + Direction * Step;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyRound), false, GetInstigator());
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(RoundRadius), Query))
	{
		auto* Pawn = Cast<APawn>(Hit.GetActor());
		if (IsValid(Pawn) && Pawn->IsPlayerControlled() && Pawn->CanBeDamaged() && !Pawn->ActorHasTag(TEXT("Dead"))
			&& (Director.IsExplicitlyNull() || (Director.IsValid() && Director->IsLivePlayer(Pawn))))
		{
			UGameplayStatics::ApplyPointDamage(Pawn, ImpactDamage, Direction, Hit, DamageController.Get(), this, nullptr);
		}
		Destroy();
		return;
	}
	SetActorLocation(End);
	RemainingRange -= Step;
	if (RemainingRange <= 0.f) Destroy();
}
