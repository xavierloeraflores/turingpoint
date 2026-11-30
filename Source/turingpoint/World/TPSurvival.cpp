#include "World/TPActivityDirector.h"
#include "World/TPSurvivalIngress.h"
#include "Enemies/RevenantEnemy.h"
#include "Variant_Shooter/AI/ShooterDrone.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void ATPActivityDirector::PrepareSurvival()
{
	Ingresses.Reset();
	for (TActorIterator<ATPSurvivalIngress> It(GetWorld()); It; ++It)
		if (It->Loadout) Ingresses.Add(*It);
	WavesSent = 0;
	ObjectiveText = TEXT("Survival  /  Waiting for fireteam");
}

void ATPActivityDirector::TickSurvival(float Now)
{
	TArray<FVector> Players;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const auto* PC = It->Get(); PC && IsLivePlayer(PC->GetPawn()))
			Players.Add(PC->GetPawn()->GetActorLocation());
	if (Players.IsEmpty() || Ingresses.IsEmpty()) return;

	if (ObjectiveTarget == 0)
	{
		if (Deadline > Now) return;
		++WavesSent;
		ObjectiveTarget = 3 + FMath::Min(WavesSent, 12) + (Players.Num() - 1) * 2 + Difficulty - 1;
		ObjectiveProgress = 0;
		Deadline = 0;
		ObjectiveText = FString::Printf(TEXT("Wave %d  /  Repel the assault"), WavesSent);
	}

	// Refill a lost spawn (e.g. fall out of world) without counting it as a kill.
	SurvivalEnemies.RemoveAll([](const auto& Enemy) { return !Enemy.IsValid(); });
	if (SurvivalEnemies.Num() >= 10 || SurvivalEnemies.Num() + ObjectiveProgress >= ObjectiveTarget) return;
	for (int32 Attempt = 0; Attempt < Ingresses.Num(); ++Attempt)
	{
		auto* Ingress = Ingresses[SpawnOrdinal].Get();
		SpawnOrdinal = (SpawnOrdinal + 1) % Ingresses.Num();
		if (!Ingress || Players.ContainsByPredicate([Ingress](const FVector& P)
			{ return FVector::DistSquared2D(P, Ingress->GetActorLocation()) < FMath::Square(1500.f); })) continue;
		FTransform Transform = Ingress->GetActorTransform();
		const int32 WaveSlot = SurvivalEnemies.Num() + ObjectiveProgress + 1;
		if (WaveSlot % 4 == 0)
		{
			Transform.AddToTranslation(FVector(0, 0, 180));
			FActorSpawnParameters Params;
			Params.Owner = this;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
			// Start each wave with the next size and vary consecutive drone slots within the wave.
			UClass* const DroneClasses[] = {ASmallShooterDrone::StaticClass(), AShooterDrone::StaticClass(), ALargeShooterDrone::StaticClass()};
			const int32 DroneIndexInWave = WaveSlot / 4 - 1;
			const int32 SizeIndex = (WavesSent - 1 + DroneIndexInWave) % UE_ARRAY_COUNT(DroneClasses);
			auto* Drone = GetWorld()->SpawnActor<AShooterDrone>(DroneClasses[SizeIndex], Transform, Params);
			if (!IsValid(Drone)) continue;
			Drone->OnDefeated.AddUObject(this, &ThisClass::SurvivalEnemyDefeated);
			SurvivalEnemies.Add(Drone);
			return;
		}
		auto* Enemy = GetWorld()->SpawnActorDeferred<ARevenantEnemy>(ARevenantEnemy::StaticClass(), Transform,
			this, nullptr, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
		if (!Enemy) continue;
		Enemy->Loadout = Ingress->Loadout;
		Enemy->bHuntPlayers = true;
		Enemy->FinishSpawning(Transform);
		if (!IsValid(Enemy)) continue;
		Enemy->OnDefeated.AddUObject(this, &ThisClass::SurvivalEnemyDefeated);
		SurvivalEnemies.Add(Enemy);
		return;
	}
}

void ATPActivityDirector::SurvivalEnemyDefeated(APawn* Enemy, AController* Killer)
{
	if (!SurvivalEnemies.RemoveSingleSwap(Enemy)) return;
	Credit(Killer, TEXT("EnemyKill"));
	if (++ObjectiveProgress == ObjectiveTarget)
	{
		ObjectiveText = FString::Printf(TEXT("Wave %d clear  /  Next wave incoming"), WavesSent);
		Deadline = GetWorld()->GetTimeSeconds() + 6;
		ObjectiveProgress = ObjectiveTarget = 0;
	}
	ForceNetUpdate();
}
