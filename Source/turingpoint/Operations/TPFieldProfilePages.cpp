#include "Operations/TPFieldMenu.h"
#include "Operations/TPFieldStyle.h"
#include "Progression/TPProgressionComponent.h"
#include "Progression/TPProgressionRules.h"

using namespace TPFieldStyle;

namespace
{
	template <typename T>
	TArray<FName> SortedIds(const TMap<FName, T>& Map)
	{
		TArray<FName> Keys;
		Map.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		return Keys;
	}

	template <typename T>
	FString EnumLabel(T Value)
	{
		return StaticEnum<T>()->GetDisplayNameTextByValue(static_cast<int64>(Value)).ToString();
	}

	FString Amounts(const TMap<FName, int32>& Values)
	{
		TArray<FString> Parts;
		for (FName Id : SortedIds(Values))
			Parts.Add(FString::Printf(TEXT("%d %s"), Values.FindChecked(Id), *Name(Id)));
		return FString::Join(Parts, TEXT(" + "));
	}

	FString Balance(const TArray<FTPProfileCounter>& Counters)
	{
		TArray<FString> Parts;
		for (const auto& Counter : Counters)
			Parts.Add(FString::Printf(TEXT("%d %s"), Counter.Value, *Name(Counter.Id)));
		return FString::Join(Parts, TEXT("     /     "));
	}

	const FTPQuestProgress* QuestState(const FTPPlayerProfile& Profile, FName Id)
	{
		return Profile.Quests.FindByPredicate([Id](const auto& Q) { return Q.Id == Id; });
	}

	FString ModifierLabel(const UTPProgressionCatalog& Catalog, FName Id)
	{
		FString Text = Name(Id);
		if (const auto* Mod = Catalog.Modifiers.Find(Id))
		{
			TArray<FString> Parts;
			if (!FMath::IsNearlyEqual(Mod->DamageMultiplier, 1.f))
				Parts.Add(FString::Printf(TEXT("damage ×%.2f"), Mod->DamageMultiplier));
			if (!FMath::IsNearlyEqual(Mod->ReloadMultiplier, 1.f))
				Parts.Add(FString::Printf(TEXT("reload time ×%.2f"), Mod->ReloadMultiplier));
			if (!FMath::IsNearlyZero(Mod->ShieldBonus))
				Parts.Add(FString::Printf(TEXT("%+.0f shields"), Mod->ShieldBonus));
			if (!Parts.IsEmpty()) Text += TEXT("  /  ") + FString::Join(Parts, TEXT(", "));
		}
		return Text;
	}

	int32 PackCount(const FTPPlayerProfile& Profile)
	{
		int32 Count = 0;
		for (const auto& Gear : Profile.Gear) if (!Gear.bStored) ++Count;
		return Count;
	}
}

void STPFieldMenu::Character()
{
	auto& Component = *Progression();
	const auto& Profile = Component.GetProfile();
	const auto& Catalog = Component.GetCatalog();
	FString XP = FString::Printf(TEXT("%d XP"), Profile.Experience);
	if (Catalog.LevelThresholds.IsValidIndex(Component.GetLevel()))
		XP += FString::Printf(TEXT("   /   Next level at %d XP"), Catalog.LevelThresholds[Component.GetLevel()]);
	Line(XP);
	Line(Balance(Profile.Currencies));
	Section(TEXT("Equipment loadouts"));
	for (FName Id : Catalog.LoadoutSlots)
	{
		const auto* Saved = Profile.Loadouts.FindByPredicate([Id](const FTPLoadout& L) { return L.Id == Id; });
		Line(Name(Id) + (Saved ? TEXT("   /   ") + Name(Saved->ClassId) : TEXT("   /   Empty")));
		if (Saved)
		{
			TArray<FString> Items;
			bool bAvailable = true;
			for (const FGuid& Guid : Saved->Items)
			{
				const auto* Item = Profile.Gear.FindByPredicate([Guid](const auto& I) { return I.InstanceId == Guid; });
				bAvailable &= Item && !Item->bStored;
				if (Item) Items.Add(Name(Item->DefinitionId) + (Item->bStored ? TEXT(" (vault)") : TEXT("")));
			}
			Line(FString::Join(Items, TEXT("   •   ")));
			Action(TEXT("apply/") + Id.ToString(), bAvailable ? TEXT("Equip saved loadout") : TEXT("Retrieve vaulted items to equip"),
				[this, Id] { Request(ETPProfileAction::ApplyLoadout, Id); }, bAvailable);
		}
		Action(TEXT("save/") + Id.ToString(), Saved ? TEXT("Replace with current equipment") : TEXT("Save current equipment"),
			[this, Id] { Request(ETPProfileAction::SaveLoadout, Id); });
	}
}

void STPFieldMenu::Abilities()
{
	auto& Component = *Progression();
	const auto& Profile = Component.GetProfile();
	const auto& Catalog = Component.GetCatalog();
	Section(TEXT("Class configuration"));
	for (FName Id : SortedIds(Catalog.Classes))
	{
		const auto& Def = Catalog.Classes.FindChecked(Id);
		const bool bActive = Id == Profile.ClassId;
		const int32 Level = Catalog.LevelForExperience(TPProgression::Counter(Profile.ClassExperience, Id));
		Action(Id.ToString(), FString::Printf(TEXT("%s   /   Level %d%s"), *Name(Id), Level,
			bActive ? TEXT("   /   Selected") : TEXT("   /   Select class")),
			[this, Id] { Request(ETPProfileAction::SelectClass, Id); }, !bActive, bActive);
		Line(Def.Description.ToString());
		TArray<FString> Skills;
		for (FName Ability : SortedIds(Def.Abilities))
		{
			const int32 Required = Def.Abilities.FindChecked(Ability);
			Skills.Add(Name(Ability) + (Level >= Required ? TEXT(" ready") : FString::Printf(TEXT(" at Lv %d"), Required)));
		}
		Line(FString::Join(Skills, TEXT("   •   ")));
	}
}

void STPFieldMenu::Inventory()
{
	auto& Component = *Progression();
	const auto& Profile = Component.GetProfile();
	const auto& Catalog = Component.GetCatalog();
	const int32 Pack = PackCount(Profile);
	const int32 Vault = Profile.Gear.Num() - Pack;
	const auto* Item = Profile.Gear.FindByPredicate([this](const FTPGearItem& I) { return I.InstanceId == ItemId; });
	if (!Item || Item->bStored != bVault)
	{
		ItemId.Invalidate();
		bConfirmDismantle = false;
		Line(FString::Printf(TEXT("Pack %d / %d     •     Vault %d / %d     •     %s"), Pack, Catalog.InventoryCapacity,
			Vault, Catalog.StorageCapacity, *Balance(Profile.Currencies)));
		Action(TEXT("location"), bVault ? TEXT("Open pack") : TEXT("Open vault"),
			[this] { bVault = !bVault; Rebuild(true); });
		Section(bVault ? TEXT("Vault storage") : TEXT("Carried equipment"));
		for (const auto& Gear : Profile.Gear)
		{
			if (Gear.bStored != bVault) continue;
			const FGuid Guid = Gear.InstanceId;
			const FString Caption = FString::Printf(TEXT("%s   /   %s   /   %d power   /   %s   ·   %s%s"),
				*Name(Gear.DefinitionId), *EnumLabel(Gear.Rarity), Gear.Power, *EnumLabel(Gear.Slot),
				*Guid.ToString().Right(6), Gear.bEquipped ? TEXT("   /   Equipped") : TEXT(""));
			Action(Guid.ToString(), Caption, [this, Guid] { ItemId = Guid; Rebuild(true); });
		}
		if ((bVault ? Vault : Pack) == 0) Line(bVault ? TEXT("Your vault is empty.") : TEXT("Your pack is empty."));
		return;
	}

	const FGuid Guid = Item->InstanceId;
	Action(TEXT("back"), bVault ? TEXT("Back to vault") : TEXT("Back to pack"),
		[this] { ItemId.Invalidate(); bConfirmDismantle = false; Rebuild(true); });
	Section(Name(Item->DefinitionId));
	Line(FString::Printf(TEXT("%s   /   %s   /   %d power   /   Roll %d   /   Rank %d"),
		*EnumLabel(Item->Rarity), *EnumLabel(Item->Slot), Item->Power, Item->StatRoll, Item->UpgradeRank));
	for (FName Perk : Item->Perks) Line(TEXT("Perk   /   ") + ModifierLabel(Catalog, Perk));
	Line(TEXT("Attachment   /   ") + (Item->Attachment.IsNone() ? FString(TEXT("None")) : ModifierLabel(Catalog, Item->Attachment)));
	if (bVault)
	{
		Action(TEXT("retrieve"), Pack < Catalog.InventoryCapacity ? TEXT("Retrieve to pack") : TEXT("Pack full"),
			[this, Guid] { Request(ETPProfileAction::Retrieve, NAME_None, Guid); }, Pack < Catalog.InventoryCapacity);
		return;
	}

	const int32 Scrap = Component.GetCurrency(TEXT("Scrap"));
	Section(FString::Printf(TEXT("Equipment   /   %d scrap"), Scrap));
	Action(TEXT("equip"), Item->bEquipped ? TEXT("Equipped") : TEXT("Equip"),
		[this, Guid] { Request(ETPProfileAction::Equip, NAME_None, Guid); }, !Item->bEquipped);
	const auto* Def = Catalog.Gear.Find(Item->DefinitionId);
	if (Def)
	{
		if (Def->UpgradeCosts.IsValidIndex(Item->UpgradeRank))
		{
			const int32 Cost = Def->UpgradeCosts[Item->UpgradeRank];
			Action(TEXT("upgrade"), FString::Printf(TEXT("Upgrade   /   +%d power   /   %d scrap"), Def->PowerPerUpgrade, Cost),
				[this, Guid] { Request(ETPProfileAction::Upgrade, NAME_None, Guid); }, Scrap >= Cost);
		}
		else Line(TEXT("Maximum upgrade rank reached."));
		for (FName Attachment : Def->Attachments)
		{
			if (Attachment == Item->Attachment) continue;
			Action(TEXT("attach/") + Attachment.ToString(), TEXT("Install ") + ModifierLabel(Catalog, Attachment) + TEXT("   /   2 scrap"),
				[this, Attachment, Guid] { Request(ETPProfileAction::Attach, Attachment, Guid); }, Scrap >= 2);
		}
	}
	if (!Item->bEquipped)
	{
		Action(TEXT("store"), Vault < Catalog.StorageCapacity ? TEXT("Move to vault") : TEXT("Vault full"),
			[this, Guid] { Request(ETPProfileAction::Store, NAME_None, Guid); }, Vault < Catalog.StorageCapacity);
		const bool bSaved = Profile.Loadouts.ContainsByPredicate([Guid](const auto& Loadout) { return Loadout.Items.Contains(Guid); });
		const FString Caption = bSaved ? TEXT("Protected by a saved loadout") : bConfirmDismantle ?
			TEXT("Confirm permanent dismantle") : FString::Printf(TEXT("Dismantle   /   Recover %d scrap"), 3 + static_cast<int32>(Item->Rarity) * 2);
		Action(TEXT("dismantle"), Caption, [this, Guid]
		{
			if (bConfirmDismantle) Request(ETPProfileAction::Dismantle, NAME_None, Guid);
			bConfirmDismantle = !bConfirmDismantle;
			Rebuild();
		}, !bSaved);
		if (bConfirmDismantle) Action(TEXT("cancel"), TEXT("Keep item"), [this] { bConfirmDismantle = false; Rebuild(); });
	}
}

void STPFieldMenu::Exchange()
{
	auto& Component = *Progression();
	const auto& Profile = Component.GetProfile();
	const auto& Catalog = Component.GetCatalog();
	Line(Balance(Profile.Currencies));
	if (!Profile.Reputation.IsEmpty()) Line(TEXT("Reputation   /   ") + Balance(Profile.Reputation));
	const bool bHasSpace = PackCount(Profile) < Catalog.InventoryCapacity;
	if (!bHasSpace) Line(TEXT("Make space in your pack to collect an item."));
	auto Offers = [&](const TMap<FName, FTPTradeOffer>& Entries, bool bCraft)
	{
		Section(bCraft ? TEXT("Fabrication recipes") : TEXT("Vendor stock"));
		for (FName Id : SortedIds(Entries))
		{
			const auto& Offer = Entries.FindChecked(Id);
			FString Caption = FString::Printf(TEXT("%s   /   %s   /   %s"), *Name(Offer.GearId),
				*EnumLabel(Offer.Rarity), *Amounts(Offer.Cost));
			if (!Offer.VendorId.IsNone()) Line(Name(Offer.VendorId));
			bool bEligible = bHasSpace;
			for (const auto& Cost : Offer.Cost) bEligible &= Component.GetCurrency(Cost.Key) >= Cost.Value;
			if (Offer.RequiredReputation > 0)
			{
				Caption += FString::Printf(TEXT("   /   %s reputation %d"), *Name(Offer.Faction), Offer.RequiredReputation);
				bEligible &= TPProgression::Counter(Profile.Reputation, Offer.Faction) >= Offer.RequiredReputation;
			}
			Action((bCraft ? TEXT("craft/") : TEXT("buy/")) + Id.ToString(),
				(bCraft ? TEXT("Craft   ") : TEXT("Buy   ")) + Caption, [this, bCraft, Id]
				{ Request(bCraft ? ETPProfileAction::Craft : ETPProfileAction::Buy, Id); }, bEligible);
		}
	};
	Offers(Catalog.Offers, false);
	Offers(Catalog.Recipes, true);
}

void STPFieldMenu::Journal()
{
	auto& Component = *Progression();
	const auto& Profile = Component.GetProfile();
	const auto& Catalog = Component.GetCatalog();
	if (const auto* Dialogue = Catalog.Dialogues.Find(Profile.DialogueId))
	{
		Section(Dialogue->Speaker.ToString());
		Line(Dialogue->Line.ToString());
		for (FName Id : SortedIds(Dialogue->Choices))
		{
			const auto& Choice = Dialogue->Choices.FindChecked(Id);
			const auto* Quest = QuestState(Profile, Choice.QuestId);
			const bool bEligible = Choice.QuestId.IsNone() || (Quest && !Quest->Step.IsNone() && Quest->Step == Choice.QuestStep);
			Action(TEXT("reply/") + Id.ToString(), Choice.Text.ToString(),
				[this, Id] { Request(ETPProfileAction::ChooseDialogue, Id); }, bEligible);
		}
	}

	for (FName Id : SortedIds(Catalog.Quests))
	{
		const auto& Quest = Catalog.Quests.FindChecked(Id);
		const auto* State = QuestState(Profile, Id);
		Section(Quest.Title.ToString());
		if (State && State->Completions > 0)
			Line(FString::Printf(TEXT("Completed ×%d"), State->Completions));
		const auto* Step = State ? Quest.Steps.Find(State->Step) : nullptr;
		if (Step)
			Line(FString::Printf(TEXT("%s   /   %d of %d"), *Step->Objective.ToString(), State->Count, Step->Target));
		else if (!State || State->Completions == 0 || Quest.bRepeatable)
		{
			TArray<FString> Missing;
			if (Component.GetLevel() < Quest.MinimumLevel) Missing.Add(FString::Printf(TEXT("Level %d"), Quest.MinimumLevel));
			for (FName Required : Quest.Prerequisites)
			{
				const auto* Prior = QuestState(Profile, Required);
				if (!Prior || Prior->Completions <= 0)
				{
					const auto* Def = Catalog.Quests.Find(Required);
					Missing.Add(Def ? Def->Title.ToString() : Name(Required));
				}
			}
			if (const auto* First = Quest.Steps.Find(Quest.FirstStep)) Line(First->Objective.ToString());
			Action(TEXT("quest/") + Id.ToString(), !Missing.IsEmpty() ? TEXT("Requires   /   ") + FString::Join(Missing, TEXT(", ")) :
				Quest.bRepeatable ? TEXT("Accept repeatable assignment") : TEXT("Accept quest"),
				[this, Id] { Request(ETPProfileAction::AcceptQuest, Id); }, Missing.IsEmpty());
		}
		TArray<FString> Rewards;
		if (Quest.Reward.Experience) Rewards.Add(FString::Printf(TEXT("%d XP"), Quest.Reward.Experience));
		if (!Quest.Reward.Currencies.IsEmpty()) Rewards.Add(Amounts(Quest.Reward.Currencies));
		if (!Quest.Reward.LootTable.IsNone()) Rewards.Add(Name(Quest.Reward.LootTable));
		if (!Rewards.IsEmpty()) Line(TEXT("Reward   /   ") + FString::Join(Rewards, TEXT(" + ")));
	}
	Section(TEXT("Recovered archive"));
	if (Profile.Lore.IsEmpty()) Line(TEXT("Find dispatch logs in the field to read them here."));
	for (FName Id : Profile.Lore)
	{
		if (const auto* Lore = Catalog.Lore.Find(Id)) { Line(Lore->Title.ToString()); Line(Lore->Text.ToString()); }
	}
}
