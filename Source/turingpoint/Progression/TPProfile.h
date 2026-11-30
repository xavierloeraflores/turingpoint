#pragma once

#include "CoreMinimal.h"
#include "TPProfile.generated.h"

UENUM(BlueprintType)
enum class ETPGearSlot : uint8
{
	Primary, Special, Heavy, Helmet, Chest, Legs
};

UENUM(BlueprintType)
enum class ETPRarity : uint8
{
	Common, Uncommon, Rare, Legendary, Exotic
};

UENUM(BlueprintType)
enum class ETPProfileAction : uint8
{
	Equip, Store, Retrieve, Dismantle, Upgrade, Buy, Craft, SelectClass,
	SaveLoadout, ApplyLoadout, AcceptQuest, ChooseDialogue, Attach
};

USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPGearItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FGuid InstanceId;
	UPROPERTY(BlueprintReadOnly) FName DefinitionId;
	UPROPERTY(BlueprintReadOnly) ETPGearSlot Slot = ETPGearSlot::Primary;
	UPROPERTY(BlueprintReadOnly) ETPRarity Rarity = ETPRarity::Common;
	UPROPERTY(BlueprintReadOnly) int32 Power = 1;
	UPROPERTY(BlueprintReadOnly) int32 UpgradeRank = 0;
	UPROPERTY(BlueprintReadOnly) int32 StatRoll = 0;
	UPROPERTY(BlueprintReadOnly) TArray<FName> Perks;
	UPROPERTY(BlueprintReadOnly) FName Attachment;
	UPROPERTY(BlueprintReadOnly) bool bEquipped = false;
	UPROPERTY(BlueprintReadOnly) bool bStored = false;
};

USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPProfileCounter
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName Id;
	UPROPERTY(BlueprintReadOnly) int32 Value = 0;
};

USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPLoadout
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName Id;
	UPROPERTY(BlueprintReadOnly) FName ClassId;
	UPROPERTY(BlueprintReadOnly) TArray<FGuid> Items;
};

USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPQuestProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName Id;
	UPROPERTY(BlueprintReadOnly) FName Step;
	UPROPERTY(BlueprintReadOnly) int32 Count = 0;
	UPROPERTY(BlueprintReadOnly) int32 Completions = 0;
};

/** Private to the server and the owning connection. Persistent references use stable content and instance IDs. */
USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPPlayerProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int64 Revision = 0;
	UPROPERTY(BlueprintReadOnly) int32 Experience = 0;
	UPROPERTY(BlueprintReadOnly) FName ClassId;
	UPROPERTY(BlueprintReadOnly) TArray<FTPProfileCounter> ClassExperience;
	UPROPERTY(BlueprintReadOnly) TArray<FTPProfileCounter> Currencies;
	UPROPERTY(BlueprintReadOnly) TArray<FTPProfileCounter> Reputation;
	UPROPERTY(BlueprintReadOnly) TArray<FTPGearItem> Gear;
	UPROPERTY(BlueprintReadOnly) TArray<FTPLoadout> Loadouts;
	UPROPERTY(BlueprintReadOnly) TArray<FTPQuestProgress> Quests;
	UPROPERTY(BlueprintReadOnly) TArray<FName> Lore;
	UPROPERTY(BlueprintReadOnly) FName DialogueId;
	UPROPERTY(BlueprintReadOnly) TArray<FName> SeenCinematics;
};

/** Visible on other PlayerStates for presentation and inspection. */
USTRUCT(BlueprintType)
struct TURINGPOINT_API FTPPublicEquipment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ClassId;
	UPROPERTY(BlueprintReadOnly) int32 Power = 0;
	UPROPERTY(BlueprintReadOnly) TArray<FName> Weapons;
};
