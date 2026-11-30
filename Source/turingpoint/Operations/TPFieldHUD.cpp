#include "Operations/TPFieldHUD.h"

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "World/TPActivityDirector.h"
#include "World/TPEncounterEnemy.h"
#include "Enemies/RevenantEnemy.h"
#include "Variant_Shooter/AI/ShooterDrone.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Operations/TPWeaponIcon.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Images/SImage.h"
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
		static const FProgressBarStyle Style = FProgressBarStyle()
			.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(0,0,0,.48f), 1.f))
			.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 1.f))
			.SetEnableFillAnimation(false);
		return SNew(SProgressBar).Style(&Style).BorderPadding(FVector2D::ZeroVector).Percent(0.f).FillColorAndOpacity(Tint);
	}
}

class STPFieldCompass : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldCompass) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	void Update(float InYaw) { Yaw = InYaw; Invalidate(EInvalidateWidgetReason::Paint); }
	virtual FVector2D ComputeDesiredSize(float) const override { return {370,32}; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		static const TCHAR* Directions[] = {TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
		const auto Font = FCoreStyle::GetDefaultFontStyle("Bold", 10);
		const double Center = Geo.GetLocalSize().X * .5;
		const int32 Middle = FMath::RoundToInt(Yaw / 5.f);
		for (int32 Tick = Middle - 12; Tick <= Middle + 12; ++Tick)
		{
			const int32 Degrees = (Tick * 5 % 360 + 360) % 360;
			const float X = Center + (Tick * 5 - Yaw) * 3;
			if (X < 12 || X > 2 * Center - 12) continue;
			const bool Major = Degrees % 15 == 0;
			Stroke(Out,Layer,Geo,{{X,2},{X,Major ? 8. : 5.}},Paper,1);
			if (!Major) continue;
			const FString Value = Degrees % 45 == 0 ? FString(Directions[Degrees / 45]) : FString::FromInt(Degrees);
			const FVector2f P(X - Value.Len() * 3.8f,9.f);
			FSlateDrawElement::MakeText(Out,Layer,Geo.ToPaintGeometry(FVector2f(32,18),FSlateLayoutTransform(P + FVector2f(1,1))),Value,Font,ESlateDrawEffect::None,Ink);
			FSlateDrawElement::MakeText(Out,Layer+1,Geo.ToPaintGeometry(FVector2f(32,18),FSlateLayoutTransform(P)),Value,Font,ESlateDrawEffect::None,Paper);
		}
		Stroke(Out,Layer+1,Geo,{{Center-2,0},{Center,3},{Center+2,0}},Amber,2);
		return Layer+1;
	}
private:
	float Yaw = 0;
};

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
			if (Director && Director->Destination == ETPDestination::ArcticOutpost)
			{
				for (TActorIterator<ARevenantEnemy> It(PC.GetWorld()); It; ++It)
					if (!It->IsDefeated()) Plot(It->GetActorLocation(), EContact::Hostile);
				for (TActorIterator<AShooterDrone> It(PC.GetWorld()); It; ++It)
					Plot(It->GetActorLocation(), EContact::Hostile);
			}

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
			if (Director && Director->Destination != ETPDestination::ArcticOutpost && !Director->ActivityId.IsNone() && !Director->bActivityComplete)
				Plot(Director->ObjectiveLocation, EContact::Objective);
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return {112, 112}; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FVector2D Centre = Geo.GetLocalSize() * .5;
		const double Radius = FMath::Max(1., FMath::Min(Centre.X, Centre.Y) - 6.);
		static const FSlateRoundedBoxBrush Disc(FLinearColor::White);
		FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2f(Radius*2,Radius*2),
			FSlateLayoutTransform(FVector2f(Centre.X-Radius,Centre.Y-Radius))), &Disc, ESlateDrawEffect::None, FLinearColor(.014f,.019f,.022f,.64f));
		++Layer;
		for (double Scale : {.5, 1.})
		{
			TArray<FVector2D> Ring;
			for (int32 I = 0; I <= 40; ++I)
			{
				const double A = UE_TWO_PI * I / 40.;
				Ring.Add(Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius * Scale);
			}
			Stroke(Out, Layer, Geo, Ring, FLinearColor(1, 1, 1, Scale == 1. ? .65f : .13f), 1);
		}
		Stroke(Out, Layer, Geo, {Centre + FVector2D(-3, 3), Centre + FVector2D(0, -4), Centre + FVector2D(3, 3)}, Amber, 2);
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
	auto FieldLabel = [](int32 Size, FLinearColor Color = Paper, bool Bold = false)
	{
		auto Text = Label(TEXT(""), Size, Color, Bold);
		Text->SetAutoWrapText(false);
		Text->SetShadowOffset(FVector2D(1,1));
		Text->SetShadowColorAndOpacity(Ink);
		return Text;
	};
	Location = FieldLabel(12,Paper,true);
	Objective = FieldLabel(12);
	Objective->SetAutoWrapText(true);
	ObjectiveDetail = FieldLabel(10,Amber);
	VitalText = FieldLabel(17,Paper,true);
	ShieldText = FieldLabel(11);
	Health = Meter(Paper);
	Shield = Meter(FLinearColor(.58f,.78f,.87f));
	Weapon = FieldLabel(10);
	Ammo = FieldLabel(25,Paper,true);
	Reserve = FieldLabel(12);
	Notice = FieldLabel(15,Amber,true);
	AlertText = FieldLabel(15,Amber,true);
	ActionText = FieldLabel(13,Paper,true);
	auto Skills = SNew(SHorizontalBox);
	const TCHAR* Names[] = {TEXT("Melee"),TEXT("Grenade"),TEXT("Class"),TEXT("Ultimate")};
	const TCHAR* Keys[] = {TEXT("V"),TEXT("G"),TEXT("Q"),TEXT("X")};
	const FLinearColor Glass(.015f,.019f,.022f,.52f);
	for (int32 I = 0; I < 4; ++I)
	{
		const FString File = FPaths::ProjectContentDir() / TEXT("Slate/Field") / (FString(Names[I]) + TEXT(".png"));
		const auto Icon = MakeShared<FSlateDynamicImageBrush>(FName(*File), FVector2D(24,24));
		AbilityIcons.Add(Icon);
		auto Status = FieldLabel(11,Paper,true);
		Abilities.Add(Status);
		TSharedPtr<SImage> Glyph;
		auto TileWidget = Fill(Glass,SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(Names[I],10) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,2)[ SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center)[ SAssignNew(Glyph,SImage).Image(&Icon.Get()) ]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ Status ] ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Fill(Paper,Label(Keys[I],9,Ink,true),FMargin(4,0)) ],
			FMargin(4,3));
		AbilityTiles.Add(TileWidget);
		AbilityImages.Add(Glyph);
		Skills->AddSlot().AutoWidth().Padding(2,0)[ SNew(SBox).WidthOverride(58)[ TileWidget ] ];
	}
	Prompt = Fill(Glass,SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Fill(Paper,Label(TEXT("E / D-pad right"),10,Ink,true),FMargin(6,2)) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,0,0)[ ActionText.ToSharedRef() ],FMargin(6,4));
	Prompt->SetVisibility(EVisibility::Collapsed);

	ChildSlot.Padding(18)[ SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)[ SAssignNew(Compass,STPFieldCompass) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
		[ SNew(SBox).WidthOverride(220)[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ SAssignNew(Radar,STPFieldRadar) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4,5,0,1)[ Location.ToSharedRef() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4,0)[ Objective.ToSharedRef() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(4,1)[ ObjectiveDetail.ToSharedRef() ] ] ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ SAssignNew(Reticle,STPFieldReticle) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,72,0,0)[ Prompt.ToSharedRef() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,146,0,0)[ AlertText.ToSharedRef() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,80)
		[ SNew(SBox).MaxDesiredWidth(460)[ Notice.ToSharedRef() ] ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		[ SNew(SBox).WidthOverride(162)[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ ShieldText.ToSharedRef() ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(3)[ Shield.ToSharedRef() ] ]
			+ SVerticalBox::Slot().AutoHeight()[ VitalText.ToSharedRef() ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(6)[ Health.ToSharedRef() ] ] ] ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).WidthOverride(88).HeightOverride(37)[ SAssignNew(Silhouette,SImage) ] ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Weapon.ToSharedRef() ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,12,0)[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Ammo.ToSharedRef() ]
				+ SVerticalBox::Slot().AutoHeight()[ Reserve.ToSharedRef() ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[ Skills ] ]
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
	Compass->Update(PC.GetControlRotation().Yaw);
	SetText(VitalText, FString::Printf(TEXT("+  %.0f"), State.Health));
	SetText(ShieldText, FString::Printf(TEXT("SHIELD  %.0f"), State.Shield));
	const auto* Definition = Guardian ? Guardian->FindWeapon(State.WeaponId) : nullptr;
	Silhouette->SetImage(WeaponIcon(Definition ? Definition->Presentation.Model.Get() : nullptr));
	Silhouette->SetVisibility(State.WeaponId.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	SetText(Weapon, Name(State.WeaponId));
	SetText(Ammo, FString::FromInt(State.Magazine));
	SetText(Reserve, State.bReloading ? TEXT("Reloading") : FString::FromInt(State.Reserve));
	const bool CanInteract = Guardian && !State.bDowned && !PC.InteractionPrompt.IsNone();
	Prompt->SetVisibility(CanInteract ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (CanInteract) SetText(ActionText, Name(PC.InteractionPrompt));
	for (int32 Index = 0; Index < Abilities.Num(); ++Index)
	{
		const auto Slot = static_cast<ETPAbilitySlot>(Index);
		const bool Unlocked = Guardian && Guardian->IsAbilityUnlocked(Slot);
		const float Time = Unlocked ? Guardian->GetAbilityCooldownRemaining(Slot) : 0;
		const bool Ready = Unlocked && !State.bDowned && Time <= 0;
		SetText(Abilities[Index], !Unlocked ? TEXT("Locked") : State.bDowned ? TEXT("Down") :
			Time > 0 ? FString::Printf(TEXT("%ds"), FMath::CeilToInt(Time)) : TEXT(""));
		AbilityTiles[Index]->SetRenderOpacity(Ready ? 1.f : .82f);
		AbilityImages[Index]->SetRenderOpacity(Ready ? 1.f : .17f);
		Abilities[Index]->SetColorAndOpacity(Time > 0 ? Amber : Paper);
	}

	SetText(Location, Director ? ATPActivityDirector::GetActivityDisplayName(Director->ActivityId) : TEXT("Acquiring signal"));
	SetText(Objective, Director ? Director->ObjectiveText : FString());
	TArray<FString> Detail;
	if (Director)
	{
		if (Director->bActivityComplete) Detail.Add(TEXT("Complete"));
		else if (Guardian && Director->Destination != ETPDestination::ArcticOutpost)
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
