#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Guardian/TPGuardianCharacter.h"
#include "TPExpedition.generated.h"

class ATPActivityDirector;
class UTPFieldInterface;
class UTPProgressionComponent;

UCLASS()
class ATPExpeditionPawn : public ATPGuardianCharacter
{
	GENERATED_BODY()
public:
	virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
};

UCLASS()
class ATPExpeditionState : public APlayerState
{
	GENERATED_BODY()
public:
	ATPExpeditionState();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UTPProgressionComponent> Progression;
	UPROPERTY(Replicated) FGuid Fireteam;
	UPROPERTY(Replicated) bool bLeadsFireteam = false;
	// Only the authority has the persisted identity. Public party IDs carry no profile rights.
	FString ProfileIdentity;
	UFUNCTION() void SyncLoadout();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

UCLASS()
class ATPExpeditionController : public APlayerController
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* NewPawn) override;
	virtual void AcknowledgePossession(APawn* NewPawn) override;
	virtual void OnRep_PlayerState() override;
	ATPActivityDirector* GetDirector() const;
	ATPExpeditionState* GetExpeditionState() const { return GetPlayerState<ATPExpeditionState>(); }
	void ToggleDirector();
	void SetFieldOfView(float Degrees);
	float BaseFOV = 90.f;
	float InterfaceScale = 1.f;
	void SetInterfaceScale(float Scale);
	FString Notice;
	UPROPERTY(Replicated) FName InteractionPrompt;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(Server, Reliable) void ServerInteract();
	UFUNCTION(Server, Reliable) void ServerLaunch(FName Activity, int32 Difficulty);
	UFUNCTION(Server, Reliable) void ServerInvite(ATPExpeditionState* Target);
	UFUNCTION(Server, Reliable) void ServerAcceptInvite();
	UFUNCTION(Server, Reliable) void ServerLeaveFireteam();
	UFUNCTION(Client, Reliable) void ClientNotice(const FString& Message);
	UFUNCTION(Client, Reliable) void ClientRequestProfile();
	UFUNCTION(Server, Reliable) void ServerIdentify(FGuid Proof);
	UFUNCTION(Client, Reliable) void ClientRoute(const FString& Address);
	UFUNCTION() void ShowCinematic(FName Id);
	UFUNCTION() void GuardianDowned(ATPGuardianCharacter* Guardian, AController* Attacker);

	TWeakObjectPtr<ATPExpeditionState> PendingInvite;
	double InviteExpires = 0;
private:
	UPROPERTY(Transient) TObjectPtr<UTPFieldInterface> Interface;
	double NextInteract = 0, NextInvite = 0;
	void UpdateInteractionPrompt();
	FTimerHandle PromptTimer;
	FTimerHandle RespawnTimer;
	FTimerHandle CinematicTimer;
	void BindNarrative();
	void Respawn();
};

/** Administrators can assign a running destination server for parties leaving a shared hub. */
USTRUCT()
struct FTPInstanceRoute
{
	GENERATED_BODY()
	UPROPERTY() FName Activity;
	UPROPERTY() int32 Difficulty = 1;
	UPROPERTY() FString Address;
};

UCLASS(Config=Game)
class ATPExpeditionMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ATPExpeditionMode();
	UFUNCTION(Exec) void SetWeather(FString PresetName);
	virtual void InitGameState() override;
	virtual void BeginPlay() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& Id, FString& Error) override;
	virtual FString InitNewPlayer(APlayerController* PC, const FUniqueNetIdRepl& Id, const FString& Options, const FString& Portal) override;
	virtual void PostLogin(APlayerController* PC) override;
	virtual void Logout(AController* Exiting) override;
	virtual void RestartPlayer(AController* Player) override;
	void Identify(ATPExpeditionController* PC, const FGuid& Proof);
	void Launch(ATPExpeditionController* Leader, FName Activity, int32 Difficulty);
	void FormSoloTeam(ATPExpeditionState* Player);
	void LeaveTeam(ATPExpeditionState* Player);
	UPROPERTY() TObjectPtr<ATPActivityDirector> Director;
private:
	UPROPERTY(Config) TArray<FTPInstanceRoute> InstanceRoutes;
	UFUNCTION() void PlayerEvent(AController* Player, FName Event, int32 Amount);
	UFUNCTION() void Reward(AController* Player, FName Activity, int32 Difficulty);
	TMap<TWeakObjectPtr<APlayerController>, FGuid> Arrivals;
	TMap<FGuid, TPair<FGuid, double>> ArrivalTeams;
	bool bTravelling = false;
};
