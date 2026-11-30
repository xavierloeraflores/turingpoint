#include "Operations/TPFieldMenu.h"
#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "Guardian/TPGuardianCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/Viewport.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Misc/Paths.h"

using namespace TPFieldStyle;

namespace
{
	// Each preview owns a private render world. Only cosmetic mesh components are created there.
	class SModelPlate : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SModelPlate) : _Body(nullptr), _Idle(nullptr), _Weapon(nullptr) {}
			SLATE_ARGUMENT(USkeletalMeshComponent*, Body)
			SLATE_ARGUMENT(UAnimSequence*, Idle)
			SLATE_ARGUMENT(const FTPWeaponPresentation*, Weapon)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			const bool bPortrait = Args._Body != nullptr;
			const FLinearColor Background = bPortrait ? Charcoal : Stock;
			Viewport.Reset(NewObject<UViewport>());
			// The scene viewport applies display gamma before Slate composites its texture.
			Viewport->SetBackgroundColor(FLinearColor(FMath::Pow(Background.R, 2.2f),
				FMath::Pow(Background.G, 2.2f), FMath::Pow(Background.B, 2.2f)));
			auto ModelView = Viewport->TakeWidget();
			Viewport->SetLightIntensity(4.f);
			Viewport->SetSkyIntensity(1.5f);
			Viewport->SetShowFlag(TEXT("EyeAdaptation"), false);
			Viewport->SetShowFlag(TEXT("Tonemapper"), false);
			Viewport->SetShowFlag(TEXT("MotionBlur"), false);
			auto* Actor = Viewport->Spawn(AActor::StaticClass());
			if (Actor && bPortrait)
			{
				auto* Mesh = NewObject<USkeletalMeshComponent>(Actor);
				Mesh->SetSkeletalMesh(Args._Body->GetSkeletalMeshAsset());
				for (int32 I = 0; I < Args._Body->GetNumMaterials(); ++I)
					Mesh->SetMaterial(I, Args._Body->GetMaterial(I));
				Actor->SetRootComponent(Mesh);
				Mesh->RegisterComponent();
				Mesh->SetWorldRotation(FRotator(0, -90, 0));
				if (Args._Idle) Mesh->PlayAnimation(Args._Idle, true);
				const auto Bounds = Mesh->Bounds;
				const FVector Target = Bounds.Origin + FVector::UpVector * Bounds.BoxExtent.Z * .53;
				const FVector Camera = Target + FVector(.84, .54, .03) * Bounds.BoxExtent.Z * .75;
				Viewport->SetViewLocation(Camera);
				Viewport->SetViewRotation((Target - Camera).Rotation());
			}
			else if (Actor && Args._Weapon && Args._Weapon->Model)
			{
				auto* Mesh = NewObject<UStaticMeshComponent>(Actor);
				Mesh->SetStaticMesh(Args._Weapon->Model);
				Actor->SetRootComponent(Mesh);
				Mesh->RegisterComponent();
				Mesh->SetWorldRotation(Args._Weapon->ModelRotation);
				Mesh->SetWorldScale3D(Args._Weapon->ModelScale);
				const auto Bounds = Mesh->Bounds;
				const double Distance = Bounds.BoxExtent.Y + FMath::Max(Bounds.BoxExtent.X, 2.15 * Bounds.BoxExtent.Z) * .63;
				const FVector Camera = Bounds.Origin + FVector(.025, -1, .075) * Distance;
				Viewport->SetViewLocation(Camera);
				Viewport->SetViewRotation((Bounds.Origin - Camera).Rotation());
			}
			if (Actor && Actor->GetRootComponent())
			{
				// A broad camera-side fill keeps metallic surfaces legible opposite the studio key.
				auto* Light = NewObject<UPointLightComponent>(Actor);
				Light->SetMobility(EComponentMobility::Movable);
				Light->SetUseInverseSquaredFalloff(false);
				Light->SetIntensity(1.8f);
				Light->SetAttenuationRadius(650.f);
				Light->SetCastShadows(false);
				Light->RegisterComponent();
				Light->SetWorldLocation(Viewport->GetViewLocation() + FVector(15, 10, 50));
			}
			ChildSlot[ Fill(Background, SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
				[ SNew(SBox).WidthOverride(bPortrait ? 360 : 560).HeightOverride(bPortrait ? 348 : 258)
					[ ModelView ] ]) ];
		}

		~SModelPlate()
		{
			ChildSlot.DetachWidget();
			if (Viewport) Viewport->ReleaseSlateResources(true);
		}

	private:
		TStrongObjectPtr<UViewport> Viewport;
	};

	const FSlateBrush* Silhouette(const UStaticMesh* Model)
	{
		static const TMap<FName, TSharedPtr<FSlateDynamicImageBrush>> Icons = [] {
			TMap<FName, TSharedPtr<FSlateDynamicImageBrush>> Result;
			for (const TCHAR* Mesh : { TEXT("SM_Rifle"), TEXT("SM_GrenadeLauncher"), TEXT("SM_ArcLance"), TEXT("SM_Pistol") })
			{
				const FString File = FPaths::ProjectContentDir() / TEXT("Slate/Armory") / (FString(Mesh) + TEXT(".png"));
				Result.Add(FName(Mesh), MakeShared<FSlateDynamicImageBrush>(FName(*File), FVector2D(88, 37)));
			}
			return Result;
		}();
		return Model ? Icons.FindRef(Model->GetFName()).Get() : nullptr;
	}

	TSharedRef<SWidget> ScaleMarks()
	{
		auto Marks = SNew(SHorizontalBox);
		for (int32 Tick = 0; Tick < 40; ++Tick)
		{
			Marks->AddSlot().FillWidth(1).HAlign(HAlign_Left).VAlign(VAlign_Top)
				[ SNew(SBox).WidthOverride(1).HeightOverride(Tick % 5 == 0 ? 7 : 3)
					[ Fill(Hairline, SNullWidget::NullWidget) ] ];
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight()[ Marks ];
	}

	TSharedRef<SWidget> Stat(const FString& Title, const FString& Value)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 2)[ Caption(Title) ]
			+ SVerticalBox::Slot().AutoHeight()[ Label(Value, 24, Charcoal) ];
	}
}

void STPFieldMenu::Armory()
{
	const auto* Guardian = Owner.IsValid() ? Cast<ATPGuardianCharacter>(Owner->GetPawn()) : nullptr;
	const auto Slots = Guardian ? Guardian->GetWeaponSlots() : TArray<FTPWeaponSlot>();
	if (Slots.IsEmpty())
	{
		Line(TEXT("Waiting for equipped weapons."));
		return;
	}
	SelectedSlot = FMath::Clamp(SelectedSlot, 0, Slots.Num() - 1);
	const auto& Slot = Slots[SelectedSlot];
	const auto* Weapon = Guardian->FindWeapon(Slot.WeaponId);
	if (!Weapon)
	{
		Line(TEXT("Weapon inspection unavailable."));
		return;
	}
	const FString WeaponName = Name(Slot.WeaponId);
	FString Mode = StaticEnum<ETPShotMode>()->GetDisplayNameTextByValue(int64(Weapon->Mode)).ToString();
	Mode.RemoveFromEnd(TEXT(" Trace"));
	auto Primary = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Base damage"), FString::SanitizeFloat(Weapon->Damage, 1)) ]
		+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Base reload"), FString::Printf(TEXT("%.2f s"), Weapon->ReloadSeconds)) ]
		+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Magazine"), FString::FromInt(Guardian->MagazineCapacity(Slot, *Weapon))) ];
	auto Model = SNew(SModelPlate).Weapon(&Weapon->Presentation);
	auto Row = SNew(SHorizontalBox);
	if (bWeaponDetails)
	{
		Heading->SetText(FText::FromString(WeaponName));
		Body->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 10)[
			Control(TEXT("return"), TEXT("Back to armory"), [this] { bWeaponDetails = false; Rebuild(true); }) ];
		FString Description;
		switch (Weapon->Mode)
		{
		case ETPShotMode::AutomaticTrace: Description = TEXT("Hold fire for continuous shots. "); break;
		case ETPShotMode::ScatterTrace: Description = FString::Printf(TEXT("Fires %d pellets with each shot. "), Weapon->Pellets); break;
		case ETPShotMode::SingleTrace: Description = TEXT("Fires one round with each trigger press. "); break;
		case ETPShotMode::FluxProjectile:
			Description = FString::Printf(TEXT("Launches a flux projectile with a %.1f m impact radius."), Weapon->SplashRadius / 100.f);
			break;
		}
		if (Weapon->Mode != ETPShotMode::FluxProjectile)
			Description += FString::Printf(TEXT("Damage begins to fall off at %.0f m."), Weapon->FalloffStarts / 100.f);
		auto Stats = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Caption(TEXT("Stats")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[ Primary ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Range"), FString::Printf(TEXT("%.0f m"), Weapon->Range / 100.f)) ]
				+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Shot interval"), FString::Printf(TEXT("%.3g s"), Weapon->SecondsPerShot)) ]
				+ SHorizontalBox::Slot().FillWidth(1)[ Stat(TEXT("Pellets"), FString::FromInt(Weapon->Pellets)) ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 4)[ Caption(TEXT("Perk  /  Attachment")) ]
			+ SVerticalBox::Slot().AutoHeight()[ Label(StaticEnum<ETPWeaponPerk>()->GetDisplayNameTextByValue(int64(Slot.Perk)).ToString()
				+ TEXT("   /   ") + StaticEnum<ETPAttachment>()->GetDisplayNameTextByValue(int64(Slot.Attachment)).ToString(), 18, Charcoal) ];
		Row->AddSlot().FillWidth(1.1f).Padding(0, 0, 24, 0)[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Caption(Name(Weapon->AmmoType) + TEXT("   /   ") + Mode) ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(336)[ Model ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[ Label(Description, 18, Charcoal) ] ];
		Row->AddSlot().FillWidth(1)[ Stats ];
		Body->AddSlot().AutoHeight()[ Row ];
		return;
	}

	const auto State = Guardian->GetGuardianHUDState();
	auto Portrait = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1)[ SNew(SModelPlate).Body(Guardian->GetMesh()).Idle(Guardian->GetPortraitIdle()) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(14, 0)[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(14, 12)[ Caption(TEXT("FRAME   /   ") + Name(State.ClassId), Stock) ];
	Row->AddSlot().FillWidth(.33f)[ Fill(Charcoal, Portrait) ];
	auto Rack = SNew(SVerticalBox);
	Rack->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[ Caption(TEXT("Equipped slots")) ];
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		const FString Key = FString::Printf(TEXT("slot/%02d"), I + 1);
		const FString SlotName = Name(Slots[I].WeaponId);
		const auto* Definition = Guardian->FindWeapon(Slots[I].WeaponId);
		const auto* Icon = Definition ? Silhouette(Definition->Presentation.Model) : nullptr;
		auto Card = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Top)[ Caption(FString::Printf(TEXT("%02d"), I + 1)) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 18, 0)[ SNew(SImage).Image(Icon) ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 0)[ Label(SlotName, 18, Charcoal) ];
		Rack->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[ Control(Key, SlotName,
			[this, I] { SelectedSlot = I; Rebuild(); }, I == SelectedSlot, Card) ];
	}
	Row->AddSlot().FillWidth(.21f).Padding(16, 0)[ Rack ];
	auto Inspection = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Caption(TEXT("Weapon inspection")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)[ Label(WeaponName, 31, Charcoal) ]
		+ SVerticalBox::Slot().AutoHeight()[ Caption(FString::Printf(TEXT("Slot  %02d    /    %s"), SelectedSlot + 1, *Mode)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ ScaleMarks() ]
		+ SVerticalBox::Slot().FillHeight(1).Padding(0, 4)[ Model ]
		+ SVerticalBox::Slot().AutoHeight()[ Primary ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 9, 0, 0)[ Control(TEXT("inspect"), TEXT("Inspect weapon"),
			[this] { bWeaponDetails = true; Rebuild(true); }) ];
	Row->AddSlot().AutoWidth()[ SNew(SBox).WidthOverride(1)[ Fill(Hairline, SNullWidget::NullWidget) ] ];
	Row->AddSlot().FillWidth(.45f).Padding(16, 0, 0, 0)[ Inspection ];
	Body->AddSlot().AutoHeight()[ Row ];
	Actions.Add(TEXT("items"), ManageItems);
	ActionOrder.Add(TEXT("items"));
}
