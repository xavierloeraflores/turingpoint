#include "Guardian/TPGuardianCharacter.h"
#include "AbilitySystemComponent.h"
#include "Guardian/TPGuardianAbility.h"
#include "Animation/AnimSequence.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	template<class T>
	T* TemplateAsset(const TCHAR* Path)
	{
		ConstructorHelpers::FObjectFinderOptional<T> Finder(Path);
		return Finder.Get();
	}

	template<class T>
	T* BenchmarkAsset(const TCHAR* Package)
	{
		return FPackageName::DoesPackageExist(Package) ? TemplateAsset<T>(Package) : nullptr;
	}
}

void ATPGuardianCharacter::BuildCatalog()
{
	PortraitIdle = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"));
	auto& Warden = Classes.AddDefaulted_GetRef();
	Warden.Id = TEXT("Warden");
	Warden.Health = 115.f;
	Warden.Shields = 110.f;
	Warden.ImpactResistance = .15f;
	Warden.ClassAbility = UTPWardAbility::StaticClass();

	auto& Strider = Classes.AddDefaulted_GetRef();
	Strider.Id = TEXT("Strider");
	Strider.WalkSpeed = 625.f;
	Strider.AirControl = .85f;
	Strider.JumpCount = 3;
	Strider.MantleHeight = 175.f;
	Strider.ShieldRechargeRate = 18.f;
	Strider.ClassAbility = UTPDashAbility::StaticClass();

	auto& Channeler = Classes.AddDefaulted_GetRef();
	Channeler.Id = TEXT("Channeler");
	Channeler.GravityScale = .83f;
	Channeler.JumpVelocity = 490.f;
	Channeler.FluxResistance = .22f;
	Channeler.CooldownScale = .85f;
	Channeler.ClassAbility = UTPSurgeAbility::StaticClass();

	FTPWeaponPresentation Rifle;
	Rifle.Model = TemplateAsset<UStaticMesh>(TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle"));
	// The template models point along +Y. The camera and generated benchmark point along +X.
	Rifle.ModelRotation = FRotator(0.f, -90.f, 0.f);
	Rifle.HipOffset = FVector(48.f, 17.f, -20.f);
	Rifle.AimedOffset = FVector(46.f, 0.f, -19.5f);
	Rifle.TriggerGrip = FVector(0, -1, -1);
	Rifle.SupportGrip = FVector(0, 26, 4);
	Rifle.Idle = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS"));
	Rifle.Walk = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/Walk/MF_Rifle_Walk_Fwd"));
	Rifle.Run = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jog/MF_Rifle_Jog_Fwd"));
	Rifle.Fall = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jump/MM_Rifle_Jump_Fall_Loop"));
	Rifle.Equip = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Equip"));
	Rifle.Reload = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload"));
	Rifle.FireSound = TemplateAsset<USoundBase>(TEXT("/Game/Weapons/GrenadeLauncher/Audio/FirstPersonTemplateWeaponFire02"));

	auto& Pulse = Weapons.AddDefaulted_GetRef();
	Pulse.Id = TEXT("PulseCarbine");
	Pulse.Mode = ETPShotMode::AutomaticTrace;
	Pulse.Presentation = Rifle;
	Pulse.Capacity = 30;
	Pulse.StartingReserve = 180;
	Pulse.SecondsPerShot = .105f;

	auto& Scatter = Weapons.AddDefaulted_GetRef();
	Scatter.Id = TEXT("Scattercaster");
	Scatter.AmmoType = TEXT("Ions");
	Scatter.Mode = ETPShotMode::ScatterTrace;
	Scatter.Presentation = Rifle;
	Scatter.Presentation.Model = TemplateAsset<UStaticMesh>(TEXT("/Game/Weapons/GrenadeLauncher/Meshes/SM_GrenadeLauncher"));
	Scatter.Presentation.HipOffset = FVector(55.f, 19.f, -23.f);
	Scatter.Presentation.AimedOffset = FVector(52.f, 0.f, -27.f);
	Scatter.Presentation.TriggerGrip = FVector(0, -2, -3);
	Scatter.Presentation.SupportGrip = FVector(0, 24, 4);
	Scatter.Pellets = 7;
	Scatter.Capacity = 6;
	Scatter.StartingReserve = 42;
	Scatter.Damage = 10.f;
	Scatter.SecondsPerShot = .70f;
	Scatter.ReloadSeconds = 2.05f;
	Scatter.Recoil = 2.15f;
	Scatter.Range = 3800.f;
	Scatter.FalloffStarts = 750.f;
	Scatter.SpreadDegrees = 5.8f;

	auto& Lance = Weapons.AddDefaulted_GetRef();
	Lance.Id = TEXT("ArcLance");
	Lance.AmmoType = TEXT("Flux");
	Lance.Mode = ETPShotMode::FluxProjectile;
	Lance.Presentation = Rifle;
	if (auto* Model = BenchmarkAsset<UStaticMesh>(TEXT("/Game/Benchmarks/ArcLance/SM_ArcLance")))
	{
		Lance.Presentation.Model = Model;
		Lance.Presentation.TriggerGrip = FVector(-7, 0, -3);
		Lance.Presentation.SupportGrip = FVector(17, 0, 7);
		Lance.Presentation.ModelRotation = FRotator::ZeroRotator;
		Lance.Presentation.HipOffset = FVector(63.f, 20.f, -24.f);
		Lance.Presentation.AimedOffset = FVector(55.f, 0.f, -28.f);
	}
	else
	{
		Lance.Presentation.TriggerGrip = FVector(0, 0, 0);
		Lance.Presentation.SupportGrip = FVector(2, 0, -1);
		Lance.Presentation.Idle = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"));
		Lance.Presentation.Model = TemplateAsset<UStaticMesh>(TEXT("/Game/Weapons/Pistol/Meshes/SM_Pistol"));
	}
	if (auto* Sound = BenchmarkAsset<USoundBase>(TEXT("/Game/Benchmarks/ArcLance/SW_ArcDischarge")))
	{
		Lance.Presentation.FireSound = Sound;
	}
	Lance.Presentation.ReloadSound = BenchmarkAsset<USoundBase>(TEXT("/Game/Benchmarks/ArcLance/SW_ArcCharge"));
	Lance.Presentation.ProjectileMaterial = BenchmarkAsset<UMaterialInterface>(TEXT("/Game/Benchmarks/ArcLance/M_ArcField"));
	// Bring the induction core into view, hold for the rising charge tone, then seat it.
	auto AddRechargePose = [&Lance](float Time, FVector Translation, FVector Euler)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			auto* Shift = Lance.Presentation.ReloadTranslation.GetRichCurve(Axis);
			auto* Turn = Lance.Presentation.ReloadEuler.GetRichCurve(Axis);
			Shift->SetKeyInterpMode(Shift->AddKey(Time, Translation[Axis]), RCIM_Cubic);
			Turn->SetKeyInterpMode(Turn->AddKey(Time, Euler[Axis]), RCIM_Cubic);
		}
	};
	AddRechargePose(0.f, FVector::ZeroVector, FVector::ZeroVector);
	AddRechargePose(.16f, FVector(-5, -6, 5), FVector(-18, 12, -9));
	AddRechargePose(.42f, FVector(-6, -8, 7), FVector(-13, 14, -12));
	AddRechargePose(.67f, FVector(-3, -5, 4), FVector(-8, 8, -7));
	AddRechargePose(.78f, FVector(2, -2, 1), FVector(4, -2, 1));
	AddRechargePose(1.f, FVector::ZeroVector, FVector::ZeroVector);
	Lance.Capacity = 4;
	Lance.StartingReserve = 24;
	Lance.Damage = 76.f;
	Lance.SecondsPerShot = .86f;
	Lance.ReloadSeconds = 2.25f;
	Lance.SplashRadius = 205.f;
	Lance.Recoil = 2.6f;
	StartingWeapons = {TEXT("PulseCarbine"), TEXT("Scattercaster"), TEXT("ArcLance")};

	auto* Dash = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Dash"));
	auto* Reach = TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Pistol/MM_Pistol_Equip"));
	ActionAnimations.Add(ETPGuardianAction::Mantle, TemplateAsset<UAnimSequence>(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_WallJump")));
	ActionAnimations.Add(ETPGuardianAction::Melee, Dash);
	ActionAnimations.Add(ETPGuardianAction::Class, Dash);
	ActionAnimations.Add(ETPGuardianAction::Ultimate, Dash);
	ActionAnimations.Add(ETPGuardianAction::Grenade, Reach);
	ActionAnimations.Add(ETPGuardianAction::Interact, Reach);
}

const FTPGuardianClassDefinition* ATPGuardianCharacter::FindClassDefinition(FName Id) const
{
	return Classes.FindByPredicate([Id](const FTPGuardianClassDefinition& Entry) { return Entry.Id == Id; });
}

const FTPWeaponDefinition* ATPGuardianCharacter::FindWeapon(FName Id) const
{
	return Weapons.FindByPredicate([Id](const FTPWeaponDefinition& Entry) { return Entry.Id == Id; });
}

const FTPWeaponSlot* ATPGuardianCharacter::CurrentSlot() const
{
	return WeaponSlots.IsValidIndex(ActiveSlot) ? &WeaponSlots[ActiveSlot] : nullptr;
}

int32 ATPGuardianCharacter::MagazineCapacity(const FTPWeaponSlot& Slot, const FTPWeaponDefinition& Def) const
{
	return FMath::Max(1, Def.Capacity + (Slot.Attachment == ETPAttachment::ExpandedCell ? FMath::Max(1, Def.Capacity / 4) : 0));
}

void ATPGuardianCharacter::InitializeLoadout()
{
	if (!HasAuthority() || bInitializedLoadout) return;
	bInitializedLoadout = true;
	Abilities->InitAbilityActorInfo(this, this);
	for (const FName Id : StartingWeapons)
	{
		const auto* Def = FindWeapon(Id);
		if (!Def) continue;
		auto& NewSlot = WeaponSlots.AddDefaulted_GetRef();
		NewSlot.WeaponId = Id;
		NewSlot.RollSeed = FMath::Rand();
		NewSlot.Perk = static_cast<ETPWeaponPerk>(FRandomStream(NewSlot.RollSeed).RandRange(0, 2));
		NewSlot.Magazine = MagazineCapacity(NewSlot, *Def);
		NewSlot.Reserve = Def->StartingReserve;
	}
	if (CurrentSlot()) EquippedWeapon = CurrentSlot()->WeaponId;
	ApplyClassPassives(true);
	GrantAbilities();
	OnRep_Weapon();
}

void ATPGuardianCharacter::ApplyProfileLoadout(FName ClassId, FName WeaponId, int32 Power)
{
	if (!HasAuthority()) return;
	InitializeLoadout();
	EquipmentPower = FMath::Clamp(Power, 1, 1000);
	if (ClassId != EquippedClass && FindClassDefinition(ClassId))
	{
		EquippedClass = ClassId;
		ApplyClassPassives(false);
		GrantAbilities();
	}
	if (WeaponId != EquippedWeapon && FindWeapon(WeaponId))
	{
		int32 Index = WeaponSlots.IndexOfByPredicate([WeaponId](const FTPWeaponSlot& Slot) { return Slot.WeaponId == WeaponId; });
		if (Index == INDEX_NONE)
		{
			// A newly configured weapon can replace the equipped slot when selected by its profile.
			Index = ActiveSlot;
			const auto* Def = FindWeapon(WeaponId);
			if (!WeaponSlots.IsValidIndex(Index)) Index = WeaponSlots.AddDefaulted();
			WeaponSlots[Index] = FTPWeaponSlot();
			WeaponSlots[Index].WeaponId = WeaponId;
			WeaponSlots[Index].Magazine = Def->Capacity;
			WeaponSlots[Index].Reserve = Def->StartingReserve;
		}
		EquipSlot(Index);
	}
	ForceNetUpdate();
}

bool ATPGuardianCharacter::SetWeaponRoll(FName WeaponId, int32 RollSeed, int32 Upgrade, ETPWeaponRarity Rarity, ETPAttachment Attachment)
{
	if (!HasAuthority()) return false;
	InitializeLoadout();
	const auto* Def = FindWeapon(WeaponId);
	auto* Slot = WeaponSlots.FindByPredicate([WeaponId](const FTPWeaponSlot& Entry) { return Entry.WeaponId == WeaponId; });
	if (!Def || !Slot) return false;
	Slot->RollSeed = RollSeed;
	Slot->Perk = static_cast<ETPWeaponPerk>(FRandomStream(RollSeed).RandRange(0, 2));
	Slot->Rarity = Rarity;
	Slot->Upgrade = FMath::Clamp(Upgrade, 0, 20);
	Slot->Attachment = Attachment;
	ReturnExcessAmmo(*Slot, *Def);
	ForceNetUpdate();
	return true;
}

void ATPGuardianCharacter::ReturnExcessAmmo(FTPWeaponSlot& Slot, const FTPWeaponDefinition& Def)
{
	const int32 Excess = FMath::Max(0, Slot.Magazine - MagazineCapacity(Slot, Def));
	Slot.Magazine -= Excess;
	Slot.Reserve += Excess;
}

float ATPGuardianCharacter::PowerMultiplier() const
{
	return 1.f + .003f * (EquipmentPower - 1);
}

void ATPGuardianCharacter::SetSlotModifiers(int32 Slot, float DamageMultiplier, float ReloadMultiplier, float ShieldBonus,
	int32 UpgradeRank, ETPWeaponRarity Rarity, FName WeaponId)
{
	if (!HasAuthority() || !FMath::IsFinite(DamageMultiplier) || !FMath::IsFinite(ReloadMultiplier) || !FMath::IsFinite(ShieldBonus)) return;
	InitializeLoadout();
	if (!WeaponSlots.IsValidIndex(Slot)) return;
	auto& Entry = WeaponSlots[Slot];
	if (!WeaponId.IsNone() && WeaponId != Entry.WeaponId && FindWeapon(WeaponId))
	{
		Entry.WeaponId = WeaponId;
		if (Slot == ActiveSlot) EquipSlot(Slot);
	}
	// Profile multipliers already incorporate the item's rolled perk and attachment.
	Entry.RollSeed = 0;
	Entry.Perk = ETPWeaponPerk::Balanced;
	Entry.Attachment = ETPAttachment::Standard;
	Entry.Upgrade = FMath::Clamp(UpgradeRank, 0, 20);
	Entry.Rarity = Rarity;
	if (const auto* Def = FindWeapon(Entry.WeaponId)) ReturnExcessAmmo(Entry, *Def);
	Entry.DamageMultiplier = FMath::Clamp(DamageMultiplier, .2f, 5.f);
	Entry.ReloadMultiplier = FMath::Clamp(ReloadMultiplier, .2f, 3.f);
	const float NewShieldBonus = FMath::Clamp(ShieldBonus, 0.f, 500.f);
	if (Entry.ShieldBonus != NewShieldBonus)
	{
		Entry.ShieldBonus = NewShieldBonus;
		if (Slot == ActiveSlot) ApplyClassPassives(false);
	}
	ForceNetUpdate();
}
