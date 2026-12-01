#include "Operations/TPFieldMenu.h"
#include "Guardian/TPGuardianCharacter.h"
#include "Brushes/SlateColorBrush.h"

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "Operations/TPSessions.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "World/TPWeather.h"
#include "EngineUtils.h"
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
	const TCHAR* Pages[] = {TEXT("Armory"), TEXT("Developer"), TEXT("Fireteam"), TEXT("Exchange"), TEXT("Journal"), TEXT("Settings")};
	static_assert(UE_ARRAY_COUNT(Pages) == static_cast<int32>(ETPFieldPage::Count));

	const TCHAR* ArmorySections[] = {TEXT("Equipment"), TEXT("Character"), TEXT("Inventory"), TEXT("Abilities")};
	static_assert(UE_ARRAY_COUNT(ArmorySections) == static_cast<int32>(ETPArmorySection::Count));

	const FButtonStyle& FlatButton()
	{
		static const FButtonStyle Style = [] {
			FSlateColorBrush Normal(FLinearColor::White);
			FSlateColorBrush Hover(FLinearColor(.82f, .82f, .82f));
			return FButtonStyle().SetNormal(Normal).SetHovered(Hover).SetPressed(Hover)
				.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		}();
		return Style;
	}

	TSharedRef<SButton> Button(const FString& Text, TFunction<void()> Run, bool bSelected = false, TSharedPtr<SWidget> Content = nullptr)
	{
		return SNew(SButton).PressMethod(EButtonPressMethod::ButtonPress).ButtonStyle(&FlatButton()).HAlign(HAlign_Fill)
			.ButtonColorAndOpacity(bSelected ? Orange : Tile).ContentPadding(FMargin(14, 9))
			.OnClicked_Lambda([Run = MoveTemp(Run)] { Run(); return FReply::Handled(); })
			[ Content ? Content.ToSharedRef() : StaticCastSharedRef<SWidget>(Label(Text, 15, Charcoal)) ];
	}
}

void STPFieldMenu::Construct(const FArguments& Args)
{
	Owner = Args._Controller;
	Heading = Label(TEXT(""), 54, Charcoal);
	Register = Caption(TEXT(""));
	Summary = Caption(TEXT(""), Stock);
	Banner = Label(TEXT(""), 13, Charcoal, true);
	auto Nav = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Pages); ++Index)
	{
		const auto Tab = static_cast<ETPFieldPage>(Index);
		auto TabButton = SNew(SButton).PressMethod(EButtonPressMethod::ButtonPress).ButtonStyle(&FlatButton()).ButtonColorAndOpacity(Charcoal)
			.ContentPadding(FMargin(9, 7)).OnClicked_Lambda([this, Tab] { SelectPage(Tab); return FReply::Handled(); })
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Caption(Pages[Index], Stock) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
				[ SNew(SBox).HeightOverride(3)[ SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor_Lambda([this, Tab] { return Page == Tab ? Orange : Charcoal; }) ] ] ];
		Nav->AddSlot()[ TabButton ];
		Tabs.Add(TabButton);
	}
	auto ArmoryNav = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 3))
		.Visibility_Lambda([this] { return Page == ETPFieldPage::Armory ? EVisibility::Visible : EVisibility::Collapsed; });
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ArmorySections); ++Index)
	{
		const auto Section = static_cast<ETPArmorySection>(Index);
		auto SectionButton = SNew(SButton).ButtonStyle(&FlatButton()).PressMethod(EButtonPressMethod::ButtonPress)
			.ContentPadding(FMargin(15, 6))
			.ButtonColorAndOpacity_Lambda([this, Section] { return Section == ArmorySection ? Charcoal : Tile; })
			.OnClicked_Lambda([this, Section] { SelectArmorySection(Section); return FReply::Handled(); })
			[ SNew(STextBlock).Text(FText::FromString(ArmorySections[Index])).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
				.ColorAndOpacity_Lambda([this, Section] { return FSlateColor(Section == ArmorySection ? Stock : Charcoal); }) ];
		ArmoryNav->AddSlot()[ SectionButton ];
		Tabs.Add(SectionButton);
	}
	ArmoryNav->AddSlot().VAlign(VAlign_Center).Padding(8, 0)[ Caption(TEXT("Left / Right")) ];
	ManageItems = Button(TEXT("Manage items"), [this] { SelectArmorySection(ETPArmorySection::Inventory); });
	auto Close = Button(TEXT("[ TAB ]   Close"), [this] { if (Owner.IsValid()) Owner->ToggleDirector(); });
	Tabs.Add(Close);
	ChildSlot[ Fill(Stock, SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ Fill(Charcoal, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[ Caption(TEXT("//  TURING POINT"), Orange) ]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Nav ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Summary.ToSharedRef() ], FMargin(44, 15)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 14, 44, 0)[ Register.ToSharedRef() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 1, 44, 9)[ Heading.ToSharedRef() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 0)[ Rule(Charcoal) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 0)[ ArmoryNav ]
		+ SVerticalBox::Slot().FillHeight(1).Padding(44, 12)[ SAssignNew(Scroll, SScrollBox)
			.ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll)
			+ SScrollBox::Slot()[ SAssignNew(Body, SVerticalBox) ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 0)[ Banner.ToSharedRef() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 0)[ Rule(Charcoal) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(44, 7)[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Caption(TEXT("Q / E   Page      Up / Down   Select      Enter   Use      Esc   Back")) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ ManageItems.ToSharedRef() ]
			+ SHorizontalBox::Slot().AutoWidth()[ Close ] ]) ];
}

UTPProgressionComponent* STPFieldMenu::Progression() const
{
	const auto* State = Owner.IsValid() ? Owner->GetExpeditionState() : nullptr;
	return State ? State->Progression.Get() : nullptr;
}

void STPFieldMenu::Open()
{
	bConfirmDismantle = bConfirmLeave = false;
	Page = ETPFieldPage::Armory;
	ArmorySection = ETPArmorySection::Equipment;
	bWeaponDetails = false;
	bDestinationPicker = false;
	const auto* Guardian = Owner.IsValid() ? Cast<ATPGuardianCharacter>(Owner->GetPawn()) : nullptr;
	SelectedSlot = Guardian ? Guardian->GetGuardianHUDState().ActiveSlot : 0;
	Refresh(true);
}

void STPFieldMenu::Close()
{
	Body->ClearChildren();
	Actions.Reset();
	ActionOrder.Reset();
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

void STPFieldMenu::Refresh(bool bResetScroll)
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
	if (Page == ETPFieldPage::Armory && ArmorySection == ETPArmorySection::Equipment)
	{
		if (const auto* Guardian = Cast<ATPGuardianCharacter>(Owner->GetPawn()))
		{
			Context = Guardian->GetPathName();
			for (const auto& Slot : Guardian->GetWeaponSlots())
				Context += FString::Printf(TEXT("|%s/%d/%d/%d/%d/%g/%g"), *Slot.WeaponId.ToString(), Slot.Upgrade,
					int32(Slot.Rarity), int32(Slot.Perk), int32(Slot.Attachment), Slot.DamageMultiplier, Slot.ReloadMultiplier);
		}
	}
	if (bDestinationPicker || Page == ETPFieldPage::Fireteam)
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
	if (bResetScroll || Revision != CurrentRevision || ContextKey != Context)
	{
		ContextKey = MoveTemp(Context);
		Revision = CurrentRevision;
		Rebuild(bResetScroll);
	}
}

void STPFieldMenu::SelectPage(ETPFieldPage NewPage)
{
	Page = NewPage;
	SelectArmorySection(ETPArmorySection::Equipment);
}

void STPFieldMenu::SelectArmorySection(ETPArmorySection Section)
{
	ArmorySection = Section;
	bWeaponDetails = false;
	bDestinationPicker = false;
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
	ManageItems->SetVisibility(Page == ETPFieldPage::Armory && ArmorySection == ETPArmorySection::Equipment && !bWeaponDetails ? EVisibility::Visible : EVisibility::Collapsed);
	Register->SetText(FText::FromString(Page == ETPFieldPage::Armory ?
		(bWeaponDetails ? TEXT("WEAPON DETAILS") : TEXT("ARMORY")) : TEXT("FIELD DIRECTOR")));
	const TCHAR* Title = Page == ETPFieldPage::Armory ? ArmorySections[static_cast<int32>(ArmorySection)] : Pages[static_cast<int32>(Page)];
	Heading->SetText(FText::FromString(bDestinationPicker ? TEXT("Destination Picker") : Title));
	auto* Profile = Progression();
	const bool bReady = Profile && Profile->GetProfile().Revision > 0;
	Summary->SetText(FText::FromString(bReady ? FString::Printf(TEXT("%s   /   Lv %d   /   Power %d"),
		*Name(Profile->GetClassId()), Profile->GetLevel(), Profile->GetPower()) : TEXT("Connecting profile")));
	switch (Page)
	{
	case ETPFieldPage::Developer:
		if (bDestinationPicker)
		{
			Destinations();
			Action(TEXT("developer/back"), TEXT("Back to Developer"), [this] { SelectPage(ETPFieldPage::Developer); });
		}
		else
		{
			Action(TEXT("developer/destinations"), TEXT("Destination Picker"), [this] { bDestinationPicker = true; Refresh(true); });
			TActorIterator<ATPWeather> Weather(Owner->GetWorld());
			if (Weather && Owner->HasAuthority())
			{
				Section(TEXT("Weather"));
				for (int32 I = 0; I <= int32(ETPWeather::Snow); ++I)
				{
					const ETPWeather Preset = static_cast<ETPWeather>(I);
					const FString Name = StaticEnum<ETPWeather>()->GetNameStringByValue(I);
					Action(TEXT("weather/") + Name, Name, [this, Sky = TWeakObjectPtr<ATPWeather>(*Weather), Preset]
					{
						if (Sky.IsValid()) Sky->SetWeather(Preset);
						Rebuild();
					}, true, Weather->Preset == Preset);
				}
			}
		}
		break;
	case ETPFieldPage::Fireteam: Fireteam(); break;
	case ETPFieldPage::Armory:
		if (ArmorySection == ETPArmorySection::Equipment) Armory();
		else if (!bReady) Line(TEXT("Waiting for your profile to synchronize."));
		else if (ArmorySection == ETPArmorySection::Character) Character();
		else if (ArmorySection == ETPArmorySection::Inventory) Inventory();
		else if (ArmorySection == ETPArmorySection::Abilities) Abilities();
		break;
	case ETPFieldPage::Settings: Settings(); break;
	default:
		if (!bReady) Line(TEXT("Waiting for your profile to synchronize."));
		else if (Page == ETPFieldPage::Exchange) Exchange();
		else if (Page == ETPFieldPage::Journal) Journal();
		break;
	}
	// Measure new rows before focus navigation or a paint in this same frame.
	Body->SlatePrepass(GetCachedGeometry().Scale);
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
		if (bDestinationPicker) SelectPage(ETPFieldPage::Developer);
		else if (bWeaponDetails) { bWeaponDetails = false; Rebuild(true); }
		else if (bConfirmDismantle || bConfirmLeave) { bConfirmDismantle = bConfirmLeave = false; Rebuild(); }
		else if (Page == ETPFieldPage::Armory && ArmorySection == ETPArmorySection::Inventory && ItemId.IsValid()) { ItemId.Invalidate(); Rebuild(true); }
		else if (Page == ETPFieldPage::Armory && ArmorySection != ETPArmorySection::Equipment) SelectArmorySection(ETPArmorySection::Equipment);
		else if (Owner.IsValid()) Owner->ToggleDirector();
		return true;
	}
	if (Key == EKeys::Tab || Key == EKeys::Gamepad_Special_Right)
	{
		if (Owner.IsValid()) Owner->ToggleDirector();
		return true;
	}
	const bool bLeft = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
	if (Page == ETPFieldPage::Armory && (bLeft || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right))
	{
		const int32 Count = static_cast<int32>(ETPArmorySection::Count);
		SelectArmorySection(static_cast<ETPArmorySection>((static_cast<int32>(ArmorySection) + Count + (bLeft ? -1 : 1)) % Count));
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
	Body->AddSlot().AutoHeight().Padding(0, 12, 0, 4)[ Caption(Title) ];
}
void STPFieldMenu::Line(const FString& Value)
{
	if (!Value.IsEmpty()) Body->AddSlot().AutoHeight().Padding(1, 2)[ Label(Value, 14, Charcoal) ];
}
void STPFieldMenu::Action(const FString& Key, const FString& Caption, TFunction<void()> Run, bool bEnabled, bool bSelected)
{
	auto Widget = Control(Key, Caption, MoveTemp(Run), bSelected);
	Widget->SetEnabled(bEnabled);
	Body->AddSlot().AutoHeight().Padding(0, 1)[ Widget ];
}
TSharedRef<SWidget> STPFieldMenu::Control(const FString& Key, const FString& Caption, TFunction<void()> Run, bool bSelected, TSharedPtr<SWidget> Content)
{
	auto Widget = Button(Caption, MoveTemp(Run), bSelected, Content);
	Actions.Add(Key, Widget);
	ActionOrder.Add(Key);
	return Widget;
}
void STPFieldMenu::Request(ETPProfileAction Kind, FName Id, FGuid Instance)
{
	if (auto* Component = Progression()) Component->ServerRequestAction(Kind, Id, Instance);
}
