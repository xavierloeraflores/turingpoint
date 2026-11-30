#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "World/TPActivityDirector.h"
#include "World/TPEncounterEnemy.h"
#include "World/TPGrayboxLayout.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/NetTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPActivityNetworkTest, "TuringPoint.World.ActivityFlows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPActivityNetworkTest::RunTest(const FString& Parameters)
{
	UE::Net::FTestWorlds Worlds(TEXT("/Engine/Maps/Entry?listen?Game=/Script/Engine.GameModeBase"));
	auto* Server = Worlds.Server.GetWorld();
	if (!TestNotNull(TEXT("Server world"),Server)) return false;
	Server->SpawnActor<APlayerStart>(FVector(0,0,110),FRotator::ZeroRotator);
	auto* Director = Server->SpawnActor<ATPActivityDirector>();
	if (!TestNotNull(TEXT("Director"),Director)) return false;
	Director->InitializeActivity(TEXT("Hub"),1);
	if (!TestTrue(TEXT("First client connects"),Worlds.CreateAndConnectClient())) return false;
	Worlds.SetTickInSeconds(.2f);
	Worlds.TickAll(10);
	auto* PC = Worlds.GetServerPlayerControllerOfClient(0);
	if (!TestNotNull(TEXT("Server controller"),PC) || !TestNotNull(TEXT("Server pawn"),PC->GetPawn().Get())) return false;
	auto* Remote = Worlds.FindReplicatedObjectOnClient(Director);
	if (!TestNotNull(TEXT("Replicated director"),Remote)) return false;
	TestEqual(TEXT("Late join sees destination"),Remote->ActivityId,FName(TEXT("Hub")));
	FHitResult Ground;
	const FVector Above(-400,700,250);
	TestTrue(TEXT("Client has generated floor collision"),Remote->GetWorld()->LineTraceSingleByChannel(
		Ground,Above,Above-FVector(0,0,450),ECC_Visibility) && Ground.GetActor() == Remote);
	if (!TestNotNull(TEXT("Client movement base"),Ground.GetComponent())) return false;
	TestTrue(TEXT("Movement base has a stable network name"),Ground.GetComponent()->IsNameStableForNetworking());

	auto Move = [PC](FVector P) { PC->GetPawn()->SetActorLocation(P+FVector(-85,0,92),false,nullptr,ETeleportType::TeleportPhysics); };
	Move(Director->Layout->Transit(0));
	Director->Interact(PC->GetPawn());
	TestTrue(TEXT("Unlocked hub fast travel"),FVector::Dist2D(PC->GetPawn()->GetActorLocation(),Director->Layout->Transit(1)) < 250);

	const TArray<FName> Ids = ATPActivityDirector::GetActivityIds();
	TestEqual(TEXT("Nine activity choices"), Ids.Num(), 9);
	TestTrue(TEXT("Survival is available in Destinations"), Ids.Contains(TEXT("Survival")));
	bool bObservedEnemyAttack = false;
	bool bObservedCoreHit = false;
	for (FName Id : Ids)
	{
		const auto* Entry = ATPActivityDirector::Definition(Id);
		if (!Entry || Entry->Stages.IsEmpty()) continue;
		Director->InitializeActivity(Id,2);
		for (int32 Step = 0; Step < 180 && !Director->bActivityComplete; ++Step)
		{
			const auto& Stage = Entry->Stages[Director->StageIndex];
			Move(Director->ObjectiveLocation);
			Worlds.TickAll(6);
			if (Director->bActivityComplete) break;
			switch (Stage.Objective)
			{
			case ETPObjective::Relay:
			case ETPObjective::Extract:
			case ETPObjective::Sequence:
				Director->Interact(PC->GetPawn());
				break;
			case ETPObjective::Boss:
			case ETPObjective::Hold:
			case ETPObjective::Sweep:
			{
				TArray<AActor*> Targets;
				UGameplayStatics::GetAllActorsOfClass(Server,ATPEncounterEnemy::StaticClass(),Targets);
				if (Id == TEXT("Story") && !Targets.IsEmpty() && !bObservedEnemyAttack)
				{
					// A player in front of the squad must be acquired without first dealing damage.
					const FVector Observer = Targets[0]->GetActorLocation() + FVector(-250,0,0);
					PC->GetPawn()->SetActorLocation(Observer);
					for (int32 Tick = 0; Tick < 30 && !bObservedEnemyAttack; ++Tick)
					{
						Worlds.TickAll(1);
						for (AActor* Target : Targets)
							bObservedEnemyAttack |= CastChecked<ATPEncounterEnemy>(Target)->bWindingUp;
					}
				}
				for (auto* Actor : Targets)
				{
					auto* Enemy = CastChecked<ATPEncounterEnemy>(Actor);
					if (Enemy->IsActorBeingDestroyed()) continue;
					if (!bObservedCoreHit)
					{
						FHitResult Hit;
						const FVector CoreHeight = Enemy->GetActorLocation()+FVector(0,0,70);
						if (Server->LineTraceSingleByChannel(Hit,CoreHeight-FVector(120,0,0),CoreHeight,ECC_Visibility)
							&& Hit.GetActor() == Enemy)
						{
							const float Applied = UGameplayStatics::ApplyPointDamage(Enemy,1,FVector::ForwardVector,Hit,PC,PC->GetPawn(),nullptr);
							bObservedCoreHit = Applied > 1;
						}
					}
					if (Enemy->bShielded)
					{
						const float Before = Enemy->Health;
						UGameplayStatics::ApplyDamage(Enemy,5000,PC,PC->GetPawn(),nullptr);
						TestEqual(TEXT("Shield gates burst damage"),Enemy->Health,Before);
						Director->Interact(PC->GetPawn());
					}
					else UGameplayStatics::ApplyDamage(Enemy,5000,PC,PC->GetPawn(),nullptr);
				}
				break;
			}
			default: break;
			}
		}
		if (!TestTrue(FString::Printf(TEXT("%s completes through public gameplay at %s"),*Id.ToString(),*Director->ObjectiveText),Director->bActivityComplete)) return false;
		Worlds.TickAll(4);
		TestTrue(TEXT("Completion reaches the remote client"),Remote->bActivityComplete);
	}
	TestTrue(TEXT("Enemy perceives the player and winds up an attack"),bObservedEnemyAttack);
	TestTrue(TEXT("Traced weak point amplifies point damage"),bObservedCoreHit);

	if (!TestTrue(TEXT("Second client connects"),Worlds.CreateAndConnectClient())) return false;
	Worlds.TickAll(6);
	auto* Other = Worlds.GetServerPlayerControllerOfClient(1);
	if (!TestNotNull(TEXT("Opposing controller"),Other) || !TestNotNull(TEXT("Opposing pawn"),Other->GetPawn().Get())) return false;
	Director->InitializeActivity(TEXT("Raid"),2);
	Move(Director->ObjectiveLocation);
	Director->Interact(PC->GetPawn());
	TestEqual(TEXT("Raid opens the plate encounter"),Director->StageIndex,1);
	Move(Director->Layout->Plate(0,0));
	Other->GetPawn()->SetActorLocation(Director->Layout->Origin()+FVector(0,0,108));
	Worlds.TickAll(12);
	TestEqual(TEXT("Two players require two occupied plates"),Director->ObjectiveProgress,0);
	Other->GetPawn()->SetActorLocation(Director->Layout->Plate(0,1)+FVector(-85,0,92));
	Worlds.TickAll(12);
	TestTrue(TEXT("Cooperative synchronization advances"),Director->ObjectiveProgress > 0);
	Other->GetPawn()->SetActorLocation(Director->Layout->Origin()+FVector(0,0,108));
	Worlds.TickAll(10);
	TestEqual(TEXT("Abandoning a required plate breaks synchronization"),Director->ObjectiveProgress,0);
	Director->InitializeActivity(TEXT("TeamPvP"),1);
	Worlds.TickAll(8);
	const int32 Team = Director->GetPlayerTeam(PC);
	const auto* RemoteOpponent = Worlds.FindReplicatedObjectOnClient(Other->PlayerState.Get(),0);
	if (!TestNotNull(TEXT("Remote opposing player state"),RemoteOpponent)) return false;
	TestEqual(TEXT("Remote radar can identify opposing team"),Remote->GetTeamForPlayerState(RemoteOpponent),1-Team);
	TestTrue(TEXT("Opposing teams can deal damage"),Director->CanDamagePlayer(PC,Other));
	TestFalse(TEXT("Friendly damage is filtered"),Director->CanDamagePlayer(PC,PC));
	Move(Director->ObjectiveLocation);
	Other->GetPawn()->SetActorLocation(Director->ObjectiveLocation+FVector(80,0,92));
	Worlds.TickAll(12);
	TestEqual(TEXT("Contested ring awards no points"),Director->TeamScores[Team],0);
	Director->ReportPlayerDefeat(PC,Other->GetPawn());
	Director->ReportPlayerDefeat(PC,Other->GetPawn());
	TestEqual(TEXT("Single defeat credited once"),Director->TeamScores[Team],1);
	Worlds.TickAll(200);
	TestTrue(TEXT("Holding a point ends the round"),Director->bActivityComplete);
	TestEqual(TEXT("Final control scores replicate"),Remote->TeamScores[Team],Director->TeamScores[Team]);
	return true;
}
#endif
