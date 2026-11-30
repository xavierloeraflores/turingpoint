#pragma once

#include "Progression/TPProgressionCatalog.h"

/** The component applies these rules to a candidate profile and commits it before replication. */
namespace TPProgression
{
	int32 Counter(const TArray<FTPProfileCounter>& Counters, FName Id);
	bool CreateProfile(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog);
	bool ApplyEvent(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName EventId, int32 Amount);
	bool RewardActivity(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName ActivityId, int32 Difficulty);
	bool Manage(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, ETPProfileAction Action, FName Id, FGuid Item);
	FTPPublicEquipment BuildEquipment(const FTPPlayerProfile& Profile);
}
