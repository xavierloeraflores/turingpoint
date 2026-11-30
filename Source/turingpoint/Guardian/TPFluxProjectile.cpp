#include "Guardian/TPFluxProjectile.h"
#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPGuardianEffects.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ATPFluxProjectile::ATPFluxProjectile()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(45.f);
	InitialLifeSpan = 4.f;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("FluxCollision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(7.f);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetGenerateOverlapEvents(false);
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FluxOrb"));
	Visual->SetupAttachment(Collision);
	Visual->SetRelativeScale3D(FVector(.14f));
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	Visual->SetStaticMesh(Sphere.Object);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
	Movement->UpdatedComponent = Collision;
	Movement->InitialSpeed = 2400.f;
	Movement->Velocity = FVector::ForwardVector;
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->OnProjectileStop.AddDynamic(this, &ATPFluxProjectile::OnStopped);
}

void ATPFluxProjectile::Configure(float InDamage, float InRadius, float InSpeed, float Gravity, AController* InController, UMaterialInterface* Material)
{
	Damage = InDamage;
	Radius = InRadius;
	DamageController = InController;
	Movement->InitialSpeed = InSpeed;
	Movement->ProjectileGravityScale = Gravity;
	ProjectileMaterial = Material;
	OnRep_Material();
}

void ATPFluxProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, ProjectileMaterial, COND_InitialOnly);
}

void ATPFluxProjectile::OnRep_Material()
{
	if (ProjectileMaterial) Visual->SetMaterial(0, ProjectileMaterial);
}

void ATPFluxProjectile::BeginPlay()
{
	Super::BeginPlay();
	Collision->IgnoreActorWhenMoving(GetInstigator(), true);
	if (!HasAuthority())
	{
		Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Movement->Deactivate();
	}
}

void ATPFluxProjectile::OnStopped(const FHitResult& Hit)
{
	if (!HasAuthority() || bImpacted) return;
	bImpacted = true;
	const FVector Origin = Hit.ImpactPoint + Hit.ImpactNormal * 3.f;
	bool bDamaged = false;
	if (Radius > 0.f)
	{
		bDamaged = ApplySplash(Origin);
	}
	else if (Hit.GetActor())
	{
		bDamaged = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Damage, GetActorForwardVector(),
			Hit, DamageController, this, UTPFluxDamage::StaticClass()) > 0.f && ATPGuardianCharacter::IsCombatTarget(Hit.GetActor());
	}
	if (bDamaged)
	{
		if (auto* Guardian = Cast<ATPGuardianCharacter>(GetInstigator())) Guardian->ConfirmHit(false);
	}
	Destroy();
}

bool ATPFluxProjectile::ApplySplash(const FVector& Origin)
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(FluxSplash), false, this);
	Query.AddIgnoredActor(GetInstigator());
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams::AllDynamicObjects,
		FCollisionShape::MakeSphere(Radius), Query);
	TMap<AActor*, float> DamageByActor;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		UPrimitiveComponent* Shape = Overlap.GetComponent();
		if (!IsValid(Target) || !Target->CanBeDamaged() || !Shape) continue;
		FHitResult Sight;
		const FVector Center = Shape->Bounds.Origin;
		if (GetWorld()->LineTraceSingleByChannel(Sight, Origin, Center, ECC_Visibility, Query) && Sight.GetActor() != Target) continue;
		const double Distance = FVector::Distance(Origin, Sight.bBlockingHit ? FVector(Sight.ImpactPoint) : Center);
		const float LocalDamage = FMath::GetMappedRangeValueClamped(FVector2D(Radius * .3f, Radius), FVector2D(Damage, Damage * .35f), Distance);
		float& Best = DamageByActor.FindOrAdd(Target);
		Best = FMath::Max(Best, LocalDamage);
	}

	bool bHitTarget = false;
	for (const auto& [Target, LocalDamage] : DamageByActor)
	{
		if (!IsValid(Target)) continue;
		// Supply the resolved falloff to any actor overriding TakeDamage. Its return value honors immunities and team vetoes.
		const bool bCombatTarget = ATPGuardianCharacter::IsCombatTarget(Target);
		const float Applied = UGameplayStatics::ApplyDamage(Target, LocalDamage, DamageController, this, UTPFluxDamage::StaticClass());
		bHitTarget |= bCombatTarget && Applied > 0.f;
	}
	return bHitTarget;
}
