#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "ShooterDrone.h"
#include "ShooterCharacter.h"
#include "ShooterProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShooterDroneFlightTest, "TuringPoint.Shooter.Drone.FlightAndRotorDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShooterDroneFlightTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Sim;
	if (!Sim.CreateTestWorld(EWorldType::Game))
	{
		Sim.ForwardErrorMessages(this);
		return false;
	}
	Sim.GetTestWorld()->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	if (!Sim.BeginPlayInTestWorld())
	{
		Sim.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Sim.GetTestWorld();
	auto Advance = [&Sim](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Sim.TickTestWorld(1.0f / 60.0f);
		}
	};
	AActor* Floor = World->SpawnActor<AActor>();
	UBoxComponent* Slab = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Slab);
	Slab->SetBoxExtent(FVector(2000, 2000, 20));
	Slab->SetWorldLocation(FVector(0, 0, -20));
	Slab->SetCollisionProfileName(TEXT("BlockAll"));
	Slab->RegisterComponent();

	const FVector Start(0, 0, 520);
	AShooterDrone* Drone = World->SpawnActor<AShooterDrone>(Start, FRotator::ZeroRotator);
	auto* Body = CastChecked<UStaticMeshComponent>(Drone->GetRootComponent());
	Advance(120);
	TestTrue(TEXT("Chassis hovers under Chaos"), Body->IsSimulatingPhysics() && FMath::Abs(Drone->GetActorLocation().Z - Start.Z) < 30);

	APlayerController* PC = World->SpawnActor<APlayerController>();
	UClass* PlayerClass = LoadClass<AShooterCharacter>(nullptr, TEXT("/Game/Variant_Shooter/Blueprints/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	AShooterCharacter* Player = World->SpawnActor<AShooterCharacter>(PlayerClass, FVector(790, 0, 320), FRotator::ZeroRotator);
	Player->GetCharacterMovement()->DisableMovement();
	PC->Possess(Player);
	const FFloatProperty* MaxHP = FindFProperty<FFloatProperty>(PlayerClass, TEXT("MaxHP"));
	if (!TestNotNull(TEXT("Shooter character health setting"), MaxHP))
	{
		return false;
	}
	const float PrimerDamage = MaxHP->GetPropertyValue_InContainer(Player) - 1.0f;
	UGameplayStatics::ApplyDamage(Player, PrimerDamage, nullptr, nullptr, nullptr);
	bool bFired = false;
	for (int32 Frame = 0; Frame < 180 && !bFired; ++Frame)
	{
		const FVector Before = Body->GetPhysicsLinearVelocity();
		Advance(1);
		for (TActorIterator<AShooterProjectile> Shot(World); Shot; ++Shot)
		{
			if (Shot->GetInstigator() == Drone)
			{
				bFired = true;
				// The physics scene can publish the impulse on the frame after the shot is spawned.
				Advance(1);
				const double Kick = Body->GetPhysicsLinearVelocity().X - Before.X;
				TestTrue(FString::Printf(TEXT("Firing kicks the chassis backwards (delta X %.1f cm/s)"), Kick), Kick < -8);
				break;
			}
		}
	}
	TestTrue(TEXT("Drone acquires a player and fires a game projectile"), bFired);
	Advance(30);
	TestTrue(TEXT("Drone projectile damages the shooter character"), Player->IsDead());
	PC->UnPossess();
	AShooterCharacter* Shooter = World->SpawnActor<AShooterCharacter>(PlayerClass, FVector(-800,0,95), FRotator::ZeroRotator);
	UGameplayStatics::ApplyDamage(Shooter, PrimerDamage, nullptr, nullptr, nullptr);
	Advance(180);

	UClass* Bullet = LoadClass<AShooterProjectile>(nullptr, TEXT("/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/BP_ShooterProjectile_Bullet.BP_ShooterProjectile_Bullet_C"));
	auto ShootRotor = [&](int32 Index)
	{
		auto* Rotor = CastChecked<UStaticMeshComponent>(Drone->GetDefaultSubobjectByName(*FString::Printf(TEXT("Rotor%d"), Index)));
		const FVector Hub = Rotor->GetComponentLocation();
		FHitResult Hit;
		World->LineTraceSingleByChannel(Hit, Hub + FVector(0,0,60), Hub, ECC_Visibility);
		TestTrue(TEXT("Aim trace resolves the individual rotor"), Hit.GetComponent() == Rotor);
		FActorSpawnParameters Params;
		Params.Owner = Params.Instigator = Shooter;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<AShooterProjectile>(Bullet, Hub + FVector(0,0,65), FRotator(-90,0,0), Params);
		Advance(5);
		TestFalse(TEXT("A stock bullet breaks the targeted rotor"), Rotor->IsVisible());
		TestTrue(TEXT("Broken rotor stops intercepting bullets"), Rotor->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	};
	ShootRotor(0);
	const float FirstHitSpin = Body->GetPhysicsAngularVelocityInRadians().Size();
	TestTrue(TEXT("Off-centre hit imparts angular momentum"), FirstHitSpin > .1f);
	Advance(180);
	const double LimpHeight = Drone->GetActorLocation().Z;
	TestTrue(TEXT("Three rotors sustain a lower hover"), LimpHeight > 340 && LimpHeight < Start.Z - 30);
	ShootRotor(2);
	TestTrue(TEXT("Second loss starts an airborne crash"), IsValid(Drone) && Drone->GetActorLocation().Z > 200);
	Advance(18);
	TestTrue(TEXT("Wreck falls under gravity"), IsValid(Drone) && Drone->GetActorLocation().Z < LimpHeight - 20);
	const FVector FallingAt = Drone->GetActorLocation();
	Shooter->SetActorLocation(FVector(FallingAt.X, FallingAt.Y + 120, 95));
	for (int32 Frame = 0; Frame < 180 && IsValid(Drone); ++Frame)
	{
		Advance(1);
	}
	TestFalse(TEXT("Ground contact destroys the wreck"), IsValid(Drone));
	UClass* Flash = LoadClass<AActor>(nullptr, TEXT("/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/BP_ShooterGrenadeExplosion.BP_ShooterGrenadeExplosion_C"));
	TArray<AActor*> Explosions;
	UGameplayStatics::GetAllActorsOfClass(World, Flash, Explosions);
	TestEqual(TEXT("Impact produces exactly one explosion"), Explosions.Num(), 1);
	TestTrue(TEXT("Crash blast damages a nearby character"), Shooter->IsDead());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShooterDroneSizesTest, "TuringPoint.Shooter.Drone.SizeBalance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShooterDroneSizesTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Sim;
	if (!Sim.CreateTestWorld(EWorldType::Game)) return false;
	UWorld* World = Sim.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	if (!Sim.BeginPlayInTestWorld()) return false;

	auto* PC = World->SpawnActor<APlayerController>();
	auto* Player = World->SpawnActor<ADefaultPawn>(FVector(2250, 0, 300), FRotator::ZeroRotator);
	PC->Possess(Player);

	UClass* const Classes[] = {ASmallShooterDrone::StaticClass(), AShooterDrone::StaticClass(), ALargeShooterDrone::StaticClass()};
	const float HullHP[] = {60, 120, 300};
	double Travel[3] = {}, Interval[3] = {};
	float ShotDamage[3] = {};
	const auto* DamageProperty = FindFProperty<FFloatProperty>(AShooterProjectile::StaticClass(), TEXT("HitDamage"));
	if (!TestNotNull(TEXT("Projectile hit damage"), DamageProperty)) return false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Classes); ++Index)
	{
		auto* Drone = World->SpawnActor<AShooterDrone>(Classes[Index], FVector(0, 0, 490), FRotator::ZeroRotator);
		TArray<double> ShotTimes;
		const auto Handle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([&](AActor* Actor)
		{
			if (auto* Shot = Cast<AShooterProjectile>(Actor); Shot && Shot->GetInstigator() == Drone)
			{
				ShotTimes.Add(World->GetTimeSeconds());
				ShotDamage[Index] = DamageProperty->GetPropertyValue_InContainer(Shot);
			}
		}));
		for (int32 Frame = 1; Frame <= 480; ++Frame)
		{
			Sim.TickTestWorld(1.f / 60.f);
			if (Frame == 180) Travel[Index] = Drone->GetActorLocation().X;
		}
		World->RemoveOnActorSpawnedHandler(Handle);
		if (!TestTrue(TEXT("Each drone fires repeatedly during pursuit"), ShotTimes.Num() >= 2)) return false;
		Interval[Index] = ShotTimes[1] - ShotTimes[0];

		UGameplayStatics::ApplyDamage(Drone, HullHP[Index] - 1, nullptr, nullptr, nullptr);
		TestEqual(TEXT("Hull survives up to its rated health"), UGameplayStatics::ApplyDamage(Drone, 1, nullptr, nullptr, nullptr), 1.f);
		TestEqual(TEXT("Depleting the hull starts a crash"), UGameplayStatics::ApplyDamage(Drone, 1, nullptr, nullptr, nullptr), 0.f);
		Drone->Destroy();
	}
	TestTrue(TEXT("Smaller drones cover more ground during pursuit"), Travel[0] > Travel[1] && Travel[1] > Travel[2] && Travel[2] > 0);
	TestTrue(TEXT("Smaller drones fire more frequently"), Interval[0] < Interval[1] && Interval[1] < Interval[2]);
	TestTrue(TEXT("Larger drones fire stronger rounds"), ShotDamage[0] < ShotDamage[1] && ShotDamage[1] < ShotDamage[2]);
	return !HasAnyErrors();
}

#endif
