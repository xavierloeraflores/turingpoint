#include "Operations/TPFieldInterface.h"
#include "Operations/TPExpedition.h"
#include "Operations/TPFieldHUD.h"
#include "Operations/TPFieldMenu.h"
#include "Operations/TPFieldStyle.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SSafeZone.h"
#include "Widgets/SOverlay.h"

TSharedRef<SWidget> UTPFieldInterface::RebuildWidget()
{
	SetIsFocusable(true);
	auto Root = SNew(SSafeZone)
	[ SAssignNew(Scaler, SDPIScaler)
		[ SNew(SOverlay)
			+ SOverlay::Slot()[ SAssignNew(HUD, STPFieldHUD) ]
			+ SOverlay::Slot()[ SAssignNew(Menu, STPFieldMenu).Controller(GetOwningPlayer<ATPExpeditionController>()) ] ] ];
	Menu->SetVisibility(bMenuOpen ? EVisibility::Visible : EVisibility::Collapsed);
	HUD->SetVisibility(bMenuOpen ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	return Root;
}

void UTPFieldInterface::ReleaseSlateResources(bool bReleaseChildren)
{
	if (BoundProgression.IsValid()) BoundProgression->OnActionResult.RemoveDynamic(this, &ThisClass::ActionResult);
	BoundProgression.Reset();
	Director.Reset();
	HUD.Reset();
	Menu.Reset();
	Scaler.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UTPFieldInterface::SetMenuOpen(bool bOpen)
{
	auto* PC = GetOwningPlayer<ATPExpeditionController>();
	if (!PC || !Menu || !HUD || bOpen == bMenuOpen) return;
	bMenuOpen = bOpen;
	Menu->SetVisibility(bOpen ? EVisibility::Visible : EVisibility::Collapsed);
	HUD->SetVisibility(bOpen ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	PC->bShowMouseCursor = bOpen;
	if (bOpen)
	{
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(PC, this, EMouseLockMode::DoNotLock, true);
		Menu->Open();
	}
	else
	{
		Menu->Close();
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC, true);
	}
	SampleDelay = 0;
}

FReply UTPFieldInterface::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key)
{
	if (bMenuOpen && Menu && Menu->HandleKey(Key.GetKey())) return FReply::Handled();
	return Super::NativeOnPreviewKeyDown(Geometry, Key);
}

void UTPFieldInterface::DisplayNotice(const FString& Message)
{
	if (HUD) HUD->SetNotice(Message);
	if (Menu) Menu->SetNotice(Message);
	NoticeExpires = Message.IsEmpty() ? 0. : FPlatformTime::Seconds() + 8.;
}

void UTPFieldInterface::ActionResult(ETPProfileAction Action, bool bSuccess)
{
	const FString Label = StaticEnum<ETPProfileAction>()->GetDisplayNameTextByValue(static_cast<int64>(Action)).ToString();
	DisplayNotice(Label + (bSuccess ? TEXT("   /   Complete") : TEXT("   /   Request declined. Check requirements and try again.")));
}

void UTPFieldInterface::UpdateProfileFeedback(const UTPProgressionComponent& Progression)
{
	const auto& Profile = Progression.GetProfile();
	if (Profile.Revision == LastProfileRevision) return;
	if (LastProfileRevision > 0)
	{
		if (!Profile.DialogueId.IsNone() && Profile.DialogueId != LastDialogue)
		{
			SetMenuOpen(true);
			Menu->SelectPage(ETPFieldPage::Journal);
		}
		else if (!bMenuOpen)
		{
			TArray<FString> Awards;
			if (Profile.Experience > LastXP)
				Awards.Add(FString::Printf(TEXT("+%d XP"), Profile.Experience - LastXP));
			if (Profile.Gear.Num() > LastGearCount)
				Awards.Add(TEXT("Recovered   /   ") + TPFieldStyle::Name(Profile.Gear.Last().DefinitionId));
			if (Profile.Lore.Num() > LastLoreCount)
				Awards.Add(TEXT("New dispatch in Journal"));
			if (!Awards.IsEmpty()) DisplayNotice(FString::Join(Awards, TEXT("     •     ")));
		}
	}
	LastProfileRevision = Profile.Revision;
	LastXP = Profile.Experience;
	LastGearCount = Profile.Gear.Num();
	LastLoreCount = Profile.Lore.Num();
	LastDialogue = Profile.DialogueId;
}

void UTPFieldInterface::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	SampleDelay -= DeltaTime;
	if (SampleDelay > 0) return;
	SampleDelay = .10f;
	auto* PC = GetOwningPlayer<ATPExpeditionController>();
	if (!PC || !HUD || !Menu || !Scaler) return;

	const auto Size = Geometry.GetLocalSize();
	// Keep the director usable in narrow split-screen views; the body scrolls independently.
	const float WidthLimit = FMath::Max(.25f, static_cast<float>(Size.X / (bMenuOpen ? 1440.f : 620.f)));
	const float HeightLimit = FMath::Max(.25f, static_cast<float>(Size.Y / (bMenuOpen ? 800.f : 430.f)));
	Scaler->SetDPIScale(FMath::Min3(PC->InterfaceScale, WidthLimit, HeightLimit));
	auto* State = PC->GetExpeditionState();
	auto* Progression = State ? State->Progression.Get() : nullptr;
	if (BoundProgression.Get() != Progression)
	{
		if (BoundProgression.IsValid()) BoundProgression->OnActionResult.RemoveDynamic(this, &ThisClass::ActionResult);
		BoundProgression = Progression;
		LastProfileRevision = 0;
		if (Progression) Progression->OnActionResult.AddUniqueDynamic(this, &ThisClass::ActionResult);
	}
	if (Progression) UpdateProfileFeedback(*Progression);
	if (!PC->Notice.IsEmpty())
	{
		DisplayNotice(PC->Notice);
		PC->Notice.Reset();
	}
	else if (NoticeExpires > 0 && FPlatformTime::Seconds() >= NoticeExpires) DisplayNotice(FString());

	if (bMenuOpen) Menu->Refresh();
	else
	{
		if (!Director.IsValid()) Director = PC->GetDirector();
		HUD->Refresh(*PC, Director.Get());
	}
}
