#include "World/TPActivityDirector.h"
#include "World/TPGrayboxLayout.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

int32 ATPActivityDirector::GetPlayerTeam(AController* Controller) const
{
	return GetTeamForPlayerState(Controller ? Controller->PlayerState.Get() : nullptr);
}

int32 ATPActivityDirector::GetTeamForPlayerState(const APlayerState* Player) const
{
	if (!Player) return INDEX_NONE;
	const auto* Found = Members.FindByPredicate([Player](const FTPControlMember& Member) { return Member.Player == Player; });
	return Found ? Found->Team : INDEX_NONE;
}

void ATPActivityDirector::EnsureTeam(AController* Player)
{
	if (!HasAuthority() || !Player || !Player->IsPlayerController() || !Player->PlayerState || GetPlayerTeam(Player) != INDEX_NONE) return;
	int32 Sizes[2] = {};
	for (const auto& M : Members) if (IsValid(M.Player) && M.Player->GetPlayerController()) ++Sizes[M.Team];
	auto& Member = Members.AddDefaulted_GetRef();
	Member.Player = Player->PlayerState;
	Member.Team = Sizes[0] <= Sizes[1] ? 0 : 1;
	ForceNetUpdate();
}

FTransform ATPActivityDirector::GetRespawnTransform(AController* Controller)
{
	const auto* Entry = Definition(ActivityId);
	const int32 Id = Controller && Controller->PlayerState ? Controller->PlayerState->GetPlayerId() : 0;
	const int32 Lane = FMath::Abs(Id % 5)-2;
	if (Entry && Entry->bTeamControl)
	{
		EnsureTeam(Controller);
		const bool bAmber = GetPlayerTeam(Controller) == 1;
		return FTransform(FRotator(0,bAmber ? 180 : 0,0),Layout->Origin()+FVector(bAmber ? 6200 : 0,Lane*125,108));
	}
	const bool bCheckpoint = CheckpointSector > 0 && Entry && Entry->Destination != ETPDestination::Exchange;
	const FVector Base = bCheckpoint ? Layout->Transit(CheckpointSector)+FVector(160,80,0) : Layout->Origin();
	return FTransform(FRotator::ZeroRotator,Base+FVector(0,Lane*85,108));
}

bool ATPActivityDirector::CanDamagePlayer(AController* Attacker, AController* Victim) const
{
	if (!Victim || !Victim->IsPlayerController()) return true;
	if (!Attacker || !Attacker->IsPlayerController()) return true;
	const auto* Entry = Definition(ActivityId);
	if (!Entry || !Entry->bTeamControl || !bRoundStarted || bActivityComplete) return false;
	const int32 A = GetPlayerTeam(Attacker), B = GetPlayerTeam(Victim);
	return A != INDEX_NONE && B != INDEX_NONE && A != B;
}

void ATPActivityDirector::ReportPlayerDefeat(AController* Killer, APawn* DefeatedPawn)
{
	if (!HasAuthority() || !DefeatedPawn || !DefeatedPawn->IsPlayerControlled() || Defeated.Contains(DefeatedPawn)) return;
	Defeated.Add(DefeatedPawn);
	if (!Killer || !Killer->IsPlayerController() || !CanDamagePlayer(Killer,DefeatedPawn->GetController())) return;
	RegisterParticipant(Killer);
	Credit(Killer,TEXT("PlayerDefeat"));
	ScoreTeam(GetPlayerTeam(Killer),1);
}

void ATPActivityDirector::ScoreTeam(int32 Team, int32 Points)
{
	if (!bRoundStarted || bActivityComplete || !TeamScores.IsValidIndex(Team)) return;
	TeamScores[Team] += Points;
	ObjectiveProgress = FMath::Max(TeamScores[0],TeamScores[1]);
	if (ObjectiveProgress >= ObjectiveTarget) Complete(Team);
	else ForceNetUpdate();
}

void ATPActivityDirector::TickControl()
{
	Members.RemoveAll([](const FTPControlMember& M) { return !IsValid(M.Player) || !M.Player->GetPlayerController(); });
	int32 TeamsPresent[2] = {};
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		EnsureTeam(PC);
		const int32 Team = GetPlayerTeam(PC);
		if (Team != INDEX_NONE) ++TeamsPresent[Team];
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const int32 Limit = FMath::Max(10,Definition(ActivityId)->RoundSeconds);
	if (TeamsPresent[0] == 0 || TeamsPresent[1] == 0)
	{
		// Pause if the only opponent disconnects. The empty instance cannot award points.
		if (bRoundStarted && Deadline > 0) Deadline += 1;
		ObjectiveText = TEXT("Control  /  Waiting for both teams at the switchyard");
		return;
	}
	if (!bRoundStarted)
	{
		bRoundStarted = true;
		Deadline = Now+Limit;
	}
	TArray<AController*> Occupants = NearPlayers(Layout->Sector(1),265);
	int32 Occupied[2] = {};
	for (auto* PC : Occupants)
	{
		const int32 Team = GetPlayerTeam(PC);
		if (Team != INDEX_NONE) { ++Occupied[Team]; RegisterParticipant(PC); }
	}
	const bool bContested = Occupied[0] > 0 && Occupied[1] > 0;
	const int32 Holding = bContested || (Occupied[0]+Occupied[1] == 0) ? INDEX_NONE : (Occupied[0] > 0 ? 0 : 1);
	if (Holding != INDEX_NONE)
	{
		for (auto* PC : Occupants) Credit(PC,TEXT("ControlPoint"));
		ScoreTeam(Holding,1);
	}
	if (bActivityComplete) return;
	if (Now >= Deadline && TeamScores[0] != TeamScores[1])
	{
		Complete(TeamScores[0] > TeamScores[1] ? 0 : 1);
		return;
	}
	const TCHAR* State = bContested ? TEXT("Contested") : Holding == 0 ? TEXT("Blue holding") :
		Holding == 1 ? TEXT("Amber holding") : TEXT("Neutral");
	ObjectiveText = FString::Printf(TEXT("%s  /  Occupy the central ring  /  %s  /  Blue %d - Amber %d"),
		Now >= Deadline ? TEXT("Overtime") : TEXT("Control"),State,TeamScores[0],TeamScores[1]);
}
