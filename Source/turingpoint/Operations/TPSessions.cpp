#include "Operations/TPSessions.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"

const TCHAR* const UTPSessions::TransitMap = TEXT("/Game/Operations/Transit");
static const FName ActivitySetting(TEXT("TURING_ACTIVITY"));

void UTPSessions::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	NetworkHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::NetworkFailure);
	TravelHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::TravelFailure);
}

void UTPSessions::Deinitialize()
{
	GEngine->OnNetworkFailure().Remove(NetworkHandle);
	GEngine->OnTravelFailure().Remove(TravelHandle);
	ResetOperation();
	Sessions.Reset();
	Super::Deinitialize();
}

bool UTPSessions::ConnectInterface()
{
	IOnlineSubsystem* OnlineService = Online::GetSubsystem(GetWorld());
	Sessions = OnlineService ? OnlineService->GetSessionInterface() : nullptr;
	if (!Sessions.IsValid()) Failure(TEXT("Session discovery is unavailable."));
	return Sessions.IsValid();
}

void UTPSessions::ResetOperation()
{
	if (Sessions)
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreatedHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FoundHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinedHandle);
	}
	Search.Reset();
	Operation = EOperation::Idle;
}

void UTPSessions::Failure(const FString& Message)
{
	ResetOperation();
	Status = Message;
}

void UTPSessions::HostHub()
{
	if (IsBusy() || GetWorld()->GetNetMode() != NM_Standalone) return;
	if (!ConnectInterface()) return;
	Status = TEXT("Opening a shared hub…");
	UGameplayStatics::OpenLevel(GetWorld(), FName(TransitMap), true, TEXT("listen"));
}

void UTPSessions::Advertise(FName ActivityId, int32 Capacity)
{
	if (GetWorld()->GetNetMode() == NM_Standalone || GetWorld()->GetNetMode() == NM_Client || !ConnectInterface()) return;
	if (FOnlineSessionSettings* Existing = Sessions->GetSessionSettings(NAME_GameSession))
	{
		Existing->Set(ActivitySetting, ActivityId.ToString(), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Existing->NumPublicConnections = Capacity;
		if (auto* Lobby = Sessions->GetNamedSession(NAME_GameSession))
			Lobby->NumOpenPublicConnections = FMath::Max(0, Capacity - Lobby->RegisteredPlayers.Num());
		Sessions->UpdateSession(NAME_GameSession, *Existing);
		return;
	}
	if (IsBusy()) return;
	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = true;
	Settings.bIsDedicated = GetWorld()->GetNetMode() == NM_DedicatedServer;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.NumPublicConnections = Capacity;
	Settings.Set(ActivitySetting, ActivityId.ToString(), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Operation = EOperation::Creating;
	CreatedHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::Created));
	if (!Sessions->CreateSession(0, NAME_GameSession, Settings)) Failure(TEXT("Could not advertise this instance."));
}

void UTPSessions::Created(FName Name, bool bSuccess)
{
	if (Name != NAME_GameSession) return;
	ResetOperation();
	if (bSuccess) Sessions->StartSession(Name);
	Status = bSuccess ? TEXT("Open for LAN fireteams.") : TEXT("Session advertisement failed.");
}

void UTPSessions::Matchmake(FName ActivityId)
{
	if (IsBusy() || !ConnectInterface()) return;
	if (GetWorld()->GetNetMode() != NM_Standalone || Sessions->GetNamedSession(NAME_GameSession))
	{
		Status = TEXT("Leave the current network session before searching.");
		return;
	}
	RequestedActivity = ActivityId;
	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = true;
	Search->MaxSearchResults = 100;
	Status = TEXT("Searching LAN instances…");
	Operation = EOperation::Finding;
	FoundHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::Found));
	if (!Sessions->FindSessions(0, Search.ToSharedRef())) Failure(TEXT("Could not start LAN discovery."));
}

void UTPSessions::Found(bool bSuccess)
{
	if (!Search || Operation != EOperation::Finding) return;
	TOptional<FOnlineSessionSearchResult> Best;
	for (const FOnlineSessionSearchResult& Result : Search->SearchResults)
	{
		FString Activity;
		if (bSuccess && Result.IsValid() && Result.Session.NumOpenPublicConnections > 0 &&
			Result.Session.SessionSettings.Get(ActivitySetting, Activity) && FName(*Activity) == RequestedActivity &&
			(!Best || Result.PingInMs < Best->PingInMs))
		{
			Best = Result;
		}
	}
	ResetOperation();
	if (!Best)
	{
		Status = bSuccess ? TEXT("No open instance for this destination.") : TEXT("LAN discovery failed.");
		return;
	}
	Status = TEXT("Joining instance…");
	Operation = EOperation::Joining;
	JoinedHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::Joined));
	if (!Sessions->JoinSession(0, NAME_GameSession, *Best)) Failure(TEXT("Could not join that instance."));
}

void UTPSessions::Joined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
	if (Name != NAME_GameSession) return;
	ResetOperation();
	FString Address;
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (Result == EOnJoinSessionCompleteResult::Success && PC && Sessions->GetResolvedConnectString(Name, Address))
	{
		Status.Reset();
		PC->ClientTravel(Address, TRAVEL_Absolute);
		return;
	}
	if (Sessions->GetNamedSession(Name)) Sessions->DestroySession(Name);
	Status = TEXT("Instance unavailable. Search again.");
}

void UTPSessions::Leave()
{
	if (IsBusy()) return;
	if (ConnectInterface() && Sessions->GetNamedSession(NAME_GameSession))
	{
		Operation = EOperation::Leaving;
		if (Sessions->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::Left))) return;
	}
	Left(NAME_GameSession, true);
}

void UTPSessions::Left(FName Name, bool bSuccess)
{
	ResetOperation();
	Status = bSuccess ? FString() : TEXT("Session closed locally.");
	UGameplayStatics::OpenLevel(GetWorld(), FName(TransitMap), true);
}

void UTPSessions::NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	if (World->GetNetMode() == NM_Client || Type == ENetworkFailure::PendingConnectionFailure)
	{
		Failure(Error);
		if (Sessions && Sessions->GetNamedSession(NAME_GameSession)) Sessions->DestroySession(NAME_GameSession);
	}
}

void UTPSessions::TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	Failure(Error);
	if (World->GetNetMode() != NM_DedicatedServer && Sessions && Sessions->GetNamedSession(NAME_GameSession))
		Sessions->DestroySession(NAME_GameSession);
}
