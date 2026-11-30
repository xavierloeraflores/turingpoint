#include "Operations/TPFieldMenu.h"

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "Operations/TPSessions.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/GameStateBase.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

using namespace TPFieldStyle;

namespace
{
	const TCHAR* Pages[] = {TEXT("Destinations"), TEXT("Fireteam"), TEXT("Character"), TEXT("Inventory"),
		TEXT("Exchange"), TEXT("Journal"), TEXT("Settings")};
	static_assert(UE_ARRAY_COUNT(Pages) == static_cast<int32>(ETPFieldPage::Count));

	TSharedRef<SButton> Button(const FString& Text, TFunction<void()> Run, bool bSelected = false)
	{
		return SNew(SButton).HAlign(HAlign_Fill)
			.ButtonColorAndOpacity(bSelected ? FLinearColor(.11f, .32f, .28f) : Surface)
			.ContentPadding(FMargin(12, 6))
			.OnClicked_Lambda([Run = MoveTemp(Run)] { Run(); return FReply::Handled(); })
			[ Label(Text, 14, bSelected ? Signal : Paper, bSelected) ];
	}
}

void STPFieldMenu::Construct(const FArguments& Args)
{
	Owner = Args._Controller;
	Heading = Label(TEXT(""), 25, Paper, true);
	Summary = Label(TEXT(""), 13, Muted);
	Banner = Label(TEXT(""), 13, Amber, true);
	auto Nav = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Pages); ++Index)
	{
		const auto Tab = static_cast<ETPFieldPage>(Index);
		auto TabButton = Button(Pages[Index], [this, Tab] { SelectPage(Tab); });
		Nav->AddSlot().Padding(0, 0, 3, 3)[ TabButton ];
		Tabs.Add(TabButton);
	}
	auto Close = Button(TEXT("Resume"), [this] { if (Owner.IsValid()) Owner->ToggleDirector(); });
	Nav->AddSlot().Padding(0, 0, 3, 3)[ Close ];
	Tabs.Add(Close);
	ChildSlot
	[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(.005f, .012f, .018f, .78f)).Padding(14)
		.HAlign(HAlign_Center)
		[ SNew(SBox).WidthOverride(910)
			[ Panel(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)[ Label(TEXT("FIELD DIRECTOR"), 13, Signal, true) ]
					+ SHorizontalBox::Slot().AutoWidth()[ Summary.ToSharedRef() ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 7)[ Nav ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[ Heading.ToSharedRef() ]
				+ SVerticalBox::Slot().FillHeight(1)
				[ SAssignNew(Scroll, SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
					+ SScrollBox::Slot()[ SAssignNew(Body, SVerticalBox) ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 5)[ Banner.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Q / E or bumpers   Page     •     ↑ / ↓ or D-pad   Select     •     Enter / A   Use     •     Esc / B   Back"), 12, Muted) ],
				FMargin(18, 12)) ] ] ];
}

UTPProgressionComponent* STPFieldMenu::Progression() const
{
	const auto* State = Owner.IsValid() ? Owner->GetExpeditionState() : nullptr;
	return State ? State->Progression.Get() : nullptr;
}

void STPFieldMenu::Open()
{
	bConfirmDismantle = bConfirmLeave = false;
	Refresh();
	Rebuild(true);
}

void STPFieldMenu::SetNotice(const FString& Message)
{
	LastNotice = Message;
	TArray<FString> Messages;
	if (!Message.IsEmpty()) Messages.Add(Message);
	if (!SessionStatus.IsEmpty() && Message != SessionStatus) Messages.Add(SessionStatus);
	Banner->SetText(FText::FromString(FString::Join(Messages, TEXT("     •     "))));
	Banner->SetVisibility(Messages.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
}

void STPFieldMenu::Refresh()
{
	if (!Owner.IsValid()) return;
	auto* Profile = Progression();
	const int64 CurrentRevision = Profile ? Profile->GetProfile().Revision : 0;
	auto* Sessions = Owner->GetGameInstance()->GetSubsystem<UTPSessions>();
	const FString Status = Sessions ? Sessions->Status : FString();
	if (SessionStatus != Status)
	{
		SessionStatus = Status;
		SetNotice(LastNotice);
	}
	// The roster, leadership and session operation can change without a private profile revision.
	FString Context;
	if (Page == ETPFieldPage::Destinations || Page == ETPFieldPage::Fireteam)
	{
		Context = Sessions && Sessions->IsBusy() ? TEXT("busy") : TEXT("idle");
		if (const auto* Game = Owner->GetWorld()->GetGameState())
		{
			for (const auto& Entry : Game->PlayerArray)
			{
				if (const auto* State = Cast<ATPExpeditionState>(Entry.Get()))
					Context += FString::Printf(TEXT("|%d/%s/%s/%d"), State->GetPlayerId(), *State->GetPlayerName(),
						*State->Fireteam.ToString(), State->bLeadsFireteam);
			}
		}
	}
	if (Revision != CurrentRevision || ContextKey != Context)
	{
		ContextKey = MoveTemp(Context);
		Revision = CurrentRevision;
		Rebuild();
	}
}

void STPFieldMenu::SelectPage(ETPFieldPage NewPage)
{
	Page = NewPage;
	ItemId.Invalidate();
	bConfirmDismantle = bConfirmLeave = false;
	Rebuild(true);
}

TSharedPtr<SWidget> STPFieldMenu::Focused() const
{
	auto* Local = Owner.IsValid() ? Owner->GetLocalPlayer() : nullptr;
	auto User = Local ? Local->GetSlateUser() : nullptr;
	return User ? FSlateApplication::Get().GetUserFocusedWidget(User->GetUserIndex()) : nullptr;
}

void STPFieldMenu::Focus(TSharedPtr<SWidget> Widget)
{
	auto* Local = Owner.IsValid() ? Owner->GetLocalPlayer() : nullptr;
	auto User = Local ? Local->GetSlateUser() : nullptr;
	if (User && Widget.IsValid())
		FSlateApplication::Get().SetUserFocus(User->GetUserIndex(), Widget, EFocusCause::Navigation);
}

void STPFieldMenu::Rebuild(bool bResetScroll)
{
	const auto OldFocus = Focused();
	const auto* OldKey = Actions.FindKey(OldFocus);
	const FString Keep = OldKey ? *OldKey : FString();
	const float Offset = bResetScroll ? 0 : Scroll->GetScrollOffset();
	Actions.Reset();
	ActionOrder.Reset();
	Body->ClearChildren();
	for (int32 I = 0; I < UE_ARRAY_COUNT(Pages); ++I)
		StaticCastSharedPtr<SButton>(Tabs[I])->SetBorderBackgroundColor(I == static_cast<int32>(Page) ?
			FLinearColor(.11f, .32f, .28f) : Surface);
	Heading->SetText(FText::FromString(Pages[static_cast<int32>(Page)]));
	auto* Profile = Progression();
	const bool bReady = Profile && Profile->GetProfile().Revision > 0;
	Summary->SetText(FText::FromString(bReady ? FString::Printf(TEXT("%s   /   Lv %d   /   Power %d"),
		*Name(Profile->GetClassId()), Profile->GetLevel(), Profile->GetPower()) : TEXT("Connecting profile")));
	switch (Page)
	{
	case ETPFieldPage::Destinations: Destinations(); break;
	case ETPFieldPage::Fireteam: Fireteam(); break;
	case ETPFieldPage::Settings: Settings(); break;
	default:
		if (!bReady) Line(TEXT("Waiting for your profile to synchronize."));
		else if (Page == ETPFieldPage::Character) Character();
		else if (Page == ETPFieldPage::Inventory) Inventory();
		else if (Page == ETPFieldPage::Exchange) Exchange();
		else if (Page == ETPFieldPage::Journal) Journal();
		break;
	}
	Scroll->SetScrollOffset(Offset);
	if (!bResetScroll && Tabs.Contains(OldFocus)) return;
	TSharedPtr<SWidget> Target = bResetScroll ? nullptr : Actions.FindRef(Keep);
	if (!Target || !Target->IsEnabled())
	{
		Target.Reset();
		for (const auto& Key : ActionOrder)
		{
			auto Candidate = Actions.FindRef(Key);
			if (Candidate->IsEnabled()) { Target = Candidate; break; }
		}
	}
	Focus(Target ? Target : Tabs[static_cast<int32>(Page)]);
}

bool STPFieldMenu::HandleKey(FKey Key)
{
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (bConfirmDismantle || bConfirmLeave) { bConfirmDismantle = bConfirmLeave = false; Rebuild(); }
		else if (Page == ETPFieldPage::Inventory && ItemId.IsValid()) { ItemId.Invalidate(); Rebuild(true); }
		else if (Owner.IsValid()) Owner->ToggleDirector();
		return true;
	}
	if (Key == EKeys::Tab || Key == EKeys::Gamepad_Special_Right)
	{
		if (Owner.IsValid()) Owner->ToggleDirector();
		return true;
	}
	const bool bPrevious = Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder;
	if (bPrevious || Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder)
	{
		const int32 Count = static_cast<int32>(ETPFieldPage::Count);
		SelectPage(static_cast<ETPFieldPage>((static_cast<int32>(Page) + Count + (bPrevious ? -1 : 1)) % Count));
		return true;
	}
	if (Key == EKeys::PageUp || Key == EKeys::PageDown || Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Gamepad_RightTrigger)
	{
		const bool bForward = Key == EKeys::PageDown || Key == EKeys::Gamepad_RightTrigger;
		const float PageHeight = FMath::Max(60.f, static_cast<float>(Scroll->GetCachedGeometry().GetLocalSize().Y) - 35.f);
		Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + (bForward ? PageHeight : -PageHeight), 0.f, Scroll->GetScrollOffsetOfEnd()));
		return true;
	}
	const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
	if (bUp || Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down)
	{
		TArray<TSharedPtr<SWidget>> Choices;
		for (auto& ActionId : ActionOrder)
		{
			auto Choice = Actions.FindRef(ActionId);
			if (Choice->IsEnabled()) Choices.Add(Choice);
		}
		if (!Choices.IsEmpty())
		{
			int32 Index = Choices.IndexOfByKey(Focused());
			if ((bUp && Index == 0 && Scroll->GetScrollOffset() > 1.f) ||
				(!bUp && Index == Choices.Num() - 1 && Scroll->GetScrollOffset() + 1.f < Scroll->GetScrollOffsetOfEnd()))
			{
				Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + (bUp ? -85.f : 85.f), 0.f, Scroll->GetScrollOffsetOfEnd()));
				return true;
			}
			if (Index == INDEX_NONE) Index = bUp ? Choices.Num() - 1 : 0;
			else Index = (Index + Choices.Num() + (bUp ? -1 : 1)) % Choices.Num();
			Focus(Choices[Index]);
			Scroll->ScrollDescendantIntoView(Choices[Index], false);
		}
		else if (bUp) Scroll->SetScrollOffset(FMath::Max(0.f, Scroll->GetScrollOffset() - 70.f));
		else Scroll->SetScrollOffset(Scroll->GetScrollOffset() + 70.f);
		return true;
	}
	return false;
}

void STPFieldMenu::Section(const FString& Title)
{
	Body->AddSlot().AutoHeight().Padding(0, 12, 0, 4)[ Label(Title, 15, Signal, true) ];
}
void STPFieldMenu::Line(const FString& Value)
{
	if (!Value.IsEmpty()) Body->AddSlot().AutoHeight().Padding(1, 2)[ Label(Value, 14, Muted) ];
}
void STPFieldMenu::Action(const FString& Key, const FString& Caption, TFunction<void()> Run, bool bEnabled, bool bSelected)
{
	auto Widget = Button(Caption, MoveTemp(Run), bSelected);
	Widget->SetEnabled(bEnabled);
	Body->AddSlot().AutoHeight().Padding(0, 1)[ Widget ];
	Actions.Add(Key, Widget);
	ActionOrder.Add(Key);
}
void STPFieldMenu::Request(ETPProfileAction Kind, FName Id, FGuid Instance)
{
	if (auto* Component = Progression()) Component->ServerRequestAction(Kind, Id, Instance);
}
