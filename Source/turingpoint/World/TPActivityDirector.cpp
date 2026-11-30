#include "World/TPActivityDirector.h"
#include "Guardian/TPGuardianCharacter.h"
#include "World/TPEncounterEnemy.h"
#include "World/TPGrayboxLayout.h"
#include "Enemies/RevenantEnemy.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

namespace
{
const FVector Standing(0,0,108);
int32 SequenceSlot(int32 Seed, int32 Step)
{
	// Each step differs from its predecessor so a single console cannot be spammed.
	static constexpr int32 Pattern[] = {0,2,1,2,0,1};
	return Pattern[(Seed+Step) % UE_ARRAY_COUNT(Pattern)];
}
FString SectorTitle(int32 Index) { return FString::Printf(TEXT("Sector %d"), Index + 1); }
}

ATPActivityDirector::ATPActivityDirector()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .12f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	Layout = CreateDefaultSubobject<UTPGrayboxLayout>(TEXT("Graybox"));
}

const FTPActivityDefinition* ATPActivityDirector::Definition(FName Id)
{
	return GetDefault<UTPActivityContent>()->FindActivity(Id);
}

TArray<FName> ATPActivityDirector::GetActivityIds()
{
	TArray<FName> Result;
	for (const auto& Entry : GetDefault<UTPActivityContent>()->Activities) Result.AddUnique(Entry.Id);
	return Result;
}

FString ATPActivityDirector::GetActivityDisplayName(FName Id)
{
	const auto* Entry = Definition(Id);
	return Entry ? Entry->DisplayName : FString();
}

int32 ATPActivityDirector::GetActivityCapacity(FName Id)
{
	const auto* Entry = Definition(Id);
	return Entry ? FMath::Max(1,Entry->Capacity) : 0;
}

const FTPEncounterStage* ATPActivityDirector::Stage() const
{
	const auto* Entry = Definition(ActivityId);
	return Entry && Entry->Stages.IsValidIndex(StageIndex) ? &Entry->Stages[StageIndex] : nullptr;
}

void ATPActivityDirector::OnRep_Activity()
{
	if (!ActivityId.IsNone() && (!BuiltDestination.IsSet() || BuiltDestination.GetValue() != Destination))
	{
		Layout->Build(Destination);
		BuiltDestination = Destination;
	}
}

void ATPActivityDirector::ClearEnemies()
{
	for (ATPEncounterEnemy* Enemy : Enemies) if (IsValid(Enemy)) Enemy->Destroy();
	Enemies.Reset();
	for (auto Enemy : SurvivalEnemies) if (Enemy.IsValid()) Enemy->Destroy();
	SurvivalEnemies.Reset();
}

void ATPActivityDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority()) ClearEnemies();
	Super::EndPlay(Reason);
}

void ATPActivityDirector::InitializeActivity(FName InActivityId, int32 InDifficulty)
{
	if (!HasAuthority()) return;
	const auto* Entry = Definition(InActivityId);
	if (!Entry) Entry = Definition(TEXT("Hub"));
	if (!Entry) return;

	ClearEnemies();
	ActivityId = Entry->Id;
	Destination = Entry->Destination;
	Difficulty = FMath::Clamp(InDifficulty,1,4);
	bActivityComplete = false;
	bRoundStarted = false;
	Members.Reset();
	Participants.Reset();
	Defeated.Reset();
	Visits.Reset();
	LastContact.Reset();
	SecondAccumulator = RestartTime = Deadline = 0;
	StageIndex = INDEX_NONE;
	CheckpointSector = ObjectiveProgress = ObjectiveTarget = 0;
	SpawnOrdinal = 0;
	TeamScores.Init(0,2);
	OnRep_Activity();
	if (Destination == ETPDestination::ArcticOutpost) PrepareSurvival();
	else if (!Entry->Stages.IsEmpty()) BeginStage(0);
	else if (Entry->bTeamControl)
	{
		ObjectiveTarget = FMath::Max(1,Entry->ScoreLimit);
		ObjectiveLocation = Layout->Sector(1);
		ObjectiveText = TEXT("Control  /  Waiting for both teams at the switchyard");
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (auto* PC = It->Get())
			{
				EnsureTeam(PC);
				if (APawn* Pawn = PC->GetPawn())
				{
					const FTransform Spawn = GetRespawnTransform(PC);
					Pawn->TeleportTo(Spawn.GetLocation(),Spawn.Rotator());
					PC->SetControlRotation(Spawn.Rotator());
				}
			}
		}
	}
	else
	{
		CheckpointSector = 2;
		ObjectiveLocation = Layout->Vendor();
		ObjectiveText = TEXT("Visit the quartermaster, read the archive or select a destination");
	}
	ForceNetUpdate();
}

bool ATPActivityDirector::IsLivePlayer(const APawn* Pawn) const
{
	return IsValid(Pawn) && Pawn->IsPlayerControlled() && !Pawn->IsActorBeingDestroyed() &&
		!Pawn->IsHidden() && !Defeated.Contains(const_cast<APawn*>(Pawn));
}

TArray<AController*> ATPActivityDirector::NearPlayers(FVector Center, float Radius) const
{
	TArray<AController*> Result;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const auto* PC = It->Get();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (IsLivePlayer(P) && FVector::DistSquared(P->GetActorLocation(),Center+Standing) <= FMath::Square(Radius))
			Result.Add(P->GetController());
	}
	return Result;
}

int32 ATPActivityDirector::ActivePlayers() const
{
	int32 Count = 0;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const auto* PC = It->Get(); PC && IsLivePlayer(PC->GetPawn())) ++Count;
	return FMath::Clamp(Count,1,FMath::Max(1, GetActivityCapacity(ActivityId)));
}

void ATPActivityDirector::RegisterParticipant(AController* Player)
{
	if (Player && Player->IsPlayerController() && Player->PlayerState)
		Participants.Add(Player->PlayerState.Get());
}

void ATPActivityDirector::Credit(AController* Player, FName Event, int32 Amount)
{
	if (Player && Player->IsPlayerController() && Amount > 0) OnPlayerEvent.Broadcast(Player,Event,Amount);
}

void ATPActivityDirector::BeginStage(int32 Index)
{
	ClearEnemies();
	StageIndex = Index;
	const auto* S = Stage();
	if (!S) { Complete(); return; }
	const int32 NextSector = FMath::Clamp(S->Sector,0,2);
	if (NextSector > CheckpointSector)
	{
		CheckpointSector = NextSector;
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* PC = It->Get(); PC && Participants.Contains(PC->PlayerState.Get())) Credit(PC,TEXT("Checkpoint"));
	}
	WavesSent = 0;
	ObjectiveProgress = 0;
	ObjectiveTarget = FMath::Clamp(S->Count,1,300);
	BossUnlockSlot = INDEX_NONE;
	SequenceSeed = FMath::RandRange(0,5);
	RequiredPlates = FMath::Clamp(ActivePlayers(),1,3);
	LastContact.Reset();
	const float Now = GetWorld()->GetTimeSeconds();
	NextWaveTime = Now;
	// Timed encounters start when someone arrives, including retries after a wipe.
	Deadline = 0;
	UpdateObjective();
}

void ATPActivityDirector::UpdateObjective()
{
	const auto* S = Stage();
	if (!S || bActivityComplete) return;
	const int32 I = FMath::Clamp(S->Sector,0,2);
	ObjectiveLocation = Layout->Plate(I,1);
	FString Detail;
	switch (S->Objective)
	{
	case ETPObjective::Relay:
	case ETPObjective::Extract: Detail = TEXT("Interact with B"); break;
	case ETPObjective::Sweep: Detail = FString::Printf(TEXT("Wave %d of %d"),FMath::Clamp(WavesSent,1,ObjectiveTarget),ObjectiveTarget); break;
	case ETPObjective::Hold: Detail = TEXT("Hold B while clear of enemies"); break;
	case ETPObjective::Sequence:
	{
		const int32 Slot = SequenceSlot(SequenceSeed,ObjectiveProgress);
		Detail = FString::Printf(TEXT("Interact with %c  (%d/%d)"),'A'+Slot,ObjectiveProgress+1,ObjectiveTarget);
		ObjectiveLocation = Layout->Plate(I,Slot);
		break;
	}
	case ETPObjective::Link:
		Detail = FString::Printf(TEXT("Occupy %s together"), RequiredPlates == 1 ? TEXT("A") : RequiredPlates == 2 ? TEXT("A + B") : TEXT("A + B + C"));
		ObjectiveLocation = Layout->Plate(I,0);
		break;
	case ETPObjective::Boss:
		Detail = TEXT("Hit the exposed core");
		if (BossUnlockSlot != INDEX_NONE)
		{
			Detail = S->bGuardShieldRelays && Enemies.Num() > 1
				? TEXT("Shield up  /  Clear the relay guards")
				: FString::Printf(TEXT("Shield up  /  Override relay %c"),'A'+BossUnlockSlot);
			ObjectiveLocation = Layout->Plate(I,BossUnlockSlot);
		}
		break;
	}
	ObjectiveText = FString::Printf(TEXT("%s  /  %s  /  %s"), *SectorTitle(I), *S->Instruction, *Detail);
	ForceNetUpdate();
}

void ATPActivityDirector::AdvanceStage()
{
	const auto* S = Stage();
	if (!S || bActivityComplete) return;
	for (AController* PC : NearPlayers(Layout->Sector(S->Sector),1650))
	{
		RegisterParticipant(PC);
		Credit(PC,TEXT("Objective"));
	}
	if (StageIndex+1 >= Definition(ActivityId)->Stages.Num()) Complete();
	else BeginStage(StageIndex+1);
}

void ATPActivityDirector::Complete(int32 WinningTeam)
{
	if (bActivityComplete) return;
	bActivityComplete = true;
	Deadline = 0;
	ObjectiveProgress = ObjectiveTarget;
	ClearEnemies();
	const auto* Entry = Definition(ActivityId);
	ObjectiveText = WinningTeam == INDEX_NONE
		? GetActivityDisplayName(ActivityId) + TEXT(" complete")
		: FString::Printf(TEXT("%s wins  /  Blue %d - Amber %d"), WinningTeam == 0 ? TEXT("Blue") : TEXT("Amber"), TeamScores[0],TeamScores[1]);
	if (Entry && Entry->bRepeatable)
	{
		RestartTime = GetWorld()->GetTimeSeconds()+20;
		ObjectiveText += TEXT("  /  New operation in 20s");
	}
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		if (!PC || !Participants.Contains(PC->PlayerState.Get())) continue;
		if (WinningTeam != INDEX_NONE && GetPlayerTeam(PC) != WinningTeam) continue;
		Credit(PC,TEXT("ActivityComplete"));
		OnActivityReward.Broadcast(PC,ActivityId,Difficulty);
	}
	ForceNetUpdate();
}

void ATPActivityDirector::SpawnSquad(bool bBoss)
{
	const auto* S = Stage();
	if (!S) return;
	const int32 Players = ActivePlayers();
	const int32 Count = bBoss ? 1 : FMath::Clamp(S->SquadSize+(Players-1)/2+(Difficulty-1)/2,1,9);
	for (int32 N = 0; N < Count; ++N)
	{
		const auto CombatRole = bBoss ? ETPEnemyRole::Overseer : S->Composition.IsEmpty() ? ETPEnemyRole::Rifle :
			S->Composition[SpawnOrdinal % S->Composition.Num()];
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const FVector Start = Layout->EnemyStart(S->Sector,(SpawnOrdinal++)%10);
		if (auto* Enemy = GetWorld()->SpawnActor<ATPEncounterEnemy>(ATPEncounterEnemy::StaticClass(), Start, FRotator(0,180,0),Params))
		{
			Enemies.Add(Enemy);
			Enemy->Configure(this,CombatRole,Difficulty,Players,SpawnOrdinal,bBoss);
		}
	}
}

void ATPActivityDirector::EnemyHit(AController* Source)
{
	if (HasAuthority() && !bActivityComplete) RegisterParticipant(Source);
}

void ATPActivityDirector::EnemyDied(ATPEncounterEnemy* Enemy, AController* Source)
{
	if (!HasAuthority() || bActivityComplete || !Enemies.RemoveSingleSwap(Enemy)) return;
	RegisterParticipant(Source);
	Credit(Source,TEXT("EnemyKill"));
	if (Enemy->bIsBoss)
	{
		Credit(Source,TEXT("BossKill"));
		AdvanceStage();
	}
	else if (const auto* S = Stage(); S && S->Objective == ETPObjective::Sweep && Enemies.IsEmpty())
	{
		ObjectiveProgress = WavesSent;
		if (ObjectiveProgress >= ObjectiveTarget) AdvanceStage();
		else { NextWaveTime = GetWorld()->GetTimeSeconds()+2; UpdateObjective(); }
	}
	else if (BossUnlockSlot != INDEX_NONE && Enemies.Num() == 1)
	{
		UpdateObjective();
	}
}

void ATPActivityDirector::BossPhaseChanged(ATPEncounterEnemy* Enemy, int32 Phase)
{
	if (!HasAuthority() || !Enemies.Contains(Enemy) || !Stage()) return;
	const auto& Relays = Stage()->ShieldRelays;
	BossUnlockSlot = Relays.IsEmpty() ? 1 : FMath::Clamp(Relays[(Phase-1)%Relays.Num()],0,2);
	SpawnSquad();
	UpdateObjective();
}

void ATPActivityDirector::ShareContact(APawn* Target)
{
	if (IsLivePlayer(Target)) { LastContact = Target; LastContactTime = GetWorld()->GetTimeSeconds(); }
}

APawn* ATPActivityDirector::SquadContact(FVector ObserverLocation) const
{
	auto* P = LastContact.Get();
	return IsLivePlayer(P) && GetWorld()->GetTimeSeconds()-LastContactTime < 3 &&
		FVector::DistSquared2D(P->GetActorLocation(),ObserverLocation) < FMath::Square(2600.f) ? P : nullptr;
}

void ATPActivityDirector::MoveToPad(APawn* Pawn, int32 I)
{
	const FVector Arrival = Layout->Transit(I)+FVector(155,0,108);
	if (Pawn->TeleportTo(Arrival,FRotator::ZeroRotator)) Pawn->GetController()->SetControlRotation(FRotator::ZeroRotator);
}

FName ATPActivityDirector::InteractionTarget(APawn* Pawn, int32& Slot) const
{
	Slot = INDEX_NONE;
	const auto* Entry = Definition(ActivityId);
	if (!Entry || Entry->bTeamControl || Destination == ETPDestination::ArcticOutpost ||
		!IsLivePlayer(Pawn) || !Pawn->GetPlayerState()) return NAME_None;
	const auto* Visit = Visits.Find(Pawn->GetPlayerState());
	const float Now = GetWorld()->GetTimeSeconds();
	if (Visit && Now < Visit->NextUse) return NAME_None;
	auto InReach = [this,Pawn](FVector P)
	{
		const FVector End = P+FVector(0,0,135);
		if (FVector::DistSquared(Pawn->GetActorLocation(),End) > FMath::Square(205.f)) return false;
		return !GetWorld()->LineTraceTestByObjectType(Pawn->GetPawnViewLocation(),End,FCollisionObjectQueryParams(ECC_WorldStatic));
	};
	if ((!Visit || !Visit->bReadLog) && InReach(Layout->ArchiveLog())) return TEXT("ReadArchiveLog");
	if (Entry->Destination == ETPDestination::Exchange && InReach(Layout->Vendor())) return TEXT("VisitQuartermaster");
	for (int32 I = 0; I < 3; ++I)
	{
		Slot = I;
		if ((!Visit || Now >= Visit->NextResource[I]) && InReach(Layout->Cache(I))) return TEXT("GatherSalvage");
		if (I <= CheckpointSector && CheckpointSector > 0 && InReach(Layout->Transit(I))) return TEXT("UseTransitPad");
	}
	const auto* S = Stage();
	if (!S || bActivityComplete) return NAME_None;
	for (Slot = 0; Slot < 3; ++Slot)
	{
		if (!InReach(Layout->Plate(S->Sector,Slot))) continue;
		switch (S->Objective)
		{
		case ETPObjective::Relay: if (Slot == 1) return TEXT("ActivateRelay"); break;
		case ETPObjective::Extract: if (Slot == 1) return TEXT("Extract"); break;
		case ETPObjective::Sequence: return TEXT("ActivatePlate");
		case ETPObjective::Boss:
			if (BossUnlockSlot == Slot && (!S->bGuardShieldRelays || Enemies.Num() <= 1)) return TEXT("DisarmShield");
			break;
		default: break;
		}
	}
	return NAME_None;
}

void ATPActivityDirector::Interact(APawn* Pawn)
{
	if (!HasAuthority()) return;
	int32 Slot;
	const FName Target = InteractionTarget(Pawn, Slot);
	if (Target.IsNone()) return;
	auto* PC = Pawn->GetController();
	auto& Visit = Visits.FindOrAdd(Pawn->GetPlayerState());
	const float Now = GetWorld()->GetTimeSeconds();
	Visit.NextUse = Now + .35f;
	if (auto* Guardian = Cast<ATPGuardianCharacter>(Pawn)) Guardian->PlayInteraction();
	if (Target == TEXT("ReadArchiveLog"))
	{
		Visit.bReadLog = true;
		Credit(PC,TEXT("Lore"));
	}
	else if (Target == TEXT("VisitQuartermaster")) Credit(PC,TEXT("Vendor"));
	else if (Target == TEXT("GatherSalvage"))
	{
		Visit.NextResource[Slot] = Now + FMath::Max(1,GetDefault<UTPActivityContent>()->ResourceCooldownSeconds);
		Credit(PC,TEXT("ResourceGathered"));
	}
	else if (Target == TEXT("UseTransitPad")) MoveToPad(Pawn,(Slot+1)%(CheckpointSector+1));
	else if (Target == TEXT("ActivatePlate"))
	{
		if (Slot != SequenceSlot(SequenceSeed,ObjectiveProgress))
		{
			ObjectiveProgress = 0;
			UpdateObjective();
			return;
		}
		RegisterParticipant(PC);
		if (++ObjectiveProgress >= ObjectiveTarget) AdvanceStage(); else UpdateObjective();
	}
	else if (Target == TEXT("DisarmShield"))
	{
		RegisterParticipant(PC);
		for (ATPEncounterEnemy* E : Enemies) if (IsValid(E) && E->bIsBoss) E->DisarmShield();
		BossUnlockSlot = INDEX_NONE;
		Credit(PC,TEXT("RelayActivated"));
		UpdateObjective();
	}
	else
	{
		RegisterParticipant(PC);
		if (Target == TEXT("ActivateRelay")) Credit(PC,TEXT("RelayActivated"));
		AdvanceStage();
	}
}

void ATPActivityDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ActivityId.IsNone()) return;
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (const auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
		{
			FVector Eye; FRotator Rot;
			PC->GetPlayerViewPoint(Eye,Rot);
			Layout->FaceLabels(Eye);
		}
	}
	if (!HasAuthority()) return;
	SecondAccumulator += DeltaSeconds;
	if (SecondAccumulator >= 1)
	{
		SecondAccumulator = FMath::Fmod(SecondAccumulator,1.f);
		SimulateSecond();
	}
}

void ATPActivityDirector::SimulateSecond()
{
	const auto* Entry = Definition(ActivityId);
	if (!Entry) return;
	const float Now = GetWorld()->GetTimeSeconds();
	// Drop references to disconnected players and destroyed pawns in long-running public instances.
	for (auto It = Visits.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = Participants.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
	for (auto It = Defeated.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const auto* PC = It->Get(); PC && IsLivePlayer(PC->GetPawn()) && PC->GetPawn()->GetActorLocation().Z < Layout->Origin().Z-350)
		{
			APawn* P = PC->GetPawn();
			const FTransform Safe = GetRespawnTransform(P->GetController());
			P->TeleportTo(Safe.GetLocation(),Safe.Rotator());
		}
	}
	if (bActivityComplete)
	{
		if (Entry->bRepeatable && RestartTime > 0 && Now >= RestartTime)
		{
			bActivityComplete = false;
			RestartTime = 0;
			CheckpointSector = 0;
			Participants.Reset();
			BeginStage(0);
		}
		return;
	}
	if (Entry->bTeamControl) { TickControl(); return; }
	if (Destination == ETPDestination::ArcticOutpost) { TickSurvival(Now); return; }
	const auto* S = Stage();
	if (!S) return;
	for (int32 I = 0; I < 3; ++I)
		for (auto* PC : NearPlayers(Layout->Hazard(I),140))
			UGameplayStatics::ApplyDamage(PC->GetPawn(),7.f+Difficulty*2,nullptr,this,nullptr);

	const TArray<AController*> Nearby = NearPlayers(Layout->Sector(S->Sector),1800);
	if (Deadline > 0 && Now >= Deadline)
	{
		BeginStage(StageIndex);
		ObjectiveText = TEXT("Checkpoint retry  /  ")+ObjectiveText;
		return;
	}
	if (Nearby.IsEmpty())
	{
		if (S->Objective == ETPObjective::Link) ObjectiveProgress = 0;
		return;
	}
	if (S->TimeLimit > 0 && Deadline == 0) Deadline = Now+S->TimeLimit;
	switch (S->Objective)
	{
	case ETPObjective::Sweep:
		if (Enemies.IsEmpty() && Now >= NextWaveTime)
		{
			SpawnSquad();
			if (!Enemies.IsEmpty()) ++WavesSent;
			UpdateObjective();
		}
		break;
	case ETPObjective::Boss:
		if (Enemies.IsEmpty()) SpawnSquad(true);
		break;
	case ETPObjective::Hold:
	case ETPObjective::Link:
	{
		if (S->Objective == ETPObjective::Hold && Now >= NextWaveTime && Enemies.Num() < 3)
		{
			SpawnSquad();
			NextWaveTime = Now+12;
		}
		const bool bLink = S->Objective == ETPObjective::Link;
		const int32 Need = bLink ? FMath::Clamp(ActivePlayers(),1,3) : 1;
		if (bLink && RequiredPlates != Need) { RequiredPlates = Need; UpdateObjective(); }
		bool bOccupied = true;
		for (int32 N = 0; N < Need; ++N)
		{
			const auto Players = NearPlayers(Layout->Plate(S->Sector,bLink ? N : 1),bLink ? 155 : 255);
			for (auto* PC : Players) RegisterParticipant(PC);
			if (Players.IsEmpty()) bOccupied = false;
		}
		if (!bLink)
		{
			for (ATPEncounterEnemy* E : Enemies)
				if (IsValid(E) && FVector::DistSquared2D(E->GetActorLocation(),Layout->Sector(S->Sector)) < FMath::Square(215.f))
					bOccupied = false;
		}
		if (bOccupied) ++ObjectiveProgress;
		else if (bLink) ObjectiveProgress = 0;
		if (ObjectiveProgress >= ObjectiveTarget) AdvanceStage();
		break;
	}
	default: break;
	}
}

void ATPActivityDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPActivityDirector,ActivityId);
	DOREPLIFETIME(ATPActivityDirector,Destination);
	DOREPLIFETIME(ATPActivityDirector,bRoundStarted);
	DOREPLIFETIME(ATPActivityDirector,Difficulty);
	DOREPLIFETIME(ATPActivityDirector,ObjectiveText);
	DOREPLIFETIME(ATPActivityDirector,ObjectiveProgress);
	DOREPLIFETIME(ATPActivityDirector,ObjectiveTarget);
	DOREPLIFETIME(ATPActivityDirector,ObjectiveLocation);
	DOREPLIFETIME(ATPActivityDirector,StageIndex);
	DOREPLIFETIME(ATPActivityDirector,CheckpointSector);
	DOREPLIFETIME(ATPActivityDirector,bActivityComplete);
	DOREPLIFETIME(ATPActivityDirector,TeamScores);
	DOREPLIFETIME(ATPActivityDirector,Deadline);
	DOREPLIFETIME(ATPActivityDirector,Members);
}
