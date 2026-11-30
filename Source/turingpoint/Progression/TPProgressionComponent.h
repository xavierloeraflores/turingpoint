#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Progression/TPProgressionCatalog.h"
#include "Progression/TPProfileStore.h"
#include "TPProgressionComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTPProfileChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTPCinematicRequested, FName, CinematicId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTPProfileActionResult, ETPProfileAction, Action, bool, bSuccess);

/** Create as a replicated PlayerState default subobject. Authenticate the server identity before calling InitializeProfile. */
UCLASS(Config=Game, ClassGroup=(TuringPoint), meta=(BlueprintSpawnableComponent))
class TURINGPOINT_API UTPProgressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTPProgressionComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Optional backend injection, before initialization. Default is a local server store under Saved/TPProfiles. */
	bool SetProfileStore(TSharedRef<ITPProfileStore> InStore);
	/** Optional authority-side directory for the built-in file backend. Relative paths start in Saved. */
	UPROPERTY(Config) FString LocalProfileDirectory;
	bool InitializeProfile(const FString& ServerIdentity);
	bool RecordEvent(FName EventId, int32 Amount = 1);
	bool GrantActivityReward(FName ActivityId, int32 Difficulty);
	/** Authority entry point used by the validated owner RPC and server gameplay. */
	bool ApplyAction(ETPProfileAction Action, FName Id = NAME_None, FGuid Item = FGuid());

	UFUNCTION(Server, Reliable, BlueprintCallable, Category="Progression")
	void ServerRequestAction(ETPProfileAction Action, FName Id, FGuid Item);

	const FTPPlayerProfile& GetProfile() const { return Profile; }
	const UTPProgressionCatalog& GetCatalog() const;
	UFUNCTION(BlueprintPure, Category="Progression") FName GetClassId() const { return Equipment.ClassId; }
	UFUNCTION(BlueprintPure, Category="Progression") int32 GetPower() const { return Equipment.Power; }
	UFUNCTION(BlueprintPure, Category="Progression") FName GetEquippedWeaponId(int32 SlotIndex) const;
	UFUNCTION(BlueprintPure, Category="Progression") int32 GetLevel() const;
	UFUNCTION(BlueprintPure, Category="Progression") int32 GetClassLevel() const;
	UFUNCTION(BlueprintPure, Category="Progression") bool HasAbility(FName AbilityId) const;
	UFUNCTION(BlueprintPure, Category="Progression") int32 GetCurrency(FName CurrencyId) const;
	UFUNCTION(BlueprintPure, Category="Progression") FTPGearModifier GetEquippedModifiers(int32 WeaponSlotIndex) const;

	UPROPERTY(BlueprintAssignable) FTPProfileChanged OnProfileChanged;
	UPROPERTY(BlueprintAssignable) FTPProfileChanged OnEquipmentChanged;
	UPROPERTY(BlueprintAssignable) FTPCinematicRequested OnCinematicRequested;
	UPROPERTY(BlueprintAssignable) FTPProfileActionResult OnActionResult;

private:
	UPROPERTY(EditDefaultsOnly, Category="Progression") TObjectPtr<UTPProgressionCatalog> CatalogOverride;
	UPROPERTY(ReplicatedUsing=OnRep_Profile, BlueprintReadOnly, meta=(AllowPrivateAccess="true")) FTPPlayerProfile Profile;
	UPROPERTY(ReplicatedUsing=OnRep_Equipment) FTPPublicEquipment Equipment;
	UFUNCTION() void OnRep_Profile();
	UFUNCTION() void OnRep_Equipment();
	UFUNCTION(Client, Reliable) void ClientCinematic(FName Id);
	UFUNCTION(Client, Reliable) void ClientActionResult(ETPProfileAction Action, bool bSuccess);

	TSharedPtr<ITPProfileStore> Store;
	FString BoundKey;
	double RequestWindowStart = 0.0;
	int32 RequestCount = 0;

	bool CanMutate() const;
	bool Mutate(TFunctionRef<bool(FTPPlayerProfile&)> Operation);
	void Publish(FTPPlayerProfile&& Next);
};
