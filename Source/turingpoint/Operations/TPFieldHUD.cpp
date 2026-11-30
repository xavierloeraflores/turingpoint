#include "Operations/TPFieldHUD.h"

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "World/TPActivityDirector.h"
#include "World/TPEncounterEnemy.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

using namespace TPFieldStyle;

namespace
{
	constexpr double RadarRange = 3500.;
	enum class EContact { Hostile, Ally, Objective };
	struct FContact
	{
		FVector2D Offset;
		EContact Type;
	};

	void Stroke(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry,
		const TArray<FVector2D>& Points, FLinearColor Color, float Width = 1.5f)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, Color, true, Width);
	}

	void SetText(const TSharedPtr<STextBlock>& LabelWidget, const FString& Value)
	{
		if (LabelWidget->GetText().ToString() != Value)
			LabelWidget->SetText(FText::FromString(Value));
	}

	TSharedRef<SProgressBar> Meter(FLinearColor Tint)
	{
		return SNew(SProgressBar).Percent(0.f).FillColorAndOpacity(Tint);
	}
}

class STPFieldRadar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldRadar) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}

	void Update(ATPExpeditionController& PC, ATPActivityDirector* Director)
	{
		Contacts.Reset();
		const APawn* Self = PC.GetPawn();
		if (Self)
		{
			const FRotator Heading(0, PC.GetControlRotation().Yaw, 0);
			auto Plot = [&](FVector Where, EContact Type)
			{
				const FVector Local = Heading.UnrotateVector(Where - Self->GetActorLocation());
				const FVector2D Offset(Local.Y / RadarRange, -Local.X / RadarRange);
				if (Type == EContact::Objective || Offset.SizeSquared() <= 1.)
					Contacts.Add({Offset.GetClampedToMaxSize(1.), Type});
			};
			for (TActorIterator<ATPEncounterEnemy> It(PC.GetWorld()); It; ++It)
				if (It->Health > 0) Plot(It->GetActorLocation(), EContact::Hostile);

			const int32 Team = Director ? Director->GetPlayerTeam(&PC) : INDEX_NONE;
			if (const auto* Game = PC.GetWorld()->GetGameState())
			{
				for (const auto& Other : Game->PlayerArray)
				{
					const auto* Pawn = Other ? Cast<ATPGuardianCharacter>(Other->GetPawn()) : nullptr;
					if (!Pawn || Pawn == Self || Pawn->IsDowned()) continue;
					const int32 OtherTeam = Director ? Director->GetTeamForPlayerState(Other.Get()) : INDEX_NONE;
					const bool bOpponent = Team != INDEX_NONE && OtherTeam != INDEX_NONE && Team != OtherTeam;
					Plot(Pawn->GetActorLocation(), bOpponent ? EContact::Hostile : EContact::Ally);
				}
			}
			if (Director && !Director->ActivityId.IsNone() && !Director->bActivityComplete)
				Plot(Director->ObjectiveLocation, EContact::Objective);
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return {94, 94}; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D Centre = Geo.GetLocalSize() * .5;
		const double Radius = FMath::Max(1., FMath::Min(Centre.X, Centre.Y) - 6.);
		for (double Scale : {.5, 1.})
		{
			TArray<FVector2D> Ring;
			for (int32 I = 0; I <= 40; ++I)
			{
				const double A = UE_TWO_PI * I / 40.;
				Ring.Add(Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius * Scale);
			}
			Stroke(Out, Layer, Geo, Ring, FLinearColor(.24f, .38f, .40f), 1);
		}
		Stroke(Out, Layer, Geo, {Centre + FVector2D(-3, 3), Centre + FVector2D(0, -4), Centre + FVector2D(3, 3)}, Paper, 2);
		for (const auto& Contact : Contacts)
		{
			const FVector2D P = Centre + Contact.Offset * Radius;
			if (Contact.Type == EContact::Hostile)
				Stroke(Out, Layer + 1, Geo, {P + FVector2D(-3, 2), P + FVector2D(0, -3), P + FVector2D(3, 2), P + FVector2D(-3, 2)}, Alert, 2);
			else if (Contact.Type == EContact::Ally)
				Stroke(Out, Layer + 1, Geo, {P + FVector2D(-2, 0), P + FVector2D(2, 0)}, Signal, 4);
			else
				Stroke(Out, Layer + 2, Geo, {P + FVector2D(0, -5), P + FVector2D(5, 0), P + FVector2D(0, 5),
					P + FVector2D(-5, 0), P + FVector2D(0, -5)}, Amber, 2);
		}
		return Layer + 2;
	}
private:
	TArray<FContact> Contacts;
};

class STPFieldReticle : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldReticle) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	void Update(bool bInAim, bool bInHit, bool bInCritical)
	{
		Aim = bInAim;
		Hit = bInHit;
		Critical = bInCritical;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return {48, 48}; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D C = Geo.GetLocalSize() * .5;
		const double Gap = Aim ? 2. : 5.;
		for (const FVector2D V : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
		{
			const TArray<FVector2D> Segment = {C + V * Gap, C + V * (Gap + 4.)};
			Stroke(Out, Layer, Geo, Segment, Ink, 3.5f);
			Stroke(Out, Layer + 1, Geo, Segment, Paper, 1.5f);
		}
		if (Hit)
		{
			for (const FVector2D V : {FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1)})
				Stroke(Out, Layer + 2, Geo, {C + V * 6., C + V * (Critical ? 15. : 10.)}, Critical ? Amber : Paper, 2.5f);
		}
		return Layer + 2;
	}
private:
	bool Aim = false, Hit = false, Critical = false;
};

void STPFieldHUD::Construct(const FArguments&)
{
	SetVisibility(EVisibility::HitTestInvisible);
	Location = Label(TEXT("Acquiring signal"), 16, Signal, true);
	Objective = Label(TEXT(""), 14);
	ObjectiveDetail = Label(TEXT(""), 12, Amber, true);
	VitalText = Label(TEXT("Health"), 12, Paper, true);
	ShieldText = Label(TEXT("Shield"), 12, Signal, true);
	Health = Meter(Paper);
	Shield = Meter(Signal);
	Weapon = Label(TEXT(""), 13, Signal, true);
	Ammo = Label(TEXT(""), 23, Paper, true);
	Notice = Label(TEXT(""), 15, Amber, true);
	AlertText = Label(TEXT(""), 16, Amber, true);
	Notice->SetJustification(ETextJustify::Center);
	AlertText->SetJustification(ETextJustify::Center);
	auto Skills = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto Ability = Label(TEXT(""), 12, Signal, true);
		Abilities.Add(Ability);
		Skills->AddSlot().Padding(0, 0, 14, 2)[Ability];
	}

	ChildSlot.Padding(18)[ SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		[ SNew(SBox).MaxDesiredWidth(470)
			[ Panel(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SAssignNew(Radar, STPFieldRadar) ]
				+ SHorizontalBox::Slot().FillWidth(1).Padding(12, 0, 0, 0).VAlign(VAlign_Center)
				[ SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ Location.ToSharedRef() ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ Objective.ToSharedRef() ]
					+ SVerticalBox::Slot().AutoHeight()[ ObjectiveDetail.ToSharedRef() ] ]) ] ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ SAssignNew(Reticle, STPFieldReticle) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 100, 0, 0)
		[ AlertText.ToSharedRef() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 116)
		[ SNew(SBox).MaxDesiredWidth(460)[ Notice.ToSharedRef() ] ]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.7f).HAlign(HAlign_Left).VAlign(VAlign_Bottom)
			[ SNew(SBox).WidthOverride(430)[ Panel(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ ShieldText.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(6)[ Shield.ToSharedRef() ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[ VitalText.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(6)[ Health.ToSharedRef() ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)[ Skills ]) ] ]
			+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(8, 0, 0, 0)
			[ Panel(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Weapon.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ Ammo.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Interact   E / D-pad right"), 12, Muted) ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Director   Tab / Menu"), 12, Muted) ]) ] ]
	];
}

void STPFieldHUD::SetNotice(const FString& Message) { SetText(Notice, Message); }

void STPFieldHUD::Refresh(ATPExpeditionController& PC, ATPActivityDirector* Director)
{
	const auto* Guardian = Cast<ATPGuardianCharacter>(PC.GetPawn());
	const auto State = Guardian ? Guardian->GetGuardianHUDState() : FTPGuardianHUDState();
	const float Now = PC.GetWorld()->GetTimeSeconds();
	const float Vital = State.Health + State.Shield;
	if (LastPawn == Guardian && Vital < PreviousVital - .1f) HurtUntil = Now + .8f;
	if (LastPawn != Guardian) HurtUntil = -1;
	LastPawn = PC.GetPawn();
	PreviousVital = Vital;

	Radar->Update(PC, Director);
	const bool bHit = Now - State.LastHitTime < .35f;
	Reticle->SetVisibility(Guardian && !State.bDowned ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	Reticle->Update(State.bAiming, bHit, State.bLastHitCritical);
	const FString AlertMessage = State.bDowned ? TEXT("DOWNED  /  Returning to checkpoint") :
		Now < HurtUntil ? TEXT("Taking damage") : bHit && State.bLastHitCritical ? TEXT("Critical hit") : TEXT("");
	SetText(AlertText, AlertMessage);
	AlertText->SetColorAndOpacity(Now < HurtUntil || State.bDowned ? Alert : Amber);
	Health->SetPercent(State.MaxHealth > 0 ? State.Health / State.MaxHealth : 0.f);
	Shield->SetPercent(State.MaxShield > 0 ? State.Shield / State.MaxShield : 0.f);
	SetText(VitalText, FString::Printf(TEXT("HEALTH   %.0f / %.0f"), State.Health, State.MaxHealth));
	SetText(ShieldText, FString::Printf(TEXT("SHIELD   %.0f / %.0f"), State.Shield, State.MaxShield));
	SetText(Weapon, FString::Printf(TEXT("%02d   %s"), State.ActiveSlot + 1, *Name(State.WeaponId)));
	SetText(Ammo, State.bReloading ? TEXT("Reloading") : FString::Printf(TEXT("%d / %d"), State.Magazine, State.Reserve));
	const TCHAR* Names[] = {TEXT("Melee"), TEXT("Grenade"), TEXT("Class"), TEXT("Ultimate")};
	for (int32 Index = 0; Index < Abilities.Num(); ++Index)
	{
		const auto Slot = static_cast<ETPAbilitySlot>(Index);
		const bool bUnlocked = Guardian && Guardian->IsAbilityUnlocked(Slot);
		const float Time = bUnlocked ? Guardian->GetAbilityCooldownRemaining(Slot) : 0;
		const FString StateText = !bUnlocked ? TEXT("locked") : Time > 0 ?
			FString::Printf(TEXT("%ds"), FMath::CeilToInt(Time)) : TEXT("ready");
		SetText(Abilities[Index], FString::Printf(TEXT("%s  %s"), Names[Index], *StateText));
		Abilities[Index]->SetColorAndOpacity(!bUnlocked || Time > 0 ? Muted : Signal);
	}

	SetText(Location, Director ? ATPActivityDirector::GetActivityDisplayName(Director->ActivityId) : TEXT("Acquiring signal"));
	SetText(Objective, Director ? Director->ObjectiveText : FString());
	TArray<FString> Detail;
	if (Director)
	{
		if (Director->bActivityComplete) Detail.Add(TEXT("Complete"));
		else if (Guardian)
			Detail.Add(FString::Printf(TEXT("%.0f m"), FVector::Dist(Guardian->GetActorLocation(), Director->ObjectiveLocation) / 100.));
		if (Director->ObjectiveTarget > 0)
			Detail.Add(FString::Printf(TEXT("%d / %d"), Director->ObjectiveProgress, Director->ObjectiveTarget));
		if (Director->Deadline > 0 && !Director->bActivityComplete)
		{
			if (const auto* GS = PC.GetWorld()->GetGameState())
			{
				const int32 Left = FMath::Max(0, FMath::CeilToInt(Director->Deadline - GS->GetServerWorldTimeSeconds()));
				Detail.Add(FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60));
			}
		}
		const int32 Team = Director->GetPlayerTeam(&PC);
		if (Team != INDEX_NONE) Detail.Add(Team == 0 ? TEXT("Team Blue") : TEXT("Team Amber"));
	}
	SetText(ObjectiveDetail, FString::Join(Detail, TEXT("   /   ")));
}
