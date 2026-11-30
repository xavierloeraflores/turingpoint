#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Operations/TPExpedition.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "World/TPGrayboxLayout.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/NetTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPExpeditionTest, "TuringPoint.Expedition.NetworkPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPExpeditionTest::RunTest(const FString& Parameters)
{
	const FString Scratch = FPaths::ConvertRelativePathToFull(FPaths::Combine(
		FPaths::ProjectSavedDir(), TEXT("Automation"), FGuid::NewGuid().ToString()));
	IFileManager::Get().MakeDirectory(*Scratch, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Scratch, false, true); };
	TGuardValue<FString> ClientConfig(GGameUserSettingsIni, Scratch / TEXT("Local.ini"));
	TGuardValue<FString> StoreConfig(GetMutableDefault<ATPExpeditionState>()->Progression->LocalProfileDirectory, Scratch);
	ON_SCOPE_EXIT { GConfig->UnloadFile(GGameUserSettingsIni); };
	UE::Net::FTestWorlds Worlds(TEXT("/Game/Operations/Transit?listen"));
	auto* Mode = Worlds.Server.GetWorld()->GetAuthGameMode<ATPExpeditionMode>();
	if (!TestNotNull(TEXT("Transit starts in expedition mode"), Mode) ||
		!TestNotNull(TEXT("Destination director"), Mode->Director.Get())) return false;
	TestEqual(TEXT("Default destination"), Mode->Director->ActivityId, FName(TEXT("Hub")));
	if (!TestTrue(TEXT("First client connects"), Worlds.CreateAndConnectClient()) ||
		!TestTrue(TEXT("Second client connects"), Worlds.CreateAndConnectClient())) return false;

	auto* First = Cast<ATPExpeditionController>(Worlds.GetServerPlayerControllerOfClient(0));
	auto* Second = Cast<ATPExpeditionController>(Worlds.GetServerPlayerControllerOfClient(1));
	auto* Owner = Worlds.Clients[0].GetWorld()->GetFirstPlayerController<ATPExpeditionController>();
	auto* Guest = Worlds.Clients[1].GetWorld()->GetFirstPlayerController<ATPExpeditionController>();
	if (!First || !Second || !Owner || !Guest) { AddError(TEXT("Missing expedition controller")); return false; }
	if (!TestTrue(TEXT("Both owners load profiles and possess their Guardians"), Worlds.TickUntil([&]
	{
		return Owner->GetPawn() && Guest->GetPawn() && Owner->GetExpeditionState() && Guest->GetExpeditionState()
			&& Owner->GetExpeditionState()->Progression->GetProfile().Revision > 0
			&& Guest->GetExpeditionState()->Progression->GetProfile().Revision > 0;
	}))) return false;
	auto* Player = First->GetExpeditionState();
	auto* Other = Second->GetExpeditionState();
	auto* Guardian = CastChecked<ATPGuardianCharacter>(First->GetPawn());
	TestTrue(TEXT("Players have separate durable identities"), !Player->ProfileIdentity.IsEmpty() &&
		Player->ProfileIdentity != Other->ProfileIdentity);
	TestFalse(TEXT("New class has its ultimate locked"), Guardian->IsAbilityUnlocked(ETPAbilitySlot::Ultimate));
	auto* RemoteOther = Worlds.FindReplicatedObjectOnClient(Other, 0);
	if (!TestNotNull(TEXT("Public fireteam member is visible"), RemoteOther)) return false;
	TestEqual(TEXT("Another player's inventory stays private"), RemoteOther->Progression->GetProfile().Gear.Num(), 0);
	Owner->ServerInvite(RemoteOther);
	Worlds.TickAll(4);
	Guest->ServerAcceptInvite();
	if (!TestTrue(TEXT("Fireteam invitation accepted and replicated"), Worlds.TickUntil([&]
	{
		return Owner->GetExpeditionState()->Fireteam == Guest->GetExpeditionState()->Fireteam
			&& !Guest->GetExpeditionState()->bLeadsFireteam;
	}))) return false;
	const FVector Cache = Mode->Director->Layout->Cache(0);
	Guardian->TeleportTo(Cache + FVector(-110, 0, 100), FRotator::ZeroRotator);
	const int32 Scrap = Player->Progression->GetCurrency(TEXT("Scrap"));
	TestTrue(TEXT("Owner sees the available cache binding"), Worlds.TickUntil([&]
	{
		return Owner->InteractionPrompt == TEXT("GatherSalvage");
	}));
	Owner->ServerInteract();
	TestTrue(TEXT("A world interaction updates the owner's persistent wallet"), Worlds.TickUntil([&]
	{
		return Owner->GetExpeditionState()->Progression->GetCurrency(TEXT("Scrap")) == Scrap + 2;
	}));

	TestTrue(TEXT("Depleted cache loses its prompt"), Worlds.TickUntil([&] { return Owner->InteractionPrompt.IsNone(); }));

	Owner->GetExpeditionState()->Progression->ServerRequestAction(ETPProfileAction::SelectClass, TEXT("Strider"), {});
	TestTrue(TEXT("Profile class selection reaches the replicated pawn"), Worlds.TickUntil([&]
	{
		return CastChecked<ATPGuardianCharacter>(Owner->GetPawn())->GetGuardianHUDState().ClassId == TEXT("Strider");
	}));
	TestEqual(TEXT("Hub blocks PvP damage"), UGameplayStatics::ApplyDamage(Guardian, 500.f, Second, Second->GetPawn(), nullptr), 0.f);
	UGameplayStatics::ApplyDamage(Guardian, 10000.f, nullptr, Mode->Director, nullptr);
	TestTrue(TEXT("Environmental defeat enters downed state"), Guardian->IsDowned());
	Worlds.SetTickInSeconds(.1f);
	if (!TestTrue(TEXT("Checkpoint respawn possesses a new pawn"), Worlds.TickUntil([&]
	{
		return First->GetPawn() && First->GetPawn() != Guardian;
	}, 100))) return false;
	auto* Respawned = CastChecked<ATPGuardianCharacter>(First->GetPawn());
	TestEqual(TEXT("Respawn restores the selected class"), Respawned->GetGuardianHUDState().ClassId, FName(TEXT("Strider")));
	TestEqual(TEXT("Respawn retains the owner wallet"), Player->Progression->GetCurrency(TEXT("Scrap")), Scrap + 2);
	Guest->ServerLeaveFireteam();
	TestTrue(TEXT("Leaving creates a new solo team"), Worlds.TickUntil([&]
	{
		return Other->bLeadsFireteam && Other->Fireteam != Player->Fireteam;
	}));
	return true;
}
#endif
