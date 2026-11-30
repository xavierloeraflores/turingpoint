#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "TPSessions.generated.h"

// The same advertised activity ID is used by LAN discovery and dedicated instances.
UCLASS()
class UTPSessions : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static const TCHAR* const TransitMap;
	void HostHub();
	void Matchmake(FName ActivityId);
	void Leave();
	void Advertise(FName ActivityId, int32 Capacity);
	virtual void Deinitialize() override;

	FString Status;
	// One travel only. Non-seamless travel obtains fresh PlayerStates and reopens the same profiles.
	TMap<FString, TPair<FGuid, bool>> TravellingRoster;
	double RosterExpires = 0;
	bool IsBusy() const { return Operation != EOperation::Idle; }

private:
	enum class EOperation { Idle, Creating, Finding, Joining, Leaving };
	EOperation Operation = EOperation::Idle;
	IOnlineSessionPtr Sessions;
	TSharedPtr<class FOnlineSessionSearch> Search;
	FName RequestedActivity;
	FDelegateHandle CreatedHandle, FoundHandle, JoinedHandle, NetworkHandle, TravelHandle;
	bool ConnectInterface();
	void ResetOperation();
	void Failure(const FString& Message);
	void Created(FName Name, bool bSuccess);
	void Found(bool bSuccess);
	void Joined(FName Name, EOnJoinSessionCompleteResult::Type Result);
	void Left(FName Name, bool bSuccess);
	void NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
};
