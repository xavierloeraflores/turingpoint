#include "ShooterDrone.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "World/TPActivityDirector.h"
#include "PhysicsEngine/RadialForceComponent.h"
#include "ShooterCharacter.h"
#include "ShooterGameMode.h"
#include "ShooterProjectile.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FVector Hubs[] = {{39,-48,9}, {39,48,9}, {-39,-48,9}, {-39,48,9}};
	const FVector Muzzle(26, 0, -16.4);
	constexpr float ScanRange = 2400.0f;
}

AShooterDrone::AShooterDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	SetReplicateMovement(true);
	AutoPossessAI = EAutoPossessAI::Disabled;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyAsset(TEXT("/Game/Variant_Shooter/Enemies/CombatDrone/SM_DroneChassis"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BladeAsset(TEXT("/Game/Variant_Shooter/Enemies/CombatDrone/SM_DroneRotor"));
	static ConstructorHelpers::FClassFinder<AShooterProjectile> Bullet(TEXT("/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/BP_ShooterProjectile_Bullet"));
	static ConstructorHelpers::FClassFinder<AActor> Flash(TEXT("/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/BP_ShooterGrenadeExplosion"));
	ProjectileClass = Bullet.Class;
	ExplosionEffect = Flash.Class;

	Chassis = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chassis"));
	SetRootComponent(Chassis);
	Chassis->SetStaticMesh(BodyAsset.Object);
	Chassis->SetCollisionProfileName(TEXT("PhysicsActor"));
	Chassis->SetNotifyRigidBodyCollision(true);
	Chassis->SetLinearDamping(.28f);
	Chassis->SetAngularDamping(.8f);
	Chassis->BodyInstance.bUseCCD = true;
	Chassis->bApplyImpulseOnDamage = false; // Both hull and rotor hits transfer their impulse to this body.
	Chassis->SetCanEverAffectNavigation(false);

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Hubs); ++Index)
	{
		auto* Rotor = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Rotor%d"), Index));
		Rotor->SetupAttachment(Chassis);
		Rotor->ComponentTags.Add(TEXT("WeakPoint"));
		Rotor->SetStaticMesh(BladeAsset.Object);
		Rotor->SetRelativeLocation(Hubs[Index]);
		Rotor->SetRelativeRotation(FRotator(0, Index * 57.0f, 0));
		Rotor->BodyInstance.bAutoWeld = false;
		Rotor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Rotor->SetCollisionObjectType(ECC_PhysicsBody);
		Rotor->SetCollisionResponseToAllChannels(ECR_Ignore);
		Rotor->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Rotor->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block); // Projectile
		Rotor->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Rotor->SetGenerateOverlapEvents(false);
		Rotor->SetCanEverAffectNavigation(false);
		Rotors.Add(Rotor);
	}

	Blast = CreateDefaultSubobject<URadialForceComponent>(TEXT("ImpactBlast"));
	Blast->SetupAttachment(Chassis);
	Blast->Radius = 310.0f;
	Blast->ImpulseStrength = 470.0f;
	Blast->Falloff = RIF_Linear;
	Blast->bImpulseVelChange = true;
	Blast->bIgnoreOwningActor = true;
	Blast->bAutoActivate = false;
}

ASmallShooterDrone::ASmallShooterDrone()
{
	GetRootComponent()->SetRelativeScale3D(FVector(.7f));
	HullHealth = 60.0f;
	RotorHealth = 15.0f;
	FlightSpeedMultiplier = 1.5f;
	ShotIntervalMultiplier = .55f;
	ShotDamageMultiplier = .5f;
	MassKg = 6.0f;
}

ALargeShooterDrone::ALargeShooterDrone()
{
	GetRootComponent()->SetRelativeScale3D(FVector(1.5f));
	HullHealth = 300.0f;
	RotorHealth = 60.0f;
	FlightSpeedMultiplier = .65f;
	ShotIntervalMultiplier = 1.6f;
	ShotDamageMultiplier = 1.5f;
	MassKg = 30.0f;
}

void AShooterDrone::BeginPlay()
{
	Super::BeginPlay();
	const AShooterGameMode* GM = GetWorld()->GetAuthGameMode<AShooterGameMode>();
	if (GM && !GM->ShouldSpawnEnemyNPCs())
	{
		Destroy();
		return;
	}

	Home = FlightGoal = GetActorLocation();
	RemainingHull = HullHealth;
	for (float& HP : RemainingRotorHP)
	{
		HP = RotorHealth;
	}
	NextShot = GetWorld()->GetTimeSeconds() + 2.0f * ShotIntervalMultiplier;
	Chassis->SetSimulatePhysics(true);
	Chassis->SetMassOverrideInKg(NAME_None, MassKg);
	RefreshRotors();
}

void AShooterDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && !bCrashing)
	{
		const float Time = GetWorld()->GetTimeSeconds();
		if (Time >= NextScan)
		{
			UpdateTarget(Time);
			NextScan = Time + .22f;
		}
		ApplyFlightForces();
		if (Time >= NextShot && Target.IsValid())
		{
			FireIfAligned(Time);
		}
	}

	SpinSpeed = FMath::FInterpTo(SpinSpeed, bCrashing ? 0.0f : 1980.0f, DeltaSeconds, bCrashing ? 2.5f : 5.0f);
	for (int32 Index = 0; Index < Rotors.Num(); ++Index)
	{
		if (!(BrokenRotors & (1 << Index)))
		{
			const float Direction = Index == 0 || Index == 3 ? 1.0f : -1.0f;
			Rotors[Index]->AddLocalRotation(FRotator(0, Direction * SpinSpeed * DeltaSeconds, 0));
		}
	}
}

void AShooterDrone::UpdateTarget(float Time)
{
	Target.Reset();
	const FVector Here = GetActorLocation();
	float BestDistSq = FMath::Square(ScanRange);
	const auto* Director = Cast<ATPActivityDirector>(GetOwner());
	APawn* Pursuit = nullptr;
	double NearestDistSq = DBL_MAX;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DroneSight), false, this);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Pawn = It->IsValid() ? It->Get()->GetPawn() : nullptr;
		const AShooterCharacter* Character = Cast<AShooterCharacter>(Pawn);
		if (!IsValid(Pawn) || (Director && !Director->IsLivePlayer(Pawn)) || (Character && Character->IsDead()) || Pawn->ActorHasTag(TEXT("Dead")))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Here, Pawn->GetActorLocation());
		if (Director && DistSq < NearestDistSq)
		{
			Pursuit = Pawn;
			NearestDistSq = DistSq;
		}
		FHitResult Sight;
		if (DistSq < BestDistSq && (!GetWorld()->LineTraceSingleByChannel(Sight, Here, Pawn->GetActorLocation(), ECC_Visibility, Query) || Sight.GetActor() == Pawn))
		{
			Target = Pawn;
			BestDistSq = DistSq;
		}
	}

	FlightGoal = Home;
	if (Target.IsValid())
	{
		const FVector PlayerLocation = Target->GetActorLocation();
		const FVector Away = (Here - PlayerLocation).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		const float Strafe = FMath::Sin(Time * .65f * FlightSpeedMultiplier) * (BrokenRotors ? 45.0f : 155.0f);
		FlightGoal = PlayerLocation + Away * 680.0f + FVector::CrossProduct(FVector::UpVector, Away) * Strafe;
		FlightGoal.Z += BrokenRotors ? 85.0f : 190.0f;
	}
	else if (Pursuit)
	{
		// Follow the outpost's walkable corridors at flight height when the player is out of sight.
		FVector Waypoint = Pursuit->GetActorLocation();
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		FNavLocation Start, End;
		const FVector SearchExtent(180, 180, 600);
		if (Nav && Nav->ProjectPointToNavigation(Here, Start, SearchExtent) &&
			Nav->ProjectPointToNavigation(Waypoint, End, SearchExtent))
		{
			const auto* Path = Nav->FindPathToLocationSynchronously(this, Start.Location, End.Location);
			if (Path && Path->IsValid())
			{
				for (const FVector& Point : Path->PathPoints)
				{
					if (FVector::DistSquared2D(Here, Point) > FMath::Square(90.0))
					{
						Waypoint = Point;
						break;
					}
				}
			}
		}
		FlightGoal = Waypoint + FVector(0, 0, BrokenRotors ? 110 : 210);
	}
	else if (BrokenRotors)
	{
		FlightGoal.Z -= 75.0f;
	}
	FlightGoal.Z += FMath::Sin(Time * 1.6f) * 7.0f;

	// Keep the hull and underslung pod clear when crossing raised platforms.
	FHitResult Ground;
	const FVector Ahead = Here + (FlightGoal - Here).GetClampedToMaxSize2D(100.0f) * FVector(1,1,0);
	if (GetWorld()->LineTraceSingleByChannel(Ground, Ahead, Ahead - FVector(0,0,130), ECC_WorldStatic, Query))
	{
		FlightGoal.Z = FMath::Max(FlightGoal.Z, Ground.ImpactPoint.Z + (BrokenRotors ? 60.0 : 105.0));
	}
}

void AShooterDrone::ApplyFlightForces()
{
	const float Gravity = FMath::Max(1.0f, -GetWorld()->GetGravityZ());
	const FVector Here = GetActorLocation();
	const FVector Up = GetActorUpVector();
	const FVector Velocity = Chassis->GetPhysicsLinearVelocity();
	const FVector Error = FlightGoal - Here;
	const bool bDamaged = BrokenRotors != 0;
	const float ClimbSpeed = (bDamaged ? 80.0f : 230.0f) * FlightSpeedMultiplier;
	const FVector PlanarVelocity = (FVector(Error.X, Error.Y, 0) * 1.25).GetClampedToMaxSize(bDamaged ? 145 : 360) * FlightSpeedMultiplier;
	FVector Lean = ((PlanarVelocity - FVector(Velocity.X, Velocity.Y, 0)) * (2.7 / Gravity)).GetClampedToMaxSize(bDamaged ? .20 : .48);
	const int32 Failed = bDamaged ? FMath::CountTrailingZeros(static_cast<uint32>(BrokenRotors)) : INDEX_NONE;
	if (bDamaged)
	{
		Lean += GetActorQuat().RotateVector(Hubs[Failed].GetSafeNormal2D()) * .055;
	}
	const FVector WantedUp = (FVector::UpVector + Lean).GetSafeNormal();
	const FVector AngularVelocity = Chassis->GetPhysicsAngularVelocityInRadians();
	FVector AngularAccel = FVector::CrossProduct(Up, WantedUp) * 40.0 - AngularVelocity * 8.0;
	if (Target.IsValid())
	{
		const FVector Heading = (Target->GetActorLocation() - Here).GetSafeNormal2D();
		const float YawError = FMath::FindDeltaAngleRadians(GetActorForwardVector().HeadingAngle(), Heading.HeadingAngle());
		AngularAccel.Z += FMath::Clamp(YawError * (bDamaged ? 6.0f : 13.0f), -9.0f, 9.0f);
	}
	Chassis->AddTorqueInRadians(AngularAccel, NAME_None, true);

	const float WantedVz = FMath::Clamp(float(Error.Z) * 1.7f, -ClimbSpeed, ClimbSpeed);
	const float Lift = FMath::Clamp((Gravity + (WantedVz - Velocity.Z) * 4.0f) / FMath::Max(Up.Z, .5),
		0.0, Gravity * (bDamaged ? 1.25 : 1.8));
	const FVector TotalForce = Up * (Chassis->GetMass() * Lift);
	for (int32 Index = 0; Index < Rotors.Num(); ++Index)
	{
		if (Index != Failed)
		{
			// With one corner gone, the diagonal pair carries most of the remaining lift.
			const float Share = !bDamaged ? .25f : (Index == (3 - Failed) ? .045f : .4775f);
			Chassis->AddForceAtLocation(TotalForce * Share, Rotors[Index]->GetComponentLocation());
		}
	}
}

void AShooterDrone::FireIfAligned(float Time)
{
	const FVector Origin = GetActorTransform().TransformPosition(Muzzle);
	const FVector Aim = (Target->GetActorLocation() - Origin).GetSafeNormal();
	if (!ProjectileClass || FVector::DotProduct(Aim, GetActorForwardVector()) < .84f)
	{
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DroneFire), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Target->GetActorLocation(), ECC_Visibility, Query) && Hit.GetActor() != Target.Get())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.Owner = Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Start the projectile's swept sphere clear of the pod; recoil acts at the muzzle itself.
	const FVector Launch = Origin + Aim * 24.0f;
	if (AShooterProjectile* Shot = GetWorld()->SpawnActor<AShooterProjectile>(ProjectileClass, Launch, Aim.Rotation(), Params))
	{
		Shot->SetReplicates(true);
		Shot->SetReplicateMovement(true);
		Shot->SetLifeSpan(3.0f);
		Chassis->AddImpulseAtLocation(-Aim * (Chassis->GetMass() * 33.0f), Origin);
	}
	NextShot = Time + (BrokenRotors ? 2.2f : 1.45f) * ShotIntervalMultiplier;
}

float AShooterDrone::TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority() || bCrashing || Damage <= 0.0f)
	{
		return 0.0f;
	}
	const float Applied = Super::TakeDamage(Damage, Event, InstigatorController, Causer);
	if (Applied <= 0.0f)
	{
		return 0.0f;
	}
	int32 RotorIndex = INDEX_NONE;
	if (Event.IsOfType(FPointDamageEvent::ClassID))
	{
		const auto& Point = static_cast<const FPointDamageEvent&>(Event);
		RotorIndex = Rotors.IndexOfByKey(Point.HitInfo.GetComponent());
		const FVector Impact = Point.ShotDirection.GetSafeNormal() * FMath::Min(Applied, 60.f) * 16.f;
		Chassis->AddImpulseAtLocation(Impact, Point.HitInfo.ImpactPoint);
	}
	else if (Causer)
	{
		const FVector Away = (GetActorLocation() - Causer->GetActorLocation()).GetSafeNormal();
		Chassis->AddImpulse(Away * FMath::Min(Applied, 100.f) * 20.f);
	}

	if (RotorIndex == INDEX_NONE)
	{
		RemainingHull -= Applied;
	}
	else if (!(BrokenRotors & (1 << RotorIndex)))
	{
		RemainingRotorHP[RotorIndex] -= Applied;
		if (RemainingRotorHP[RotorIndex] <= 0)
		{
			BrokenRotors |= 1 << RotorIndex;
			RefreshRotors();
			ForceNetUpdate();
		}
	}
	if (RemainingHull <= 0 || FMath::CountBits(BrokenRotors) >= 2)
	{
		CrashInstigator = InstigatorController;
		StartCrash();
	}
	return Applied;
}

void AShooterDrone::RefreshRotors()
{
	for (int32 Index = 0; Index < Rotors.Num(); ++Index)
	{
		const bool bIntact = !(BrokenRotors & (1 << Index));
		Rotors[Index]->SetVisibility(bIntact);
		Rotors[Index]->SetCollisionEnabled(bIntact ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void AShooterDrone::StartCrash()
{
	bCrashing = true;
	Target.Reset();
	Chassis->AddAngularImpulseInRadians(GetActorForwardVector() * 2.9 + GetActorRightVector() * 1.3, NAME_None, true);
	ForceNetUpdate();
}

void AShooterDrone::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved,
	FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
	if (HasAuthority() && bCrashing && !bExploded && MyComp == Chassis && OtherComp &&
		OtherComp->IsPhysicsCollisionEnabled() && !Cast<AShooterProjectile>(Other))
	{
		Explode();
	}
}

void AShooterDrone::Explode()
{
	bExploded = true;
	Blast->FireImpulse();
	UGameplayStatics::ApplyRadialDamageWithFalloff(this, 65, 8, GetActorLocation(), 65, Blast->Radius, 1, nullptr, {this}, this, GetController());
	ShowExplosion(GetActorLocation());
	OnDefeated.Broadcast(this, CrashInstigator.Get());
	if (AShooterGameMode* GM = GetWorld()->GetAuthGameMode<AShooterGameMode>())
	{
		GM->IncrementTeamScore(1);
	}
	Destroy();
}

void AShooterDrone::ShowExplosion_Implementation(FVector_NetQuantize Location)
{
	if (GetNetMode() != NM_DedicatedServer && ExplosionEffect)
	{
		GetWorld()->SpawnActor<AActor>(ExplosionEffect, Location, FRotator::ZeroRotator);
	}
}

void AShooterDrone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShooterDrone, BrokenRotors);
	DOREPLIFETIME(AShooterDrone, bCrashing);
}
