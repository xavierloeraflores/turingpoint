#include "Progression/TPProgressionComponent.h"

#include "GameFramework/Actor.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Progression/TPProgressionRules.h"

UTPProgressionComponent::UTPProgressionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UTPProgressionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UTPProgressionComponent, Profile, COND_OwnerOnly);
	DOREPLIFETIME(UTPProgressionComponent, Equipment);
}

const UTPProgressionCatalog& UTPProgressionComponent::GetCatalog() const
{
	return CatalogOverride ? *CatalogOverride : *GetDefault<UTPProgressionCatalog>();
}

bool UTPProgressionComponent::SetProfileStore(TSharedRef<ITPProfileStore> InStore)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundKey.IsEmpty()) return false;
	Store = InStore;
	return true;
}

bool UTPProgressionComponent::InitializeProfile(const FString& ServerIdentity)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || ServerIdentity.TrimStartAndEnd().IsEmpty()) return false;
	const FString Key = ITPProfileStore::KeyForIdentity(ServerIdentity);
	if (!BoundKey.IsEmpty()) return BoundKey == Key;
	if (!Store.IsValid())
	{
		FString Directory = LocalProfileDirectory.IsEmpty() ? TEXT("TPProfiles") : LocalProfileDirectory;
		if (FPaths::IsRelative(Directory)) Directory = FPaths::Combine(FPaths::ProjectSavedDir(), Directory);
		Store = ITPProfileStore::CreateLocal(Directory);
	}

	FTPPlayerProfile Loaded;
	const ETPProfileLoadResult Result = Store->Load(Key, Loaded);
	if (Result == ETPProfileLoadResult::Error) return false;
	if (Result == ETPProfileLoadResult::Missing)
	{
		if (!TPProgression::CreateProfile(Loaded, GetCatalog())) return false;
		Loaded.Revision = 1;
		// Another login can create this identity after our initial read.
		if (!Store->Save(Key, 0, Loaded) && Store->Load(Key, Loaded) != ETPProfileLoadResult::Found) return false;
	}
	if (Loaded.Revision < 1) return false;
	BoundKey = Key;
	Publish(MoveTemp(Loaded));
	return true;
}

bool UTPProgressionComponent::CanMutate() const
{
	return GetOwner() && GetOwner()->HasAuthority() && !BoundKey.IsEmpty() && Store.IsValid() && Profile.Revision > 0;
}

bool UTPProgressionComponent::Mutate(TFunctionRef<bool(FTPPlayerProfile&)> Operation)
{
	if (!CanMutate()) return false;
	for (int32 Attempt = 0; Attempt < 2; ++Attempt)
	{
		FTPPlayerProfile Next = Profile;
		if (Next.Revision == MAX_int64 || !Operation(Next)) return false;
		++Next.Revision;
		if (Store->Save(BoundKey, Profile.Revision, Next))
		{
			TArray<FName> Cinematics;
			for (FName Id : Next.SeenCinematics)
			{
				if (!Profile.SeenCinematics.Contains(Id)) Cinematics.Add(Id);
			}
			Publish(MoveTemp(Next));
			for (FName Id : Cinematics)
			{
				ClientCinematic(Id);
			}
			return true;
		}
		// Revalidate the command against the winning revision after a simultaneous session writes.
		FTPPlayerProfile Latest;
		if (Store->Load(BoundKey, Latest) != ETPProfileLoadResult::Found || Latest.Revision <= Profile.Revision) return false;
		Publish(MoveTemp(Latest));
	}
	return false;
}

void UTPProgressionComponent::Publish(FTPPlayerProfile&& Next)
{
	Profile = MoveTemp(Next);
	FTPPublicEquipment NewEquipment = TPProgression::BuildEquipment(Profile);
	const bool bEquipmentChanged = NewEquipment.ClassId != Equipment.ClassId || NewEquipment.Power != Equipment.Power ||
		NewEquipment.Weapons != Equipment.Weapons;
	Equipment = MoveTemp(NewEquipment);
	GetOwner()->ForceNetUpdate();
	if (bEquipmentChanged) OnEquipmentChanged.Broadcast();
	OnProfileChanged.Broadcast();
}

bool UTPProgressionComponent::RecordEvent(FName EventId, int32 Amount)
{
	return Mutate([&](FTPPlayerProfile& Next) { return TPProgression::ApplyEvent(Next, GetCatalog(), EventId, Amount); });
}

bool UTPProgressionComponent::GrantActivityReward(FName ActivityId, int32 Difficulty)
{
	return Mutate([&](FTPPlayerProfile& Next) { return TPProgression::RewardActivity(Next, GetCatalog(), ActivityId, Difficulty); });
}

bool UTPProgressionComponent::ApplyAction(ETPProfileAction Action, FName Id, FGuid Item)
{
	return Mutate([&](FTPPlayerProfile& Next) { return TPProgression::Manage(Next, GetCatalog(), Action, Id, Item); });
}

void UTPProgressionComponent::ServerRequestAction_Implementation(ETPProfileAction Action, FName Id, FGuid Item)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - RequestWindowStart >= 1.0)
	{
		RequestWindowStart = Now;
		RequestCount = 0;
	}
	if (RequestCount >= 12) return;
	++RequestCount;
	ClientActionResult(Action, ApplyAction(Action, Id, Item));
}

void UTPProgressionComponent::ClientActionResult_Implementation(ETPProfileAction Action, bool bSuccess)
{
	OnActionResult.Broadcast(Action, bSuccess);
}

void UTPProgressionComponent::ClientCinematic_Implementation(FName Id) { OnCinematicRequested.Broadcast(Id); }
void UTPProgressionComponent::OnRep_Profile() { OnProfileChanged.Broadcast(); }
void UTPProgressionComponent::OnRep_Equipment() { OnEquipmentChanged.Broadcast(); }

FName UTPProgressionComponent::GetEquippedWeaponId(int32 SlotIndex) const
{
	return Equipment.Weapons.IsValidIndex(SlotIndex) ? Equipment.Weapons[SlotIndex] : NAME_None;
}

int32 UTPProgressionComponent::GetLevel() const
{
	return Profile.Revision > 0 ? GetCatalog().LevelForExperience(Profile.Experience) : 0;
}

int32 UTPProgressionComponent::GetClassLevel() const
{
	return Profile.Revision > 0 ? GetCatalog().LevelForExperience(TPProgression::Counter(Profile.ClassExperience, Profile.ClassId)) : 0;
}

bool UTPProgressionComponent::HasAbility(FName AbilityId) const
{
	const FTPClassDefinition* Class = GetCatalog().Classes.Find(Profile.ClassId);
	const int32* Required = Class ? Class->Abilities.Find(AbilityId) : nullptr;
	return Required && GetClassLevel() >= *Required;
}

int32 UTPProgressionComponent::GetCurrency(FName CurrencyId) const
{
	return TPProgression::Counter(Profile.Currencies, CurrencyId);
}

FTPGearModifier UTPProgressionComponent::GetEquippedModifiers(int32 WeaponSlotIndex) const
{
	FTPGearModifier Result;
	const auto Apply = [&](FName Id)
	{
		if (const FTPGearModifier* Mod = GetCatalog().Modifiers.Find(Id))
		{
			Result.DamageMultiplier *= Mod->DamageMultiplier;
			Result.ReloadMultiplier *= Mod->ReloadMultiplier;
			Result.ShieldBonus += Mod->ShieldBonus;
		}
	};
	for (const FTPGearItem& Item : Profile.Gear)
	{
		if (!Item.bEquipped || Item.bStored) continue;
		const bool bWeapon = Item.Slot <= ETPGearSlot::Heavy;
		if (bWeapon && static_cast<int32>(Item.Slot) != WeaponSlotIndex) continue;
		if (bWeapon) Result.DamageMultiplier *= 1.f + 0.01f * Item.StatRoll;
		else Result.ShieldBonus += Item.StatRoll;
		for (FName Perk : Item.Perks) Apply(Perk);
		Apply(Item.Attachment);
	}
	return Result;
}
