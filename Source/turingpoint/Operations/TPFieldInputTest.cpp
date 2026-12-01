#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldInterface.h"
#include "Operations/TPSessions.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	bool HasVisibleLabel(const TSharedRef<SWidget>& Widget, const FString& Text)
	{
		if (!Widget->GetVisibility().IsVisible()) return false;
		if (Widget->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Text) return true;
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
			if (HasVisibleLabel(Children->GetChildAt(Index), Text)) return true;
		return false;
	}
	void Press(const ATPExpeditionController* Controller, FKey Key)
	{
		const auto User = Controller->GetLocalPlayer()->GetSlateUser();
		const FKeyEvent Event(Key, FModifierKeysState(), User->GetUserIndex(), false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Event);
		FSlateApplication::Get().ProcessKeyUpEvent(Event);
	}

	void CheckWalking(FAutomationTestBase* Test, UWorld* World)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		ACharacter* Pawn = PC ? PC->GetCharacter() : nullptr;
		UGameViewportClient* Viewport = World->GetGameViewport();
		if (!Test->TestNotNull(TEXT("Possessed walking character"), Pawn) ||
			!Test->TestNotNull(TEXT("Game viewport"), Viewport)) return;
		Test->TestTrue(TEXT("Character owns the camera"), PC->GetViewTarget() == Pawn);
		Test->TestTrue(TEXT("Character stands on a walkable floor"), Pawn->GetCharacterMovement()->IsMovingOnGround());
		Test->TestFalse(TEXT("Viewport accepts gameplay input"), Viewport->IgnoreInput());
		const FVector Start = Pawn->GetActorLocation();
		const FVector Forward = Pawn->GetActorForwardVector();
		const TWeakObjectPtr<ACharacter> Walker = Pawn;
		auto Key = [Viewport](EInputEvent Event)
		{
			Viewport->InputKey(FInputKeyEventArgs(Viewport->Viewport, FInputDeviceId::CreateFromInternalId(0),
				EKeys::W, Event, FPlatformTime::Cycles64()));
		};
		Key(IE_Pressed);
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.5f));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Walker, Key, Start, Forward]
		{
			Key(IE_Released);
			Test->TestTrue(TEXT("W moves the character forward"), Walker.IsValid() && FVector::DotProduct(Walker->GetActorLocation() - Start, Forward) > 10);
			return true;
		}));
	}

	void WalkToVaultWaypoint(FAutomationTestBase* Test, ACharacter* Walker, FVector2D Goal)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Walker, Goal, Deadline = 0.0]() mutable
		{
			const FVector2D Delta = Goal - FVector2D(Walker->GetActorLocation());
			if (Delta.SizeSquared() < FMath::Square(30.0))
			{
				Test->TestTrue(TEXT("Walkthrough waypoint has a walkable floor"), Walker->GetCharacterMovement()->IsMovingOnGround());
				return true;
			}
			if (Deadline == 0.0) Deadline = FPlatformTime::Seconds() + 15.0;
			if (FPlatformTime::Seconds() > Deadline)
			{
				Test->AddError(FString::Printf(TEXT("Blocked walking to %s at %s"), *Goal.ToString(), *Walker->GetActorLocation().ToString()));
				return true;
			}
			const FVector Direction(Delta.GetSafeNormal(), 0.0);
			Walker->GetController()->SetControlRotation(Direction.Rotation());
			Walker->AddMovementInput(Direction);
			return false;
		}));
	}

	UWorld* StandaloneWorld()
	{
		for (const auto& Context : GEngine->GetWorldContexts())
			if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone)
				return Context.World();
		return nullptr;
	}
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FTPTravelControlTest, "TuringPoint.Expedition.TravelControl",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

void FTPTravelControlTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("Story"), TEXT("Survival")};
	Commands = Names;
}

bool FTPTravelControlTest::RunTest(const FString& Parameters)
{
	UWorld* World = StandaloneWorld();
	auto* PC = World ? World->GetFirstPlayerController<ATPExpeditionController>() : nullptr;
	if (!TestNotNull(TEXT("Solo expedition controller"), PC)) return false;
	UGameInstance* Game = World->GetGameInstance();
	PC->ToggleDirector();
	TestTrue(TEXT("Director takes viewport input before travel"), World->GetGameViewport()->IgnoreInput());
	const FName Activity(*Parameters);
	PC->ServerLaunch(Activity, 1);
	const double Deadline = FPlatformTime::Seconds() + 30;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Game, Deadline, Activity]
	{
		auto* Destination = Game->GetWorld();
		auto* Controller = Destination ? Destination->GetFirstPlayerController<ATPExpeditionController>() : nullptr;
		if (Controller && Controller->GetDirector() && Controller->GetDirector()->ActivityId == Activity &&
			Controller->GetCharacter() && Controller->GetCharacter()->GetCharacterMovement()->IsMovingOnGround())
		{
			CheckWalking(this, Destination);
			return true;
		}
		if (FPlatformTime::Seconds() < Deadline) return false;
		AddError(FString::Printf(TEXT("Timed out travelling from the director to %s"), *Activity.ToString()));
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPVaultControlTest, "TuringPoint.Benchmarks.VaultControl",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTPVaultControlTest::RunTest(const FString& Parameters)
{
	auto* World = StandaloneWorld();
	if (!TestTrue(TEXT("Vault launched directly"), World && World->GetMapName().EndsWith(TEXT("ContinuityVault")))) return false;
	const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("TPVaultScreenshot"));
	if (bCapture)
	{
		// Allow streamable mips, sky capture and exposure to settle at the arrival.
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(5.f));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]
		{
			FScreenshotRequest::RequestScreenshot(TEXT("ContinuityVault-InGame"), false, false);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.5f));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, World, bCapture]
	{
		CheckWalking(this, World);
		auto* Controller = World->GetFirstPlayerController();
		auto* Walker = Controller ? Controller->GetCharacter() : nullptr;
		if (!Walker) return true;
		// Use normal character movement along the wash, over the sill and between the racks.
		WalkToVaultWaypoint(this, Walker, FVector2D(-380, 640));
		WalkToVaultWaypoint(this, Walker, FVector2D(140, 355));
		WalkToVaultWaypoint(this, Walker, FVector2D(140, -367));
		if (bCapture)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Controller]
			{
				Controller->SetControlRotation(FRotator(-3, -154, 0));
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(2.f));
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]
			{
				FScreenshotRequest::RequestScreenshot(TEXT("ContinuityVault-ServerAisle"), false, false);
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.5f));
		}
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPFieldInputTest, "TuringPoint.Expedition.FieldDirector",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTPFieldInputTest::RunTest(const FString& Parameters)
{
	ATPExpeditionController* Controller = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (World && World->WorldType == EWorldType::Game)
			Controller = World->GetFirstPlayerController<ATPExpeditionController>();
	}
	if (!TestNotNull(TEXT("Local expedition controller"), Controller) ||
		!TestNotNull(TEXT("Possessed expedition pawn"), Controller->GetPawn().Get())) return false;
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Controller, Widgets, UTPFieldInterface::StaticClass(), true);
	if (!TestEqual(TEXT("One field interface in the game viewport"), Widgets.Num(), 1)) return false;
	auto* Field = CastChecked<UTPFieldInterface>(Widgets[0]);
	if (Field->IsMenuOpen()) Controller->ToggleDirector();
	const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("TPFieldScreenshots"));
	if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("ExpeditionHUD"), true, false);
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Controller]
	{
		Controller->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Gamepad_Special_Right, IE_Pressed, FPlatformTime::Cycles64()));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field, bCapture]
	{
		Controller->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Gamepad_Special_Right, IE_Released, FPlatformTime::Cycles64()));
		TestTrue(TEXT("Controller Menu button opens director"), Field->IsMenuOpen());
		TestTrue(TEXT("Armory shows equipped slots"), HasVisibleLabel(Field->TakeWidget(), TEXT("EQUIPPED SLOTS")));
		if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("ExpeditionDirector"), true, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field, bCapture]
	{
		if (!TestTrue(TEXT("Local player owns Slate focus"), Controller->GetLocalPlayer()->GetSlateUser().IsValid())) return true;
		const auto User = Controller->GetLocalPlayer()->GetSlateUser();
		for (int32 Step = 0; Step < 6; ++Step)
		{
			auto Focus = FSlateApplication::Get().GetUserFocusedWidget(User->GetUserIndex());
			if (Focus && Focus->GetType() == TEXT("SButton") && HasVisibleLabel(Focus.ToSharedRef(), TEXT("Inspect weapon"))) break;
			Press(Controller, EKeys::Gamepad_DPad_Down);
		}
		const auto FocusedButton = FSlateApplication::Get().GetUserFocusedWidget(User->GetUserIndex());
		TestTrue(TEXT("D-pad focuses Inspect weapon"), FocusedButton && FocusedButton->GetType() == TEXT("SButton") && HasVisibleLabel(FocusedButton.ToSharedRef(), TEXT("Inspect weapon")));
		Press(Controller, EKeys::Gamepad_FaceButton_Bottom);
		TestTrue(TEXT("Inspection opens weapon details"), HasVisibleLabel(Field->TakeWidget(), TEXT("WEAPON DETAILS")));
		if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("ExpeditionWeaponDetails"), true, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field]
	{
		Press(Controller, EKeys::Gamepad_FaceButton_Right);
		TestTrue(TEXT("Back returns to equipped slots"), HasVisibleLabel(Field->TakeWidget(), TEXT("EQUIPPED SLOTS")));
		return true;
	}));
	struct FSectionStep { FKey Key; const TCHAR* Section; const TCHAR* VisibleLabel; };
	for (const FSectionStep Step : {
		FSectionStep{EKeys::Right, TEXT("Character"), TEXT("EQUIPMENT LOADOUTS")},
		FSectionStep{EKeys::Gamepad_DPad_Right, TEXT("Inventory"), TEXT("Open vault")},
		FSectionStep{EKeys::Gamepad_DPad_Right, TEXT("Abilities"), TEXT("CLASS CONFIGURATION")}})
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field, Step, bCapture]
		{
			Press(Controller, Step.Key);
			TestTrue(FString::Printf(TEXT("Armory opens %s"), Step.Section), HasVisibleLabel(Field->TakeWidget(), Step.VisibleLabel));
			if (bCapture) FScreenshotRequest::RequestScreenshot(Step.Section, true, false);
			return true;
		}));
		if (bCapture) ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field]
	{
		Press(Controller, EKeys::Gamepad_DPad_Left);
		TestTrue(TEXT("D-pad left returns to Inventory"), HasVisibleLabel(Field->TakeWidget(), TEXT("Open vault")));
		Press(Controller, EKeys::Left);
		TestTrue(TEXT("Left returns to Character"), HasVisibleLabel(Field->TakeWidget(), TEXT("EQUIPMENT LOADOUTS")));
		Press(Controller, EKeys::Escape);
		TestTrue(TEXT("Back returns to Armory equipment"), HasVisibleLabel(Field->TakeWidget(), TEXT("EQUIPPED SLOTS")));
		Press(Controller, EKeys::Gamepad_RightShoulder);
		TestTrue(TEXT("Developer lists the destination picker"), HasVisibleLabel(Field->TakeWidget(), TEXT("Destination Picker")));
		TestFalse(TEXT("Travel controls are nested"), HasVisibleLabel(Field->TakeWidget(), TEXT("Host a shared Transit Exchange")));
		Press(Controller, EKeys::Gamepad_FaceButton_Bottom);
		TestTrue(TEXT("Destination selector is visible"), HasVisibleLabel(Field->TakeWidget(), TEXT("Host a shared Transit Exchange")));
		Press(Controller, EKeys::Gamepad_FaceButton_Right);
		TestFalse(TEXT("Back leaves the picker"), HasVisibleLabel(Field->TakeWidget(), TEXT("Host a shared Transit Exchange")));
		TestTrue(TEXT("Back restores the developer tools"), HasVisibleLabel(Field->TakeWidget(), TEXT("Destination Picker")));
		Press(Controller, EKeys::Gamepad_RightShoulder);
		TestTrue(TEXT("Bumper selects the fireteam roster"), HasVisibleLabel(Field->TakeWidget(), TEXT("YOUR FIRETEAM")));
		Press(Controller, EKeys::Gamepad_FaceButton_Right);
		TestFalse(TEXT("Back button restores gameplay input"), Field->IsMenuOpen());
		Controller->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Tab, IE_Pressed, FPlatformTime::Cycles64()));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.3f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Controller, Field]
	{
		Controller->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Tab, IE_Released, FPlatformTime::Cycles64()));
		TestTrue(TEXT("Tab reopens the armory"), HasVisibleLabel(Field->TakeWidget(), TEXT("EQUIPPED SLOTS")));
		Press(Controller, EKeys::Tab);
		TestFalse(TEXT("Tab closes the armory"), Field->IsMenuOpen());
		return true;
	}));
	// Run from a solo client with a dedicated test hub advertising on its own LAN beacon port.
	// The explicit port prevents activity travel on an unrelated server discovered on the network.
	int32 DedicatedPort = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("TPDiscoveryPort="), DedicatedPort) && Controller->GetNetMode() == NM_Standalone)
	{
		UGameInstance* Game = Controller->GetGameInstance();
		struct FTravelSnapshot { FGuid Team, Item; double Deadline = 0; bool bLaunched = false; };
		auto Snapshot = MakeShared<FTravelSnapshot>();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Game, Snapshot]
		{
			Snapshot->Deadline = FPlatformTime::Seconds() + 35;
			Game->GetSubsystem<UTPSessions>()->Matchmake(TEXT("Hub"));
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Game, Snapshot, DedicatedPort]
		{
			UWorld* World = Game->GetWorld();
			auto* PC = World ? World->GetFirstPlayerController<ATPExpeditionController>() : nullptr;
			auto* State = PC ? PC->GetExpeditionState() : nullptr;
			auto* Director = PC ? PC->GetDirector() : nullptr;
			UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
			UNetConnection* Server = Driver ? Driver->ServerConnection.Get() : nullptr;
			if (Server && PC && !PC->HasAuthority() && Director && State && State->bLeadsFireteam &&
				PC->GetPawn() && !State->Progression->GetProfile().Gear.IsEmpty() && Director->ActivityId == TEXT("Hub"))
			{
				if (!TestTrue(TEXT("LAN discovery joined the expected server"),
					Server->LowLevelGetRemoteAddress(true).EndsWith(FString::Printf(TEXT(":%d"), DedicatedPort)))) return true;
				Snapshot->Team = State->Fireteam;
				Snapshot->Item = State->Progression->GetProfile().Gear[0].InstanceId;
				PC->ServerLaunch(TEXT("Story"), 2);
				Snapshot->bLaunched = true;
				Snapshot->Deadline = FPlatformTime::Seconds() + 45;
				return true;
			}
			if (FPlatformTime::Seconds() < Snapshot->Deadline) return false;
			AddError(TEXT("Timed out joining the advertised hub. ") + Game->GetSubsystem<UTPSessions>()->Status);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Game, Snapshot]
		{
			if (!Snapshot->bLaunched) return true;
			auto* World = Game->GetWorld();
			auto* PC = World ? World->GetFirstPlayerController<ATPExpeditionController>() : nullptr;
			auto* State = PC ? PC->GetExpeditionState() : nullptr;
			auto* Director = PC ? PC->GetDirector() : nullptr;
			if (World && World->GetNetMode() == NM_Client && Director && Director->ActivityId == TEXT("Story") &&
				State && State->bLeadsFireteam && PC->GetPawn() && !State->Progression->GetProfile().Gear.IsEmpty())
			{
				TestEqual(TEXT("Destination retains the selected tier"), Director->Difficulty, 2);
				TestEqual(TEXT("Fireteam is restored after network travel"), State->Fireteam, Snapshot->Team);
				TestEqual(TEXT("Profile reopens with its existing gear"), State->Progression->GetProfile().Gear[0].InstanceId, Snapshot->Item);
				return true;
			}
			if (FPlatformTime::Seconds() < Snapshot->Deadline) return false;
			AddError(TEXT("Client did not return to the fireteam's story instance"));
			return true;
		}));
	}
	return true;
}
#endif
