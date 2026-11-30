#if WITH_DEV_AUTOMATION_TESTS

#include "Progression/TPProgressionComponent.h"
#include "Progression/TPProgressionRules.h"

#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	class FProfileFixture
	{
	public:
		FString Directory = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("TPProfileTests"), FGuid::NewGuid().ToString());
		TSharedRef<ITPProfileStore> Store = ITPProfileStore::CreateLocal(Directory);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

		~FProfileFixture()
		{
			World->DestroyWorld(false);
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
		}

		UTPProgressionComponent* Connect()
		{
			APlayerState* State = World->SpawnActor<APlayerState>();
			UTPProgressionComponent* Component = NewObject<UTPProgressionComponent>(State);
			State->AddInstanceComponent(Component);
			Component->RegisterComponent();
			Component->SetProfileStore(Store);
			return Component;
		}
	};

	const FTPQuestProgress* Quest(const UTPProgressionComponent& Component, FName Id)
	{
		return Component.GetProfile().Quests.FindByPredicate([Id](const FTPQuestProgress& Quest) { return Quest.Id == Id; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPServerProfileTest, "TuringPoint.Progression.ProfilePersistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPServerProfileTest::RunTest(const FString& Parameters)
{
	FProfileFixture Fixture;
	const FString Identity(TEXT("online:../../player:a?"));
	UTPProgressionComponent* First = Fixture.Connect();
	TestFalse(TEXT("Events require a bound session"), First->RecordEvent(TEXT("EnemyDefeated")));
	TestFalse(TEXT("Unauthenticated empty ID rejected"), First->InitializeProfile(TEXT("   ")));
	if (!TestTrue(TEXT("Create fresh server profile"), First->InitializeProfile(Identity))) return false;
	TestFalse(TEXT("Cannot rebind PlayerState to another account"), First->InitializeProfile(TEXT("another")));
	TestEqual(TEXT("Private starting gear count"), First->GetProfile().Gear.Num(), 6);
	TestEqual(TEXT("Public starter weapon"), First->GetEquippedWeaponId(2), FName(TEXT("ArcLance")));
	TestTrue(TEXT("Public power computed"), First->GetPower() > 0);
	TestTrue(TEXT("Melee initially unlocked"), First->HasAbility(TEXT("Melee")));
	TestFalse(TEXT("Class ability initially locked"), First->HasAbility(TEXT("ClassAbility")));

	UTPProgressionComponent* Concurrent = Fixture.Connect();
	if (!TestTrue(TEXT("Second session loads same account"), Concurrent->InitializeProfile(Identity))) return false;
	TestTrue(TEXT("Authoritative combat XP"), First->RecordEvent(TEXT("EnemyDefeated"), 10));
	TestTrue(TEXT("Class-specific ability unlocked"), First->HasAbility(TEXT("ClassAbility")));
	TestTrue(TEXT("Stale session merges reward after CAS conflict"), Concurrent->GrantActivityReward(TEXT("Strike"), 2));
	TestEqual(TEXT("Both sessions' XP retained"), Concurrent->GetProfile().Experience, 420);
	TestTrue(TEXT("Ultimate unlocked"), Concurrent->HasAbility(TEXT("Ultimate")));
	TestFalse(TEXT("Invalid difficulty rejected"), Concurrent->GrantActivityReward(TEXT("Strike"), 5));
	TestFalse(TEXT("Unknown activity rejected"), Concurrent->GrantActivityReward(TEXT("Typo"), 1));
	TestTrue(TEXT("Select different class"), Concurrent->ApplyAction(ETPProfileAction::SelectClass, TEXT("Strider")));
	TestEqual(TEXT("New class has independent progression"), Concurrent->GetClassLevel(), 1);
	TestFalse(TEXT("Unknown class rejected"), Concurrent->ApplyAction(ETPProfileAction::SelectClass, TEXT("Admin")));

	UTPProgressionComponent* Rejoin = Fixture.Connect();
	if (!TestTrue(TEXT("Rejoin existing server profile"), Rejoin->InitializeProfile(Identity))) return false;
	TestEqual(TEXT("Class and loadout survive rejoin"), Rejoin->GetClassId(), FName(TEXT("Strider")));
	TestEqual(TEXT("XP survives disk load"), Rejoin->GetProfile().Experience, 420);
	TestEqual(TEXT("Drop retained on rejoin"), Rejoin->GetProfile().Gear.Num(), 7);
	UTPProgressionComponent* Other = Fixture.Connect();
	if (!TestTrue(TEXT("Separate account"), Other->InitializeProfile(TEXT("online:Other")))) return false;
	TestEqual(TEXT("Accounts isolated"), Other->GetProfile().Experience, 0);
	TestFalse(TEXT("Other player's gear rejected"), Other->ApplyAction(ETPProfileAction::Upgrade, NAME_None, First->GetProfile().Gear[0].InstanceId));
	Other->GetOwner()->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("Client cannot assign identity"), Other->InitializeProfile(TEXT("online:Other")));
	TestFalse(TEXT("Client cannot self-grant"), Other->GrantActivityReward(TEXT("Raid"), 4));
	TestFalse(TEXT("Client cannot run direct economy transaction"), Other->ApplyAction(ETPProfileAction::Buy, TEXT("QuartermasterCarbine")));
	Other->GetOwner()->SetRole(ROLE_Authority);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPInventoryTest, "TuringPoint.Progression.InventoryAndEconomy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPInventoryTest::RunTest(const FString& Parameters)
{
	FProfileFixture Fixture;
	UTPProgressionComponent* Player = Fixture.Connect();
	if (!TestTrue(TEXT("Initialize"), Player->InitializeProfile(TEXT("inventory")))) return false;
	const FGuid Starter = Player->GetProfile().Gear[0].InstanceId;
	TestTrue(TEXT("Save original loadout"), Player->ApplyAction(ETPProfileAction::SaveLoadout, TEXT("Loadout1")));
	TestFalse(TEXT("Faction stock gated"), Player->ApplyAction(ETPProfileAction::Buy, TEXT("GridArcLance")));
	if (!TestTrue(TEXT("Purchase catalog item"), Player->ApplyAction(ETPProfileAction::Buy, TEXT("QuartermasterCarbine")))) return false;
	const FGuid Bought = Player->GetProfile().Gear.Last().InstanceId;
	TestEqual(TEXT("Server charged catalog price"), Player->GetCurrency(TEXT("Credits")), 35);
	TestFalse(TEXT("Insufficient funds"), Player->ApplyAction(ETPProfileAction::Buy, TEXT("QuartermasterCarbine")));
	TestTrue(TEXT("Equip by instance"), Player->ApplyAction(ETPProfileAction::Equip, NAME_None, Bought));
	TestFalse(TEXT("Saved loadout protects dismantle"), Player->ApplyAction(ETPProfileAction::Dismantle, NAME_None, Starter));
	TestTrue(TEXT("Store original"), Player->ApplyAction(ETPProfileAction::Store, NAME_None, Starter));
	TestFalse(TEXT("Loadout with vaulted item rejected"), Player->ApplyAction(ETPProfileAction::ApplyLoadout, TEXT("Loadout1")));
	TestTrue(TEXT("Retrieve original"), Player->ApplyAction(ETPProfileAction::Retrieve, NAME_None, Starter));
	const float Before = Player->GetEquippedModifiers(0).DamageMultiplier;
	TestTrue(TEXT("Install compatible attachment"), Player->ApplyAction(ETPProfileAction::Attach, TEXT("FluxCoil"), Bought));
	TestTrue(TEXT("Attachment affects calculated damage"), Player->GetEquippedModifiers(0).DamageMultiplier > Before);
	TestFalse(TEXT("Incompatible attachment rejected"), Player->ApplyAction(ETPProfileAction::Attach, TEXT("CeramicLiner"), Bought));
	const int32 BeforePower = Player->GetProfile().Gear.Last().Power;
	TestTrue(TEXT("Upgrade gear"), Player->ApplyAction(ETPProfileAction::Upgrade, NAME_None, Bought));
	TestEqual(TEXT("Upgrade raises power"), Player->GetProfile().Gear.Last().Power, BeforePower + 2);
	TestFalse(TEXT("Equipped item protected"), Player->ApplyAction(ETPProfileAction::Dismantle, NAME_None, Bought));
	TestTrue(TEXT("Restore saved loadout"), Player->ApplyAction(ETPProfileAction::ApplyLoadout, TEXT("Loadout1")));
	TestTrue(TEXT("Dismantle unequipped item"), Player->ApplyAction(ETPProfileAction::Dismantle, NAME_None, Bought));
	TestFalse(TEXT("Cannot dismantle twice"), Player->ApplyAction(ETPProfileAction::Dismantle, NAME_None, Bought));
	TestTrue(TEXT("Craft on valid recipe"), Player->ApplyAction(ETPProfileAction::Craft, TEXT("RebuildVest")));
	TestEqual(TEXT("Recipe result retained"), Player->GetProfile().Gear.Last().DefinitionId, FName(TEXT("LineworkerVest")));
	TestEqual(TEXT("Second crafting ingredient spent"), Player->GetCurrency(TEXT("Credits")), 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPNarrativeTest, "TuringPoint.Progression.BranchingNarrative",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPNarrativeTest::RunTest(const FString& Parameters)
{
	FProfileFixture Fixture;
	for (bool bGrid : {false, true})
	{
		UTPProgressionComponent* Player = Fixture.Connect();
		const FString Identity = bGrid ? TEXT("grid") : TEXT("archive");
		if (!TestTrue(TEXT("Initialize branch"), Player->InitializeProfile(Identity))) return false;
		TestFalse(TEXT("Chain prerequisite enforced"), Player->ApplyAction(ETPProfileAction::AcceptQuest, TEXT("OpenCircuit")));
		TestFalse(TEXT("Client choice requires server-opened dialogue"), Player->ApplyAction(ETPProfileAction::ChooseDialogue, TEXT("AidGrid")));
		TestTrue(TEXT("World activates relay"), Player->RecordEvent(TEXT("RelayActivated")));
		TestTrue(TEXT("NPC opens dialogue"), Player->RecordEvent(TEXT("TalkArchivist")));
		TestTrue(TEXT("Choose a faction"), Player->ApplyAction(ETPProfileAction::ChooseDialogue, bGrid ? TEXT("AidGrid") : TEXT("AidArchive")));
		TestFalse(TEXT("Choice cannot be replayed"), Player->ApplyAction(ETPProfileAction::ChooseDialogue, TEXT("AidGrid")));
		const FTPQuestProgress* Progress = Quest(*Player, TEXT("FirstSignal"));
		if (!TestNotNull(TEXT("Campaign progress"), Progress)) return false;
		TestEqual(TEXT("Distinct route selected"), Progress->Step, FName(bGrid ? TEXT("Defend") : TEXT("Recover")));
		const FName Event = bGrid ? TEXT("EnemyDefeated") : TEXT("ResourceGathered");
		TestTrue(TEXT("Partial objective"), Player->RecordEvent(Event));
		UTPProgressionComponent* Rejoin = Fixture.Connect();
		if (!TestTrue(TEXT("Restore branch"), Rejoin->InitializeProfile(Identity))) return false;
		Progress = Quest(*Rejoin, TEXT("FirstSignal"));
		if (!TestNotNull(TEXT("Persisted quest"), Progress)) return false;
		TestEqual(TEXT("Partial progress restored"), Progress->Count, 1);
		TestTrue(TEXT("Finish branch"), Rejoin->RecordEvent(Event, bGrid ? 2 : 1));
		TestTrue(TEXT("Cinematic hook persisted"), Rejoin->GetProfile().SeenCinematics.Contains(TEXT("RelayBroadcast")));
		TestNotNull(TEXT("Follow-up starts automatically"), Quest(*Rejoin, TEXT("OpenCircuit")));
		TestTrue(TEXT("Activity advances chained quest"), Rejoin->GrantActivityReward(TEXT("Patrol"), 1));
		const FTPQuestProgress* Chain = Quest(*Rejoin, TEXT("OpenCircuit"));
		if (!TestNotNull(TEXT("Completed chain"), Chain)) return false;
		TestEqual(TEXT("Follow-up completed once"), Chain->Completions, 1);
		if (bGrid) TestTrue(TEXT("Accept lore assignment before discovery"), Rejoin->ApplyAction(ETPProfileAction::AcceptQuest, TEXT("NightShift")));
		TestTrue(TEXT("Collect lore"), Rejoin->RecordEvent(TEXT("LoreFound")));
		if (!bGrid) TestTrue(TEXT("Accept lore assignment after discovery"), Rejoin->ApplyAction(ETPProfileAction::AcceptQuest, TEXT("NightShift")));
		TestTrue(TEXT("Lore journal unlocked"), Rejoin->GetProfile().Lore.Contains(TEXT("LastShift")));
		const FTPQuestProgress* LoreQuest = Quest(*Rejoin, TEXT("NightShift"));
		if (!TestNotNull(TEXT("Lore quest accepted"), LoreQuest)) return false;
		TestEqual(TEXT("Found lore satisfies assignment in either order"), LoreQuest->Completions, 1);
		TestFalse(TEXT("Lore item cannot duplicate"), Rejoin->RecordEvent(TEXT("LoreFound")));
		TestTrue(TEXT("Start repeatable assignment"), Rejoin->ApplyAction(ETPProfileAction::AcceptQuest, TEXT("SalvageRun")));
		TestTrue(TEXT("Finish assignment"), Rejoin->RecordEvent(TEXT("ResourceGathered"), 4));
		TestTrue(TEXT("Accept repeatable again"), Rejoin->ApplyAction(ETPProfileAction::AcceptQuest, TEXT("SalvageRun")));
		TestEqual(TEXT("Faction store reflects the choice"), Rejoin->ApplyAction(ETPProfileAction::Buy, TEXT("GridArcLance")), bGrid);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPLootRulesTest, "TuringPoint.Progression.CatalogLootAndCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPLootRulesTest::RunTest(const FString& Parameters)
{
	UTPProgressionCatalog* Catalog = NewObject<UTPProgressionCatalog>();
	Catalog->InventoryCapacity = Catalog->StartingGear.Num();
	Catalog->StorageCapacity = 1;
	FTPLootTable& Table = Catalog->LootTables.Add(TEXT("TestPool"));
	FTPLootEntry& Ineligible = Table.Entries.AddDefaulted_GetRef();
	Ineligible.GearId = TEXT("ArcLance");
	Ineligible.MinDifficulty = 4;
	FTPLootEntry& Disabled = Table.Entries.AddDefaulted_GetRef();
	Disabled.GearId = TEXT("Scattercaster");
	Disabled.Weight = 0;
	FTPLootEntry& Eligible = Table.Entries.AddDefaulted_GetRef();
	Eligible.GearId = TEXT("SurveyHelmet");
	Eligible.MinimumRarity = ETPRarity::Exotic;
	FTPRewardDefinition& Reward = Catalog->Activities.Add(TEXT("TestMission"));
	Reward.LootTable = TEXT("TestPool");
	FTPPlayerProfile Profile;
	if (!TestTrue(TEXT("Start profile from catalog"), TPProgression::CreateProfile(Profile, *Catalog))) return false;
	TestTrue(TEXT("Custom activity reward"), TPProgression::RewardActivity(Profile, *Catalog, TEXT("TestMission"), 1));
	TestEqual(TEXT("Overflow reached storage"), Profile.Gear.Num(), Catalog->InventoryCapacity + 1);
	const FTPGearItem& Drop = Profile.Gear.Last();
	TestTrue(TEXT("Slot is in storage"), Drop.bStored);
	TestEqual(TEXT("Difficulty and weight filtered entries"), Drop.DefinitionId, FName(TEXT("SurveyHelmet")));
	TestTrue(TEXT("Rarity floor respected"), Drop.Rarity == ETPRarity::Exotic);
	TestEqual(TEXT("Armor received two distinct perks"), Drop.Perks.Num(), 2);
	TestTrue(TEXT("Armor stat rolled"), Drop.StatRoll >= 5);
	const int32 Before = TPProgression::Counter(Profile.Currencies, TEXT("Scrap"));
	TestTrue(TEXT("Complete with both containers full"), TPProgression::RewardActivity(Profile, *Catalog, TEXT("TestMission"), 1));
	TestEqual(TEXT("Cap observed"), Profile.Gear.Num(), Catalog->InventoryCapacity + 1);
	TestTrue(TEXT("Full storage converts the drop to scrap"), TPProgression::Counter(Profile.Currencies, TEXT("Scrap")) > Before);
	Reward.DropChance = 0.f;
	const int32 NoDropBalance = TPProgression::Counter(Profile.Currencies, TEXT("Scrap"));
	TestTrue(TEXT("Run with zero drop rate"), TPProgression::RewardActivity(Profile, *Catalog, TEXT("TestMission"), 1));
	TestEqual(TEXT("Configured chance observed"), TPProgression::Counter(Profile.Currencies, TEXT("Scrap")), NoDropBalance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPProfileRecoveryTest, "TuringPoint.Progression.StoreRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPProfileRecoveryTest::RunTest(const FString& Parameters)
{
	FProfileFixture Fixture;
	const FString Key = ITPProfileStore::KeyForIdentity(TEXT("recovery"));
	UTPProgressionComponent* Player = Fixture.Connect();
	if (!TestTrue(TEXT("Initialize local store"), Player->InitializeProfile(TEXT("recovery")))) return false;
	TestTrue(TEXT("Second generation saved"), Player->RecordEvent(TEXT("EnemyDefeated")));
	FTPPlayerProfile Read;
	TestTrue(TEXT("Invalid store key fails closed"), Fixture.Store->Load(TEXT("../../recovery"), Read) == ETPProfileLoadResult::Error);
	const TArray<uint8> Torn = {0x1, 0x2};
	TestTrue(TEXT("Simulate truncated new generation"), FFileHelper::SaveArrayToFile(Torn, *FPaths::Combine(Fixture.Directory, Key + TEXT(".a"))));
	if (!TestTrue(TEXT("Recover prior generation"), Fixture.Store->Load(Key, Read) == ETPProfileLoadResult::Found)) return false;
	TestEqual(TEXT("Recovered last complete revision"), Read.Revision, int64(1));
	TestTrue(TEXT("Simulate invalid last generation"), FFileHelper::SaveArrayToFile(Torn, *FPaths::Combine(Fixture.Directory, Key + TEXT(".b"))));
	const int64 Before = Player->GetProfile().Revision;
	TestFalse(TEXT("Failed durable write rejected"), Player->ApplyAction(ETPProfileAction::Buy, TEXT("QuartermasterCarbine")));
	TestEqual(TEXT("Failed transaction leaves snapshot unchanged"), Player->GetProfile().Revision, Before);
	TestEqual(TEXT("Failed transaction preserves wallet"), Player->GetCurrency(TEXT("Credits")), 100);
	TestFalse(TEXT("Unreadable save cannot create replacement account"), Fixture.Connect()->InitializeProfile(TEXT("recovery")));
	return true;
}

#endif
