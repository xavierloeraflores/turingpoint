#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Enemies/RevenantEnemy.h"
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

	// A player can hold the far side of the map without returning to a trigger.
	if (!TestTrue(TEXT("Guardian can occupy the motor pool roof"),
		PC->GetPawn()->TeleportTo(FVector(-4800,-1700,730), FRotator::ZeroRotator))) return false;
	for (int32 Wave = 1; Wave <= 3; ++Wave)
	{
		const int32 Target = 3 + Wave;
		if (!TestTrue(TEXT("Next wave reaches the client"), Worlds.TickUntil([&] { return Remote->ObjectiveTarget == Target; }, 100))) return false;
		for (int32 Kills = 0; Kills < Target; ++Kills)
		{
			ARevenantEnemy* Victim = nullptr;
			if (!TestTrue(TEXT("Wave continues spawning"), Worlds.TickUntil([&]
			{
				for (TActorIterator<ARevenantEnemy> It(World); It; ++It)
					if (!It->IsDefeated()) { Victim = *It; return true; }
				return false;
			}, 60))) return false;
			UGameplayStatics::ApplyDamage(Victim, 10000, PC, PC->GetPawn(), nullptr);
		}
		TestTrue(TEXT("Clear starts the timed intermission"), Director->ObjectiveTarget == 0 && Director->Deadline > World->GetTimeSeconds());
		Worlds.TickAll(25);
		TestEqual(TEXT("No early wave during intermission"), Remote->ObjectiveTarget, 0);
		TestFalse(TEXT("Survival remains active"), Remote->bActivityComplete);
	}
	return !HasAnyErrors();
}
#endif
