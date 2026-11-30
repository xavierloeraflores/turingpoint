#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Enemies/RevenantEnemy.h"
#include "Variant_Shooter/AI/ShooterDrone.h"
#include "Components/StaticMeshComponent.h"
#include "Operations/TPExpedition.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "World/TPSurvivalIngress.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Tests/NetTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPSurvivalTest, "TuringPoint.World.ArcticSurvival",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPSurvivalTest::RunTest(const FString& Parameters)
{
	const FString Scratch = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString());
	IFileManager::Get().MakeDirectory(*Scratch, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Scratch, false, true); };
	TGuardValue<FString> LocalConfig(GGameUserSettingsIni, Scratch / TEXT("Local.ini"));
	TGuardValue<FString> Profiles(GetMutableDefault<ATPExpeditionState>()->Progression->LocalProfileDirectory, Scratch);
	ON_SCOPE_EXIT { GConfig->UnloadFile(GGameUserSettingsIni); };

	UE::Net::FTestWorlds Worlds(TEXT("/Game/Operations/ArcticOutpost?listen"));
	UWorld* World = Worlds.Server.GetWorld();
	auto* Mode = World->GetAuthGameMode<ATPExpeditionMode>();
	if (!TestNotNull(TEXT("Expedition game mode"), Mode) || !TestNotNull(TEXT("Director"), Mode->Director.Get())) return false;
	auto* Director = Mode->Director.Get();
	if (!TestEqual(TEXT("Direct map entry selects survival"), Director->ActivityId, FName(TEXT("Survival")))) return false;
	Worlds.SetTickInSeconds(.1f);
	Worlds.TickAll(20);
	TestEqual(TEXT("An empty outpost waits for a player"), Director->ObjectiveTarget, 0);

	auto CheckRoute = [&](FVector Goal)
	{
		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(0,0,15), Goal);
		return TestTrue(FString::Printf(TEXT("Walkable route from the apron to %s"), *Goal.ToString()),
			Path && Path->IsValid() && !Path->IsPartial() && FVector::Dist(Path->PathPoints.Last(), Goal) < 80);
	};
	int32 IngressCount = 0;
	for (TActorIterator<ATPSurvivalIngress> It(World); It; ++It)
	{
		TestNotNull(TEXT("Ingress has a cooked loadout reference"), It->Loadout.Get());
		CheckRoute(It->GetActorLocation() - FVector(0, 0, 100));
		++IngressCount;
	}
	TestEqual(TEXT("Eight perimeter approaches"), IngressCount, 8);
	for (FVector Goal : {FVector(3200,-2500,20), FVector(3200,-2500,525), FVector(700,4300,20),
		FVector(700,4300,445), FVector(-4800,-1700,20), FVector(-4800,-1700,625),
		FVector(4000,700,20), FVector(4000,700,525), FVector(-2900,5900,20), FVector(-2900,5900,435),
		FVector(3900,-6500,20), FVector(3900,-6500,565), FVector(3400,-825,15), FVector(3400,-825,525),
		FVector(6900,5600,15), FVector(-6800,3500,15), FVector(-6300,-4600,15),
		FVector(7500,-2200,15), FVector(-1800,-2900,15)})
		CheckRoute(Goal);

	const FVector PowerRoof(3400,300,525);
	const auto* Crossing = UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(3400,-2000,525), PowerRoof);
	TestTrue(TEXT("Signals and power roofs connect directly over the service lane"),
		Crossing && Crossing->IsValid() && !Crossing->IsPartial() && FVector::Dist(Crossing->PathPoints.Last(), PowerRoof) < 80 &&
		Crossing->GetPathLength() < 2800 && !Crossing->PathPoints.ContainsByPredicate([](const FVector& P) { return P.Z < 500; }));

	if (!TestTrue(TEXT("Client connects"), Worlds.CreateAndConnectClient())) return false;
	auto* PC = Worlds.GetServerPlayerControllerOfClient(0);
	if (!TestTrue(TEXT("First wave starts after arrival"), Worlds.TickUntil([&] { return PC->GetPawn() && Director->ObjectiveTarget == 4; }, 100))) return false;
	auto* Remote = Worlds.FindReplicatedObjectOnClient(Director);
	if (!TestNotNull(TEXT("Client sees director"), Remote)) return false;

	TActorIterator<ARevenantEnemy> First(World);
	if (!TestTrue(TEXT("First Revenant spawned"), bool(First))) return false;
	auto* Enemy = *First;
	const FVector Start = Enemy->GetActorLocation();
	Worlds.TickAll(30);
	TestTrue(TEXT("Distant wave enemy advances across the apron"),
		FVector::DistSquared2D(Start, Enemy->GetActorLocation()) > FMath::Square(100.));
	auto* Replica = Worlds.FindReplicatedObjectOnClient(Enemy);
	if (!TestNotNull(TEXT("Spawned enemy replicated"), Replica)) return false;
	TestEqual(TEXT("Client received the live spawn's kit"), Replica->Loadout.Get(), Enemy->Loadout.Get());
	TestTrue(TEXT("Remote wave enemy plays the replicated pursuit gait"), Worlds.TickUntil([&]
	{
		return (Enemy->GetMotion() == ERevenantMotion::Run || Enemy->GetMotion() == ERevenantMotion::Sprint)
			&& Replica->GetMotion() == Enemy->GetMotion() && Replica->GetMotionClip() == Enemy->GetMotionClip();
	}, 35));
	FHitResult Leg;
	Leg.Component = Enemy->GetMesh();
	Leg.BoneName = TEXT("shin_l");
	UGameplayStatics::ApplyPointDamage(Enemy, 1.f, -Enemy->GetActorForwardVector(), Leg, PC, PC->GetPawn(), nullptr);
	TestTrue(TEXT("A client sees the server interrupt pursuit with the trip performance"), Worlds.TickUntil([&]
	{
		return Replica->GetMotion() == ERevenantMotion::Trip && Replica->GetMotionClip() == Enemy->Loadout->Trip;
	}, 10));
	AShooterDrone* FirstDrone = nullptr;
	if (!TestTrue(TEXT("First wave brings air support"), Worlds.TickUntil([&]
	{
		for (TActorIterator<AShooterDrone> It(World); It; ++It) FirstDrone = *It;
		return FirstDrone != nullptr;
	}, 80))) return false;
	const FVector AirStart = FirstDrone->GetActorLocation();
	if (!TestTrue(TEXT("Wave drone replicates"), Worlds.TickUntil([&]
		{ return Worlds.FindReplicatedObjectOnClient(FirstDrone) != nullptr; }, 40))) return false;
	const FVector Apron = PC->GetPawn()->GetActorLocation();
	const double StartingDistance = FVector::Dist2D(AirStart, Apron);
	const bool bAdvanced = Worlds.TickUntil([&]
		{ return FVector::Dist2D(FirstDrone->GetActorLocation(), Apron) < StartingDistance - 150; }, 120);
	TestTrue(FString::Printf(TEXT("Drone closes on the apron from %s (reached %s)"), *AirStart.ToCompactString(),
		*FirstDrone->GetActorLocation().ToCompactString()), bAdvanced);

	// A player can hold the far side of the map without returning to a trigger.
	if (!TestTrue(TEXT("Guardian can occupy the motor pool roof"),
		PC->GetPawn()->TeleportTo(FVector(-4800,-1700,730), FRotator::ZeroRotator))) return false;
	for (int32 Wave = 1; Wave <= 3; ++Wave)
	{
		const int32 Target = 3 + Wave;
		if (!TestTrue(TEXT("Next wave reaches the client"), Worlds.TickUntil([&] { return Remote->ObjectiveTarget == Target; }, 100))) return false;
		int32 DroneKills = 0;
		for (int32 Kills = 0; Kills < Target; ++Kills)
		{
			APawn* Victim = nullptr;
			if (!TestTrue(TEXT("Wave continues spawning"), Worlds.TickUntil([&]
			{
				for (TActorIterator<ARevenantEnemy> It(World); It; ++It)
					if (!It->IsDefeated()) { Victim = *It; return true; }
				for (TActorIterator<AShooterDrone> It(World); It; ++It)
					{ Victim = *It; return true; }
				return false;
			}, 60))) return false;
			if (auto* Drone = Cast<AShooterDrone>(Victim))
			{
				++DroneKills;
				const float ExpectedScales[] = {.7f, 1.0f, 1.5f};
				const FVector ExpectedScale(ExpectedScales[Wave - 1]);
				TestTrue(TEXT("First three waves introduce small, medium and large drones"),
					Drone->GetActorScale3D().Equals(ExpectedScale, .01));
				if (!TestTrue(TEXT("Client sees the same drone size"), Worlds.TickUntil([&]
				{
					const auto* ClientDrone = Worlds.FindReplicatedObjectOnClient(Drone);
					return ClientDrone && ClientDrone->GetClass() == Drone->GetClass() &&
						ClientDrone->GetActorScale3D().Equals(ExpectedScale, .01);
				}, 40))) return false;
				bool bCredited = false;
				const FDelegateHandle Receipt = Drone->OnDefeated.AddLambda([&](APawn*, AController* Killer)
					{ bCredited = Killer == PC; });
				for (FName Name : {FName(TEXT("Rotor0")), FName(TEXT("Rotor1"))})
				{
					auto* Rotor = CastChecked<UStaticMeshComponent>(Drone->GetDefaultSubobjectByName(Name));
					const FVector Hub = Rotor->GetComponentLocation();
					const FVector Up = Drone->GetActorUpVector();
					FHitResult Hit;
					World->LineTraceSingleByChannel(Hit, Hub + Up * 40, Hub, ECC_Visibility,
						FCollisionQueryParams(SCENE_QUERY_STAT(SurvivalRotorShot), true));
					if (!TestTrue(TEXT("Guardian visibility trace hits a rotor weak point"),
						Hit.GetComponent() == Rotor && Rotor->ComponentHasTag(TEXT("WeakPoint"))))
					{
						Drone->OnDefeated.Remove(Receipt);
						return false;
					}
					UGameplayStatics::ApplyPointDamage(Drone, 100, -Up, Hit, PC, PC->GetPawn(), nullptr);
				}
				TestTrue(TEXT("Drone crash counts toward wave completion"), Worlds.TickUntil([&]
					{ return !IsValid(Victim); }, 80));
				if (IsValid(Drone)) Drone->OnDefeated.Remove(Receipt);
				TestTrue(TEXT("Crash preserves the Guardian's kill credit"), bCredited);
			}
			else UGameplayStatics::ApplyDamage(Victim, 10000, PC, PC->GetPawn(), nullptr);
		}
		TestEqual(TEXT("One drone for every four wave slots"), DroneKills, Target / 4);
		TestTrue(TEXT("Clear starts the timed intermission"), Director->ObjectiveTarget == 0 && Director->Deadline > World->GetTimeSeconds());
		Worlds.TickAll(25);
		TestEqual(TEXT("No early wave during intermission"), Remote->ObjectiveTarget, 0);
		TestFalse(TEXT("Survival remains active"), Remote->bActivityComplete);
	}
	return !HasAnyErrors();
}
#endif
