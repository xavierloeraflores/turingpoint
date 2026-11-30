#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TPActivityContent.generated.h"

UENUM(BlueprintType)
enum class ETPDestination : uint8 { Exchange, City, Floodplain, Substation, Foundry, Archive, Vault, Switchyard, ArcticOutpost };

UENUM(BlueprintType)
enum class ETPObjective : uint8 { Relay, Sweep, Hold, Sequence, Link, Boss, Extract };

UENUM(BlueprintType)
enum class ETPEnemyRole : uint8 { Rifle, Flank, Rush, Heavy, Overseer };

USTRUCT(BlueprintType)
struct FTPEncounterStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) ETPObjective Objective = ETPObjective::Relay;
	// Sectors 0, 1, 2 follow the destination from the landing pad.
	UPROPERTY(EditAnywhere) int32 Sector = 0;
	UPROPERTY(EditAnywhere) FString Instruction;
	// Waves, seconds held, or sequence length according to objective type.
	UPROPERTY(EditAnywhere) int32 Count = 1;
	UPROPERTY(EditAnywhere) int32 SquadSize = 3;
	// Optional time limit. Expiration restarts this encounter at its checkpoint.
	UPROPERTY(EditAnywhere) int32 TimeLimit = 0;
	UPROPERTY(EditAnywhere) TArray<ETPEnemyRole> Composition;
	// Boss shields use the listed relay in each phase (0 = A, 1 = B, 2 = C).
	UPROPERTY(EditAnywhere) TArray<int32> ShieldRelays = {0, 2};
	UPROPERTY(EditAnywhere) bool bGuardShieldRelays = false;
};

USTRUCT(BlueprintType)
struct FTPActivityDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FName Id;
	UPROPERTY(EditAnywhere) FString DisplayName;
	UPROPERTY(EditAnywhere) ETPDestination Destination = ETPDestination::Exchange;
	// Empty for destinations built on the shared Transit canvas.
	UPROPERTY(EditAnywhere) FString MapPackage;
	UPROPERTY(EditAnywhere) FName Faction = TEXT("Reclaimers");
	UPROPERTY(EditAnywhere) int32 Capacity = 3;
	UPROPERTY(EditAnywhere) bool bRepeatable = false;
	UPROPERTY(EditAnywhere) bool bTeamControl = false;
	UPROPERTY(EditAnywhere) int32 ScoreLimit = 35;
	UPROPERTY(EditAnywhere) int32 RoundSeconds = 360;
	UPROPERTY(EditAnywhere) TArray<FTPEncounterStage> Stages;
};

USTRUCT(BlueprintType)
struct FTPEnemyProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) ETPEnemyRole Role = ETPEnemyRole::Rifle;
	UPROPERTY(EditAnywhere) FString Name;
	UPROPERTY(EditAnywhere) float Health = 100;
	UPROPERTY(EditAnywhere) float Speed = 300;
	UPROPERTY(EditAnywhere) float Damage = 10;
	UPROPERTY(EditAnywhere) float Range = 1400;
	UPROPERTY(EditAnywhere) float AttackInterval = 2.6f;
	UPROPERTY(EditAnywhere) float Windup = .55f;
};

UCLASS(Config=Game, DefaultConfig)
class TURINGPOINT_API UTPActivityContent : public UObject
{
	GENERATED_BODY()

public:
	UTPActivityContent();

	// Override in [/Script/turingpoint.TPActivityContent] in game configuration.
	UPROPERTY(Config, EditDefaultsOnly) TArray<FTPActivityDefinition> Activities;
	UPROPERTY(Config, EditDefaultsOnly) TArray<FTPEnemyProfile> Enemies;
	UPROPERTY(Config, EditDefaultsOnly) float HealthPerDifficulty = .35f;
	UPROPERTY(Config, EditDefaultsOnly) float HealthPerAlly = .25f;
	UPROPERTY(Config, EditDefaultsOnly) float DamagePerDifficulty = .15f;
	UPROPERTY(Config, EditDefaultsOnly) int32 ResourceCooldownSeconds = 90;
	UPROPERTY(Config, EditDefaultsOnly) float BossFirstPhase = .66f;
	UPROPERTY(Config, EditDefaultsOnly) float BossSecondPhase = .33f;
	UPROPERTY(Config, EditDefaultsOnly) float WeakPointMultiplier = 2.2f;

	const FTPActivityDefinition* FindActivity(FName Id) const;
	const FTPEnemyProfile& GetEnemy(ETPEnemyRole Role) const;
};
