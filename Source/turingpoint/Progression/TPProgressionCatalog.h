#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Progression/TPProfile.h"
#include "TPProgressionCatalog.generated.h"

USTRUCT(BlueprintType)
struct FTPGearDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) ETPGearSlot Slot = ETPGearSlot::Primary;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> PerkPool;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Attachments;
	/** Scrap cost for each successive upgrade. The number of entries sets the maximum rank. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<int32> UpgradeCosts = {3, 5, 7, 9, 11};
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 PowerPerUpgrade = 2;
};

USTRUCT(BlueprintType)
struct FTPGearModifier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) float DamageMultiplier = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ReloadMultiplier = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ShieldBonus = 0.0f;
};

USTRUCT(BlueprintType)
struct FTPLootEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GearId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Weight = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) ETPRarity MinimumRarity = ETPRarity::Common;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MinDifficulty = 0;
};

USTRUCT(BlueprintType)
struct FTPRewardDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Experience = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, int32> Currencies;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName LootTable;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float DropChance = 1.0f;
};

USTRUCT(BlueprintType)
struct FTPLootTable
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FTPLootEntry> Entries;
};

USTRUCT(BlueprintType)
struct FTPClassDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Description;
	/** Ability ID to required class level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, int32> Abilities;
};

USTRUCT(BlueprintType)
struct FTPTradeOffer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName VendorId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GearId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) ETPRarity Rarity = ETPRarity::Common;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, int32> Cost;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Faction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 RequiredReputation = 0;
};

USTRUCT(BlueprintType)
struct FTPEventDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTPRewardDefinition Reward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName LoreId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DialogueId;
};

USTRUCT(BlueprintType)
struct FTPQuestStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Objective;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Target = 1;
	/** Event ID to next step. An empty next step marks completion. Branches with different events require one choice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FName> Routes;
};

USTRUCT(BlueprintType)
struct FTPQuestDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Prerequisites;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MinimumLevel = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName FirstStep;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPQuestStep> Steps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRepeatable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTPRewardDefinition Reward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName NextQuest;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Cinematic;
};

USTRUCT(BlueprintType)
struct FTPDialogueChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Text;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EventId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Faction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Reputation = 0;
	/** When specified, this response requires the exact active quest step. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName QuestId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName QuestStep;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName NextDialogue;
};

USTRUCT(BlueprintType)
struct FTPDialogueDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Speaker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Line;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPDialogueChoice> Choices;
};

USTRUCT(BlueprintType)
struct FTPLoreEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Text;
};

USTRUCT(BlueprintType)
struct FTPCinematicShot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Transmission;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector CameraOffset = FVector(-170, 90, 110);
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector LookAtOffset = FVector(60, 0, 40);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.5", ClampMax="15")) float Seconds = 2.5f;
};

/** Override on the PlayerState's progression subobject to install a project-specific catalog. */
UCLASS(BlueprintType)
class TURINGPOINT_API UTPProgressionCatalog : public UDataAsset
{
	GENERATED_BODY()

public:
	UTPProgressionCatalog();

	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPGearDefinition> Gear;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPGearModifier> Modifiers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPLootTable> LootTables;
	/** Tier weights in common through exotic order. Difficulty and entry minimum narrow the eligible tiers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<int32> RarityWeights;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPRewardDefinition> Activities;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPTradeOffer> Offers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPTradeOffer> Recipes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPClassDefinition> Classes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<int32> LevelThresholds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPEventDefinition> Events;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPQuestDefinition> Quests;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPDialogueDefinition> Dialogues;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPLoreEntry> Lore;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, FTPCinematicShot> Cinematics;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName StartingClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> StartingGear;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> StartingQuests;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<FName, int32> StartingCurrencies;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> LoadoutSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 InventoryCapacity = 32;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 StorageCapacity = 64;

	int32 LevelForExperience(int32 Experience) const;
};
