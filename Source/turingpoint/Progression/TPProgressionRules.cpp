#include "Progression/TPProgressionRules.h"

namespace TPProgression
{
	template <typename T>
	static T* FindId(TArray<T>& Values, FName Id)
	{
		return Values.FindByPredicate([Id](const T& Entry) { return Entry.Id == Id; });
	}

	template <typename T>
	static const T* FindId(const TArray<T>& Values, FName Id)
	{
		return Values.FindByPredicate([Id](const T& Entry) { return Entry.Id == Id; });
	}

	static int32 AddBounded(int32 Value, int64 Delta)
	{
		return static_cast<int32>(FMath::Clamp<int64>(Value + Delta, 0, MAX_int32));
	}

	int32 Counter(const TArray<FTPProfileCounter>& Counters, FName Id)
	{
		const FTPProfileCounter* Entry = FindId(Counters, Id);
		return Entry ? Entry->Value : 0;
	}

	static void Adjust(TArray<FTPProfileCounter>& Counters, FName Id, int64 Delta)
	{
		if (Id.IsNone() || Delta == 0) return;
		FTPProfileCounter* Entry = FindId(Counters, Id);
		if (!Entry)
		{
			Entry = &Counters.AddDefaulted_GetRef();
			Entry->Id = Id;
		}
		Entry->Value = AddBounded(Entry->Value, Delta);
	}

	static int32 StoredCount(const FTPPlayerProfile& Profile)
	{
		int32 Num = 0;
		for (const FTPGearItem& Item : Profile.Gear) Num += Item.bStored ? 1 : 0;
		return Num;
	}

	static bool HasSpace(const FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, bool bStorage)
	{
		const int32 Stored = StoredCount(Profile);
		return bStorage ? Stored < Catalog.StorageCapacity : Profile.Gear.Num() - Stored < Catalog.InventoryCapacity;
	}

	static FTPGearItem RollGear(FName Id, const FTPGearDefinition& Def, ETPRarity Rarity, int32 Level, int32 Difficulty)
	{
		FTPGearItem Item;
		Item.InstanceId = FGuid::NewGuid();
		Item.DefinitionId = Id;
		Item.Slot = Def.Slot;
		Item.Rarity = Rarity;
		const int32 Tier = static_cast<int32>(Rarity);
		Item.Power = Level * 5 + Difficulty * 2 + Tier + FMath::RandRange(0, 3);
		Item.StatRoll = FMath::RandRange(1 + Tier, 5 + Tier * 2);
		TArray<FName> Pool = Def.PerkPool;
		const int32 PerkCount = Tier >= 3 ? 2 : Tier >= 1 ? 1 : 0;
		while (!Pool.IsEmpty() && Item.Perks.Num() < PerkCount)
		{
			const FName Perk = Pool[FMath::RandHelper(Pool.Num())];
			if (!Perk.IsNone()) Item.Perks.Add(Perk);
			Pool.Remove(Perk);
		}
		return Item;
	}

	static void AwardDrop(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, const FTPLootTable& Table, int32 Difficulty)
	{
		// Reservoir selection by weight avoids expanding large integer weights into an array.
		double TotalWeight = 0;
		const FTPLootEntry* Selected = nullptr;
		for (const FTPLootEntry& Entry : Table.Entries)
		{
			if (Entry.Weight <= 0 || Entry.MinDifficulty > Difficulty || !Catalog.Gear.Contains(Entry.GearId)) continue;
			TotalWeight += Entry.Weight;
			if (FMath::FRand() * TotalWeight < Entry.Weight) Selected = &Entry;
		}
		if (!Selected) return;
		const int32 MinTier = FMath::Max(static_cast<int32>(Selected->MinimumRarity), (Difficulty - 1) / 2);
		int32 Tier = MinTier;
		TotalWeight = 0;
		for (int32 Index = MinTier; Index <= static_cast<int32>(ETPRarity::Exotic); ++Index)
		{
			if (!Catalog.RarityWeights.IsValidIndex(Index) || Catalog.RarityWeights[Index] <= 0) continue;
			const int32 Weight = Catalog.RarityWeights[Index];
			TotalWeight += Weight;
			if (FMath::FRand() * TotalWeight < Weight) Tier = Index;
		}
		FTPGearItem Item = RollGear(Selected->GearId, Catalog.Gear.FindChecked(Selected->GearId),
			static_cast<ETPRarity>(Tier), Catalog.LevelForExperience(Profile.Experience), Difficulty);
		if (!HasSpace(Profile, Catalog, false))
		{
			if (!HasSpace(Profile, Catalog, true))
			{
				Adjust(Profile.Currencies, TEXT("Scrap"), 3 + Tier * 2);
				return;
			}
			Item.bStored = true;
		}
		Profile.Gear.Add(MoveTemp(Item));
	}

	static void Reward(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog,
		const FTPRewardDefinition& Definition, int32 Scale, int32 Difficulty)
	{
		const int64 XP = static_cast<int64>(FMath::Max(Definition.Experience, 0)) * Scale;
		Profile.Experience = AddBounded(Profile.Experience, XP);
		Adjust(Profile.ClassExperience, Profile.ClassId, XP);
		for (const auto& Pair : Definition.Currencies)
		{
			if (Pair.Value > 0) Adjust(Profile.Currencies, Pair.Key, static_cast<int64>(Pair.Value) * Scale);
		}
		if (const FTPLootTable* Table = Catalog.LootTables.Find(Definition.LootTable))
		{
			if (Definition.DropChance >= 1.0f || FMath::FRand() < Definition.DropChance)
				AwardDrop(Profile, Catalog, *Table, Difficulty);
		}
	}

	static bool AcceptQuest(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Id)
	{
		const FTPQuestDefinition* Def = Catalog.Quests.Find(Id);
		if (!Def || !Def->Steps.Contains(Def->FirstStep) || Catalog.LevelForExperience(Profile.Experience) < Def->MinimumLevel) return false;
		for (FName Required : Def->Prerequisites)
		{
			const FTPQuestProgress* Prior = FindId(Profile.Quests, Required);
			if (!Prior || Prior->Completions <= 0) return false;
		}
		FTPQuestProgress* Progress = FindId(Profile.Quests, Id);
		if (Progress)
		{
			if (!Progress->Step.IsNone() || (!Def->bRepeatable && Progress->Completions > 0)) return false;
		}
		else
		{
			Progress = &Profile.Quests.AddDefaulted_GetRef();
			Progress->Id = Id;
		}
		Progress->Step = Def->FirstStep;
		Progress->Count = 0;
		return true;
	}

	static bool ProgressObjectives(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Event, int32 Amount,
		FName OnlyQuest = NAME_None)
	{
		bool bChanged = false;
		TArray<FName> Chains;
		for (FTPQuestProgress& Quest : Profile.Quests)
		{
			if (!OnlyQuest.IsNone() && Quest.Id != OnlyQuest) continue;
			const FTPQuestDefinition* Def = Catalog.Quests.Find(Quest.Id);
			const FTPQuestStep* Step = Def ? Def->Steps.Find(Quest.Step) : nullptr;
			const FName* Next = Step ? Step->Routes.Find(Event) : nullptr;
			if (!Next || (!Next->IsNone() && !Def->Steps.Contains(*Next))) continue;
			bChanged = true;
			Quest.Count = AddBounded(Quest.Count, Amount);
			if (Quest.Count < Step->Target) continue;
			Quest.Step = *Next;
			Quest.Count = 0;
			if (Quest.Step.IsNone())
			{
				Quest.Completions = AddBounded(Quest.Completions, 1);
				Reward(Profile, Catalog, Def->Reward, 1, 1);
				if (!Def->Cinematic.IsNone()) Profile.SeenCinematics.AddUnique(Def->Cinematic);
				if (!Def->NextQuest.IsNone()) Chains.AddUnique(Def->NextQuest);
			}
		}
		for (FName Chain : Chains) AcceptQuest(Profile, Catalog, Chain);
		return bChanged;
	}

	bool CreateProfile(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog)
	{
		if (!Catalog.Classes.Contains(Catalog.StartingClass)) return false;
		Profile.ClassId = Catalog.StartingClass;
		for (const auto& Pair : Catalog.StartingCurrencies) Adjust(Profile.Currencies, Pair.Key, Pair.Value);
		TSet<ETPGearSlot> Occupied;
		for (FName Id : Catalog.StartingGear)
		{
			const FTPGearDefinition* Def = Catalog.Gear.Find(Id);
			if (!Def || !HasSpace(Profile, Catalog, false)) return false;
			FTPGearItem Item = RollGear(Id, *Def, ETPRarity::Common, 1, 1);
			Item.bEquipped = !Occupied.Contains(Def->Slot);
			Occupied.Add(Def->Slot);
			Profile.Gear.Add(MoveTemp(Item));
		}
		for (FName Id : Catalog.StartingQuests)
		{
			if (!AcceptQuest(Profile, Catalog, Id)) return false;
		}
		return true;
	}

	bool ApplyEvent(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Id, int32 Amount)
	{
		if (Id.IsNone() || Amount <= 0) return false;
		bool bChanged = ProgressObjectives(Profile, Catalog, Id, Amount);
		if (const FTPEventDefinition* Def = Catalog.Events.Find(Id))
		{
			if (Def->Reward.Experience > 0 || !Def->Reward.Currencies.IsEmpty() || !Def->Reward.LootTable.IsNone())
			{
				Reward(Profile, Catalog, Def->Reward, Amount, 1);
				bChanged = true;
			}
			if (!Def->LoreId.IsNone() && Catalog.Lore.Contains(Def->LoreId) && !Profile.Lore.Contains(Def->LoreId))
			{
				Profile.Lore.Add(Def->LoreId);
				bChanged = true;
			}
			if (!Def->DialogueId.IsNone() && Catalog.Dialogues.Contains(Def->DialogueId) && Profile.DialogueId != Def->DialogueId)
			{
				Profile.DialogueId = Def->DialogueId;
				bChanged = true;
			}
		}
		return bChanged;
	}

	bool RewardActivity(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Id, int32 Difficulty)
	{
		const FTPRewardDefinition* Def = Catalog.Activities.Find(Id);
		if (!Def || Difficulty < 1 || Difficulty > 4) return false;
		Reward(Profile, Catalog, *Def, Difficulty, Difficulty);
		ApplyEvent(Profile, Catalog, TEXT("ActivityCompleted"), 1);
		ApplyEvent(Profile, Catalog, FName(*(TEXT("Complete.") + Id.ToString())), 1);
		return true;
	}

	static bool Trade(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, const FTPTradeOffer* Offer)
	{
		if (!Offer || !HasSpace(Profile, Catalog, false) || Counter(Profile.Reputation, Offer->Faction) < Offer->RequiredReputation) return false;
		const FTPGearDefinition* Def = Catalog.Gear.Find(Offer->GearId);
		if (!Def) return false;
		for (const auto& Pair : Offer->Cost)
		{
			if (Pair.Key.IsNone() || Pair.Value < 0 || Counter(Profile.Currencies, Pair.Key) < Pair.Value) return false;
		}
		for (const auto& Pair : Offer->Cost) Adjust(Profile.Currencies, Pair.Key, -Pair.Value);
		Profile.Gear.Add(RollGear(Offer->GearId, *Def, Offer->Rarity, Catalog.LevelForExperience(Profile.Experience), 1));
		return true;
	}

	static bool ChooseDialogue(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Id)
	{
		const FTPDialogueDefinition* Dialogue = Catalog.Dialogues.Find(Profile.DialogueId);
		const FTPDialogueChoice* Choice = Dialogue ? Dialogue->Choices.Find(Id) : nullptr;
		if (!Choice || (!Choice->NextDialogue.IsNone() && !Catalog.Dialogues.Contains(Choice->NextDialogue))) return false;
		if (!Choice->QuestId.IsNone())
		{
			const FTPQuestProgress* Quest = FindId(Profile.Quests, Choice->QuestId);
			if (!Quest || Quest->Step != Choice->QuestStep || Quest->Step.IsNone()) return false;
		}
		Profile.DialogueId = Choice->NextDialogue;
		Adjust(Profile.Reputation, Choice->Faction, Choice->Reputation);
		ApplyEvent(Profile, Catalog, Choice->EventId, 1);
		return true;
	}

	static bool ManageLoadout(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, FName Id, bool bSave)
	{
		if (!Catalog.LoadoutSlots.Contains(Id)) return false;
		FTPLoadout* Slot = FindId(Profile.Loadouts, Id);
		if (bSave)
		{
			if (!Slot) Slot = &Profile.Loadouts.AddDefaulted_GetRef();
			Slot->Id = Id;
			Slot->ClassId = Profile.ClassId;
			Slot->Items.Reset();
			for (const FTPGearItem& Item : Profile.Gear)
			{
				if (Item.bEquipped) Slot->Items.Add(Item.InstanceId);
			}
			return true;
		}
		if (!Slot || !Catalog.Classes.Contains(Slot->ClassId)) return false;
		TSet<ETPGearSlot> Occupied;
		for (const FGuid& ItemId : Slot->Items)
		{
			const FTPGearItem* Item = Profile.Gear.FindByPredicate([&](const FTPGearItem& Gear) { return Gear.InstanceId == ItemId; });
			if (!Item || Item->bStored || Occupied.Contains(Item->Slot)) return false;
			Occupied.Add(Item->Slot);
		}
		for (FTPGearItem& Item : Profile.Gear) Item.bEquipped = Slot->Items.Contains(Item.InstanceId);
		Profile.ClassId = Slot->ClassId;
		return true;
	}

	bool Manage(FTPPlayerProfile& Profile, const UTPProgressionCatalog& Catalog, ETPProfileAction Action, FName Id, FGuid ItemId)
	{
		switch (Action)
		{
		case ETPProfileAction::Buy: return Trade(Profile, Catalog, Catalog.Offers.Find(Id));
		case ETPProfileAction::Craft: return Trade(Profile, Catalog, Catalog.Recipes.Find(Id));
		case ETPProfileAction::SelectClass:
			if (Profile.ClassId == Id || !Catalog.Classes.Contains(Id)) return false;
			Profile.ClassId = Id;
			return true;
		case ETPProfileAction::AcceptQuest:
			{
				if (!AcceptQuest(Profile, Catalog, Id)) return false;
				// A one-time world collectible can be picked up before the player accepts its side quest.
				const FTPQuestDefinition& Quest = Catalog.Quests.FindChecked(Id);
				for (const auto& Route : Quest.Steps.FindChecked(Quest.FirstStep).Routes)
				{
					const FTPEventDefinition* Event = Catalog.Events.Find(Route.Key);
					if (Event && !Event->LoreId.IsNone() && Profile.Lore.Contains(Event->LoreId))
					{
						ProgressObjectives(Profile, Catalog, Route.Key, 1, Id);
						break;
					}
				}
				return true;
			}
		case ETPProfileAction::ChooseDialogue: return ChooseDialogue(Profile, Catalog, Id);
		case ETPProfileAction::SaveLoadout: return ManageLoadout(Profile, Catalog, Id, true);
		case ETPProfileAction::ApplyLoadout: return ManageLoadout(Profile, Catalog, Id, false);
		default: break;
		}
		const int32 Index = Profile.Gear.IndexOfByPredicate([&](const FTPGearItem& Item) { return Item.InstanceId == ItemId; });
		if (Index == INDEX_NONE || !ItemId.IsValid()) return false;
		FTPGearItem& Item = Profile.Gear[Index];
		if (Item.bStored && Action != ETPProfileAction::Retrieve) return false;
		switch (Action)
		{
		case ETPProfileAction::Equip:
			if (Item.bEquipped) return false;
			for (FTPGearItem& Other : Profile.Gear)
			{
				if (Other.Slot == Item.Slot) Other.bEquipped = Other.InstanceId == ItemId;
			}
			return true;
		case ETPProfileAction::Store:
			if (Item.bEquipped || !HasSpace(Profile, Catalog, true)) return false;
			Item.bStored = true;
			return true;
		case ETPProfileAction::Retrieve:
			if (!Item.bStored || !HasSpace(Profile, Catalog, false)) return false;
			Item.bStored = false;
			return true;
		case ETPProfileAction::Dismantle:
			if (Item.bEquipped || Profile.Loadouts.ContainsByPredicate([&](const FTPLoadout& Loadout) { return Loadout.Items.Contains(ItemId); })) return false;
			Adjust(Profile.Currencies, TEXT("Scrap"), 3 + static_cast<int32>(Item.Rarity) * 2);
			Profile.Gear.RemoveAt(Index);
			return true;
		case ETPProfileAction::Upgrade:
			{
				const FTPGearDefinition* Def = Catalog.Gear.Find(Item.DefinitionId);
				if (!Def || !Def->UpgradeCosts.IsValidIndex(Item.UpgradeRank) || Def->PowerPerUpgrade <= 0) return false;
				const int32 Cost = Def->UpgradeCosts[Item.UpgradeRank];
				if (Cost < 0 || Counter(Profile.Currencies, TEXT("Scrap")) < Cost) return false;
				Adjust(Profile.Currencies, TEXT("Scrap"), -Cost);
				++Item.UpgradeRank;
				Item.Power = AddBounded(Item.Power, Def->PowerPerUpgrade);
				return true;
			}
		case ETPProfileAction::Attach:
			{
				const FTPGearDefinition* Def = Catalog.Gear.Find(Item.DefinitionId);
				if (!Def || Item.Attachment == Id || !Def->Attachments.Contains(Id) || !Catalog.Modifiers.Contains(Id) ||
					Counter(Profile.Currencies, TEXT("Scrap")) < 2) return false;
				Adjust(Profile.Currencies, TEXT("Scrap"), -2);
				Item.Attachment = Id;
				return true;
			}
		default: return false;
		}
	}

	FTPPublicEquipment BuildEquipment(const FTPPlayerProfile& Profile)
	{
		FTPPublicEquipment View;
		View.ClassId = Profile.ClassId;
		View.Weapons.SetNum(3);
		int64 Total = 0;
		int32 Count = 0;
		for (const FTPGearItem& Item : Profile.Gear)
		{
			if (!Item.bEquipped || Item.bStored) continue;
			Total += Item.Power;
			++Count;
			const int32 Index = static_cast<int32>(Item.Slot);
			if (View.Weapons.IsValidIndex(Index)) View.Weapons[Index] = Item.DefinitionId;
		}
		View.Power = Count > 0 ? static_cast<int32>(Total / Count) : 0;
		return View;
	}
}
