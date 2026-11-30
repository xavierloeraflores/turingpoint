#include "Progression/TPProgressionCatalog.h"

#define LOCTEXT_NAMESPACE "TPProgression"

UTPProgressionCatalog::UTPProgressionCatalog()
{
	LevelThresholds = {0, 100, 250, 500, 850, 1300, 1900, 2700, 3700, 5000};
	RarityWeights = {48, 32, 15, 4, 1};
	StartingClass = TEXT("Warden");
	LoadoutSlots = {TEXT("Loadout1"), TEXT("Loadout2"), TEXT("Loadout3")};
	StartingCurrencies = {{TEXT("Credits"), 100}, {TEXT("Scrap"), 12}};

	auto AddClass = [this](FName Id, FText Description)
	{
		FTPClassDefinition& Def = Classes.Add(Id);
		Def.Description = MoveTemp(Description);
		Def.Abilities = {{TEXT("Melee"), 1}, {TEXT("Grenade"), 1}, {TEXT("ClassAbility"), 2}, {TEXT("Ultimate"), 3}};
	};
	AddClass(TEXT("Warden"), LOCTEXT("Warden", "Hold the line with reinforced shields."));
	AddClass(TEXT("Strider"), LOCTEXT("Strider", "Cross broken ground quickly and strike from the flank."));
	AddClass(TEXT("Channeler"), LOCTEXT("Channeler", "Discharge stored energy to control the battlefield."));

	Modifiers.Add(TEXT("Overcharged")).DamageMultiplier = 1.08f;
	Modifiers.Add(TEXT("QuickFeed")).ReloadMultiplier = 0.88f;
	Modifiers.Add(TEXT("Capacitive")).ShieldBonus = 8.0f;
	Modifiers.Add(TEXT("CeramicLiner")).ShieldBonus = 5.0f;
	Modifiers.Add(TEXT("FluxCoil")).DamageMultiplier = 1.05f;
	Modifiers.Add(TEXT("FeedGuide")).ReloadMultiplier = 0.92f;
	auto AddGear = [this](FName Id, ETPGearSlot Slot)
	{
		FTPGearDefinition& Def = Gear.Add(Id);
		Def.Slot = Slot;
		if (Slot <= ETPGearSlot::Heavy)
		{
			Def.PerkPool = {TEXT("Overcharged"), TEXT("QuickFeed")};
			Def.Attachments = {TEXT("FluxCoil"), TEXT("FeedGuide")};
		}
		else
		{
			Def.PerkPool = {TEXT("Capacitive"), TEXT("CeramicLiner")};
		}
		StartingGear.Add(Id);
	};
	AddGear(TEXT("PulseCarbine"), ETPGearSlot::Primary);
	AddGear(TEXT("Scattercaster"), ETPGearSlot::Special);
	AddGear(TEXT("ArcLance"), ETPGearSlot::Heavy);
	AddGear(TEXT("SurveyHelmet"), ETPGearSlot::Helmet);
	AddGear(TEXT("LineworkerVest"), ETPGearSlot::Chest);
	AddGear(TEXT("RunnerGreaves"), ETPGearSlot::Legs);

	auto AddDrop = [this](FName Table, FName GearId, int32 Weight, ETPRarity Min, int32 Difficulty = 0)
	{
		FTPLootEntry& Drop = LootTables.FindOrAdd(Table).Entries.AddDefaulted_GetRef();
		Drop.GearId = GearId;
		Drop.Weight = Weight;
		Drop.MinimumRarity = Min;
		Drop.MinDifficulty = Difficulty;
	};
	for (FName Id : StartingGear) AddDrop(TEXT("Salvage"), Id, 4, ETPRarity::Common);
	AddDrop(TEXT("RelayCache"), TEXT("PulseCarbine"), 5, ETPRarity::Rare);
	AddDrop(TEXT("RelayCache"), TEXT("LineworkerVest"), 3, ETPRarity::Uncommon);
	AddDrop(TEXT("RelayCache"), TEXT("ArcLance"), 2, ETPRarity::Legendary, 2);
	AddDrop(TEXT("VaultCache"), TEXT("Scattercaster"), 3, ETPRarity::Rare);
	AddDrop(TEXT("VaultCache"), TEXT("SurveyHelmet"), 3, ETPRarity::Rare);
	AddDrop(TEXT("VaultCache"), TEXT("ArcLance"), 2, ETPRarity::Legendary);

	auto AddActivity = [this](FName Id, FName Table, int32 XP, int32 Credits, float Chance)
	{
		FTPRewardDefinition& Reward = Activities.Add(Id);
		Reward.LootTable = Table;
		Reward.Experience = XP;
		Reward.Currencies = {{TEXT("Credits"), Credits}, {TEXT("Scrap"), 4}};
		Reward.DropChance = Chance;
	};
	AddActivity(TEXT("Story"), TEXT("RelayCache"), 100, 50, 1.f);
	AddActivity(TEXT("Patrol"), TEXT("Salvage"), 45, 20, 0.65f);
	AddActivity(TEXT("PublicEvent"), TEXT("RelayCache"), 75, 35, 0.9f);
	AddActivity(TEXT("Strike"), TEXT("RelayCache"), 150, 80, 1.f);
	AddActivity(TEXT("Dungeon"), TEXT("VaultCache"), 200, 100, 1.f);
	AddActivity(TEXT("Raid"), TEXT("VaultCache"), 300, 150, 1.f);
	AddActivity(TEXT("TeamPvP"), TEXT("Salvage"), 90, 45, 1.f);

	FTPTradeOffer& Vendor = Offers.Add(TEXT("QuartermasterCarbine"));
	Vendor.VendorId = TEXT("Quartermaster");
	Vendor.GearId = TEXT("PulseCarbine");
	Vendor.Rarity = ETPRarity::Uncommon;
	Vendor.Cost.Add(TEXT("Credits"), 65);
	FTPTradeOffer& FactionOffer = Offers.Add(TEXT("GridArcLance"));
	FactionOffer.VendorId = TEXT("GridUnion");
	FactionOffer.GearId = TEXT("ArcLance");
	FactionOffer.Rarity = ETPRarity::Rare;
	FactionOffer.Faction = TEXT("GridUnion");
	FactionOffer.RequiredReputation = 10;
	FactionOffer.Cost.Add(TEXT("Credits"), 100);
	FTPTradeOffer& Recipe = Recipes.Add(TEXT("RebuildVest"));
	Recipe.GearId = TEXT("LineworkerVest");
	Recipe.Rarity = ETPRarity::Rare;
	Recipe.Cost = {{TEXT("Scrap"), 10}, {TEXT("Credits"), 15}};

	Events.Add(TEXT("EnemyDefeated")).Reward.Experience = 12;
	Events.Add(TEXT("BossDefeated")).Reward.Experience = 60;
	Events.Add(TEXT("ResourceGathered")).Reward.Currencies.Add(TEXT("Scrap"), 2);
	Events.Add(TEXT("RelayActivated"));
	Events.Add(TEXT("ActivityCompleted"));
	Events.Add(TEXT("TalkArchivist")).DialogueId = TEXT("RelayBriefing");
	Events.Add(TEXT("LoreFound")).LoreId = TEXT("LastShift");
	FTPLoreEntry& Log = Lore.Add(TEXT("LastShift"));
	Log.Title = LOCTEXT("LastShiftTitle", "The last shift");
	Log.Text = LOCTEXT("LastShiftText", "Dispatch log, winter 2050. The highways went dark before the relay did. Someone stayed behind to keep the emergency band alive.");

	FTPQuestDefinition& FirstSignal = Quests.Add(TEXT("FirstSignal"));
	FirstSignal.Title = LOCTEXT("FirstSignal", "First signal");
	FirstSignal.FirstStep = TEXT("Restore");
	auto Step = [](FTPQuestDefinition& Quest, FName Id, FText Text, FName Event, int32 Target, FName Next) -> FTPQuestStep&
	{
		FTPQuestStep& Node = Quest.Steps.Add(Id);
		Node.Objective = MoveTemp(Text);
		Node.Target = Target;
		Node.Routes.Add(Event, Next);
		return Node;
	};
	Step(FirstSignal, TEXT("Restore"), LOCTEXT("Restore", "Restore power to the relay."), TEXT("RelayActivated"), 1, TEXT("Report"));
	Step(FirstSignal, TEXT("Report"), LOCTEXT("Report", "Speak to the archivist and decide who receives the signal."), TEXT("BackGrid"), 1, TEXT("Defend"))
		.Routes.Add(TEXT("BackArchive"), TEXT("Recover"));
	Step(FirstSignal, TEXT("Defend"), LOCTEXT("Defend", "Defeat three hostiles near the grid."), TEXT("EnemyDefeated"), 3, NAME_None);
	Step(FirstSignal, TEXT("Recover"), LOCTEXT("Recover", "Recover salvage for the archive transmitter."), TEXT("ResourceGathered"), 2, NAME_None);
	FirstSignal.Reward.Experience = 75;
	FirstSignal.Reward.Currencies.Add(TEXT("Credits"), 40);
	FirstSignal.NextQuest = TEXT("OpenCircuit");
	FirstSignal.Cinematic = TEXT("RelayBroadcast");
	FTPCinematicShot& Broadcast = Cinematics.Add(FirstSignal.Cinematic);
	Broadcast.Transmission = LOCTEXT("RelayBroadcast", "Emergency band, 2050. The relay is carrying your signal. Someone at the exchange answers.");
	Broadcast.Seconds = 3.5f;
	StartingQuests = {TEXT("FirstSignal")};

	FTPQuestDefinition& Circuit = Quests.Add(TEXT("OpenCircuit"));
	Circuit.Title = LOCTEXT("Circuit", "Open circuit");
	Circuit.Prerequisites = {TEXT("FirstSignal")};
	Circuit.FirstStep = TEXT("Transmit");
	Step(Circuit, TEXT("Transmit"), LOCTEXT("Transmit", "Complete an activity to broadcast the signal."), TEXT("ActivityCompleted"), 1, NAME_None);
	Circuit.Reward.Experience = 100;
	Circuit.Reward.LootTable = TEXT("RelayCache");

	FTPQuestDefinition& Assignment = Quests.Add(TEXT("SalvageRun"));
	Assignment.Title = LOCTEXT("SalvageRun", "Salvage run");
	Assignment.FirstStep = TEXT("Gather");
	Assignment.bRepeatable = true;
	Step(Assignment, TEXT("Gather"), LOCTEXT("Gather", "Collect four caches of scrap."), TEXT("ResourceGathered"), 4, NAME_None);
	Assignment.Reward.Currencies.Add(TEXT("Credits"), 25);
	FTPQuestDefinition& Side = Quests.Add(TEXT("NightShift"));
	Side.Title = LOCTEXT("NightShift", "Night shift");
	Side.FirstStep = TEXT("FindLog");
	Step(Side, TEXT("FindLog"), LOCTEXT("FindLog", "Recover the dispatcher's last recording."), TEXT("LoreFound"), 1, NAME_None);
	Side.Reward.Experience = 40;

	FTPDialogueDefinition& Brief = Dialogues.Add(TEXT("RelayBriefing"));
	Brief.Speaker = LOCTEXT("Archivist", "Archivist Neri");
	Brief.Line = LOCTEXT("Briefing", "There's enough power for one carrier. The grid crews want the work orders. The archive wants the evacuation list. Who gets the channel?");
	auto AddChoice = [&Brief](FName Id, FText Text, FName Event, FName Faction)
	{
		FTPDialogueChoice& Choice = Brief.Choices.Add(Id);
		Choice.Text = MoveTemp(Text);
		Choice.EventId = Event;
		Choice.Faction = Faction;
		Choice.Reputation = 10;
		Choice.QuestId = TEXT("FirstSignal");
		Choice.QuestStep = TEXT("Report");
	};
	AddChoice(TEXT("AidGrid"), LOCTEXT("AidGrid", "Send the work orders to the grid crews."), TEXT("BackGrid"), TEXT("GridUnion"));
	AddChoice(TEXT("AidArchive"), LOCTEXT("AidArchive", "Send the evacuation list to the archive."), TEXT("BackArchive"), TEXT("CivicArchive"));
	Brief.Choices.Add(TEXT("Leave")).Text = LOCTEXT("Leave", "Close the channel.");
}

int32 UTPProgressionCatalog::LevelForExperience(int32 Experience) const
{
	int32 Level = 0;
	for (int32 Threshold : LevelThresholds)
	{
		if (Experience >= Threshold) ++Level;
	}
	return FMath::Max(1, Level);
}

#undef LOCTEXT_NAMESPACE
