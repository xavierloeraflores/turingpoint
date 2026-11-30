#include "World/TPActivityContent.h"

namespace
{
using O = ETPObjective;
using R = ETPEnemyRole;
using D = ETPDestination;

FTPEncounterStage Stage(O Objective, int32 Sector, const TCHAR* Instruction, int32 Count = 1, int32 Squad = 3,
	int32 TimeLimit = 0, TArray<R> Composition = {R::Rifle, R::Flank, R::Rush})
{
	FTPEncounterStage Result;
	Result.Objective = Objective;
	Result.Sector = Sector;
	Result.Instruction = Instruction;
	Result.Count = Count;
	Result.SquadSize = Squad;
	Result.TimeLimit = TimeLimit;
	Result.Composition = MoveTemp(Composition);
	return Result;
}
}

UTPActivityContent::UTPActivityContent()
{
	auto Activity = [this](FName Id, const TCHAR* Title, D Theme, int32 Capacity, TArray<FTPEncounterStage> Stages) -> FTPActivityDefinition&
	{
		auto& Entry = Activities.AddDefaulted_GetRef();
		Entry.Id = Id;
		Entry.DisplayName = Title;
		Entry.Destination = Theme;
		Entry.Capacity = Capacity;
		Entry.Stages = MoveTemp(Stages);
		return Entry;
	};

	Activity(TEXT("Hub"), TEXT("Transit Exchange"), D::Exchange, 16, {});
	Activity(TEXT("Story"), TEXT("Last Dispatch"), D::City, 3, {
		Stage(O::Relay, 0, TEXT("Recover the final 2050 dispatch at the street relay")),
		Stage(O::Sweep, 1, TEXT("Clear the evacuation corridor"), 2, 2),
		Stage(O::Extract, 2, TEXT("Transmit the survivor manifest at the uplink"))});
	Activity(TEXT("Patrol"), TEXT("Floodplain Survey"), D::Floodplain, 6, {
		Stage(O::Relay, 0, TEXT("Start a survey at the drainage relay")),
		Stage(O::Sequence, 1, TEXT("Sample the flood gauges in the indicated order"), 3),
		Stage(O::Sweep, 2, TEXT("Clear the pump station for the survey crew"), 1, 3)}).bRepeatable = true;
	auto& Grid = Activity(TEXT("PublicEvent"), TEXT("Grid Restart"), D::Substation, 6, {
		Stage(O::Relay, 0, TEXT("Start the public grid restart at the breaker")),
		Stage(O::Hold, 1, TEXT("Occupy the busbar ring while the grid recharges"), 25, 3, 120),
		Stage(O::Boss, 2, TEXT("Break the grid warden's failsafes"), 1, 2)});
	Grid.bRepeatable = true;
	Grid.Faction = TEXT("Continuity");
	Grid.Stages.Last().ShieldRelays = {1, 0};
	Activity(TEXT("Strike"), TEXT("Cut the Feed"), D::Foundry, 3, {
		Stage(O::Relay, 0, TEXT("Override the foundry intake")),
		Stage(O::Sweep, 0, TEXT("Break the intake guard"), 2),
		Stage(O::Hold, 1, TEXT("Hold the feed cutoff ring"), 18, 3, 120),
		Stage(O::Boss, 2, TEXT("Disable the line superintendent"), 1, 2)});
	Activity(TEXT("Dungeon"), TEXT("Cold Archive"), D::Archive, 3, {
		Stage(O::Sequence, 0, TEXT("Restore the archive address bus"), 4),
		Stage(O::Sweep, 1, TEXT("Purge the cold aisles"), 2, 3, 0, {R::Heavy, R::Rush, R::Flank}),
		Stage(O::Link, 1, TEXT("Synchronize the cooling plates"), 6),
		Stage(O::Boss, 2, TEXT("Defeat the archive custodian"), 1, 2),
		Stage(O::Extract, 2, TEXT("Recover the decrypted archive at the uplink"))}).Faction = TEXT("Continuity");
	auto& Vault = Activity(TEXT("Raid"), TEXT("Continuity Vault"), D::Vault, 6, {
		Stage(O::Relay, 0, TEXT("Wake the continuity vault")),
		Stage(O::Link, 0, TEXT("Synchronize the entry plates"), 8, 3, 120),
		Stage(O::Sweep, 1, TEXT("Repel the recovery teams"), 3, 4, 0, {R::Flank, R::Heavy, R::Rush, R::Rifle}),
		Stage(O::Sequence, 1, TEXT("Route the vault interlocks"), 5, 3, 100),
		Stage(O::Link, 2, TEXT("Synchronize the quorum plates"), 8, 3, 120),
		Stage(O::Boss, 2, TEXT("Decommission the continuity marshal"), 1, 3),
		Stage(O::Extract, 2, TEXT("Authorize release at the uplink"))});
	Vault.Faction = TEXT("Continuity");
	for (auto& Encounter : Vault.Stages)
	{
		if (Encounter.Objective == O::Boss) Encounter.bGuardShieldRelays = true;
	}
	Activity(TEXT("TeamPvP"), TEXT("Switchyard Control"), D::Switchyard, 8, {}).bTeamControl = true;
	Activity(TEXT("Survival"), TEXT("Boreal Outpost"), D::ArcticOutpost, 3, {}).MapPackage = TEXT("/Game/Operations/ArcticOutpost");

	auto Enemy = [this](R Role, const TCHAR* Name, float Health, float Speed, float Damage,
		float Range, float Interval, float Windup)
	{
		auto& E = Enemies.AddDefaulted_GetRef();
		E.Role = Role;
		E.Name = Name;
		E.Health = Health;
		E.Speed = Speed;
		E.Damage = Damage;
		E.Range = Range;
		E.AttackInterval = Interval;
		E.Windup = Windup;
	};
	Enemy(R::Rifle, TEXT("Line guard"), 85, 310, 9, 1550, 2.5f, .55f);
	Enemy(R::Flank, TEXT("Interceptor"), 62, 460, 7, 1050, 1.8f, .40f);
	Enemy(R::Rush, TEXT("Breach unit"), 75, 470, 15, 215, 1.8f, .43f);
	Enemy(R::Heavy, TEXT("Bastion"), 150, 210, 18, 1900, 3.6f, .95f);
	Enemy(R::Overseer, TEXT("Overseer"), 620, 245, 21, 2050, 2.5f, .85f);
}

const FTPActivityDefinition* UTPActivityContent::FindActivity(FName Id) const
{
	return Activities.FindByPredicate([Id](const FTPActivityDefinition& A) { return A.Id == Id; });
}

const FTPEnemyProfile& UTPActivityContent::GetEnemy(ETPEnemyRole Role) const
{
	if (const auto* E = Enemies.FindByPredicate([Role](const FTPEnemyProfile& P) { return P.Role == Role; }))
	{
		return *E;
	}
	static const FTPEnemyProfile Default;
	return Default;
}
