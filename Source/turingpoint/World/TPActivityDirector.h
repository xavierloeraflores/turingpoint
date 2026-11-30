#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/TPActivityContent.h"
#include "TPActivityDirector.generated.h"

class ATPEncounterEnemy;
class ARevenantEnemy;
class ATPSurvivalIngress;
class APlayerState;
class UTPGrayboxLayout;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FTPWorldPlayerEvent, AController*, Player, FName, EventId, int32, Amount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FTPWorldActivityReward, AController*, Player, FName, ActivityId, int32, Difficulty);

USTRUCT()
struct FTPControlMember
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<APlayerState> Player;
	UPROPERTY() int32 Team = INDEX_NONE;
};

UCLASS()
class TURINGPOINT_API ATPActivityDirector : public AActor
{
	GENERATED_BODY()
public:
	ATPActivityDirector();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure) static TArray<FName> GetActivityIds();
	UFUNCTION(BlueprintPure) static FString GetActivityDisplayName(FName Id);
	UFUNCTION(BlueprintPure) static int32 GetActivityCapacity(FName Id);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void InitializeActivity(FName InActivityId, int32 InDifficulty);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void Interact(APawn* Pawn);
	UFUNCTION(BlueprintCallable) FTransform GetRespawnTransform(AController* Controller);
	UFUNCTION(BlueprintPure) int32 GetPlayerTeam(AController* Controller) const;
	UFUNCTION(BlueprintPure) int32 GetTeamForPlayerState(const APlayerState* Player) const;
	UFUNCTION(BlueprintPure) bool CanDamagePlayer(AController* Attacker, AController* Victim) const;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void ReportPlayerDefeat(AController* Killer, APawn* DefeatedPawn);

	UPROPERTY(BlueprintAssignable) FTPWorldPlayerEvent OnPlayerEvent;
	UPROPERTY(BlueprintAssignable) FTPWorldActivityReward OnActivityReward;
	UPROPERTY(ReplicatedUsing=OnRep_Activity, BlueprintReadOnly) FName ActivityId;
	UPROPERTY(ReplicatedUsing=OnRep_Activity, BlueprintReadOnly) ETPDestination Destination = ETPDestination::Exchange;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 Difficulty = 1;
	UPROPERTY(Replicated, BlueprintReadOnly) FString ObjectiveText;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 ObjectiveProgress = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 ObjectiveTarget = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) FVector ObjectiveLocation = FVector::ZeroVector;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 StageIndex = INDEX_NONE;
	UPROPERTY(Replicated, BlueprintReadOnly) int32 CheckpointSector = 0;
	UPROPERTY(Replicated, BlueprintReadOnly) bool bActivityComplete = false;
	UPROPERTY(Replicated, BlueprintReadOnly) TArray<int32> TeamScores;
	// Absolute server world time, or zero for an untimed objective.
	UPROPERTY(Replicated, BlueprintReadOnly) float Deadline = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UTPGrayboxLayout> Layout;

	FName InteractionTarget(APawn* Pawn, int32& Slot) const;
	void EnemyHit(AController* Source);
	void EnemyDied(ATPEncounterEnemy* Enemy, AController* Source);
	void BossPhaseChanged(ATPEncounterEnemy* Enemy, int32 Phase);
	APawn* SquadContact(FVector ObserverLocation) const;
	void ShareContact(APawn* Target);
	bool IsLivePlayer(const APawn* Pawn) const;
	static const FTPActivityDefinition* Definition(FName Id);

private:
	UFUNCTION() void OnRep_Activity();
	const FTPEncounterStage* Stage() const;
	void BeginStage(int32 Index);
	void AdvanceStage();
	void Complete(int32 WinningTeam = INDEX_NONE);
	void UpdateObjective();
	void SpawnSquad(bool bBoss = false);
	void ClearEnemies();
	int32 ActivePlayers() const;
	void SimulateSecond();
	void TickControl();
	void PrepareSurvival();
	void TickSurvival(float Now);
	void SurvivalEnemyDefeated(ARevenantEnemy* Enemy, AController* Killer);
	void Credit(AController* Player, FName Event, int32 Amount = 1);
	void RegisterParticipant(AController* Player);
	void EnsureTeam(AController* Player);
	void MoveToPad(APawn* Pawn, int32 SectorIndex);
	TArray<AController*> NearPlayers(FVector Center, float Radius) const;
	void ScoreTeam(int32 Team, int32 Points);

	UPROPERTY(Replicated) TArray<FTPControlMember> Members;
	UPROPERTY(Transient) TArray<TObjectPtr<ATPEncounterEnemy>> Enemies;
	TArray<TWeakObjectPtr<ATPSurvivalIngress>> Ingresses;
	TArray<TWeakObjectPtr<ARevenantEnemy>> SurvivalEnemies;
	TSet<TWeakObjectPtr<APlayerState>> Participants;
	TSet<TWeakObjectPtr<APawn>> Defeated;
	struct FPlayerVisits
	{
		float NextUse = 0;
		float NextResource[3] = {};
		bool bReadLog = false;
	};
	TMap<TWeakObjectPtr<APlayerState>, FPlayerVisits> Visits;
	TWeakObjectPtr<APawn> LastContact;
	float LastContactTime = -100;
	float SecondAccumulator = 0;
	float NextWaveTime = 0;
	float RestartTime = 0;
	int32 WavesSent = 0;
	int32 SpawnOrdinal = 0;
	int32 SequenceSeed = 0;
	int32 BossUnlockSlot = INDEX_NONE;
	int32 RequiredPlates = 1;
	UPROPERTY(Replicated) bool bRoundStarted = false;
	TOptional<ETPDestination> BuiltDestination;
};
