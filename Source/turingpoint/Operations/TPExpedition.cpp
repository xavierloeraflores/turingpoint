#include "Operations/TPExpedition.h"
#include "Operations/TPFieldInterface.h"
#include "Operations/TPSessions.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "World/TPWeather.h"
#include "World/TPWeatherParticles.h"
#include "Camera/CameraActor.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

static ATPActivityDirector* FindDirector(const UWorld* World)
{
	for (TActorIterator<ATPActivityDirector> It(World); It; ++It) return *It;
	return nullptr;
}

float ATPExpeditionPawn::TakeDamage(float Damage, const FDamageEvent& Event, AController* Source, AActor* Causer)
{
	if (Source && Source->IsPlayerController() && Source != GetController())
	{
		const ATPActivityDirector* Director = FindDirector(GetWorld());
		if (!Director || !Director->CanDamagePlayer(Source, GetController())) return 0;
	}
	return Super::TakeDamage(Damage, Event, Source, Causer);
}

ATPExpeditionState::ATPExpeditionState()
{
	Progression = CreateDefaultSubobject<UTPProgressionComponent>(TEXT("Progression"));
}

void ATPExpeditionState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPExpeditionState, Fireteam);
	DOREPLIFETIME(ATPExpeditionState, bLeadsFireteam);
}

void ATPExpeditionState::SyncLoadout()
{
	ATPGuardianCharacter* Guardian = Cast<ATPGuardianCharacter>(GetPawn());
	if (!HasAuthority() || !Guardian || ProfileIdentity.IsEmpty()) return;
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FTPGearModifier Mods = Progression->GetEquippedModifiers(Slot);
		const FTPGearItem* Item = Progression->GetProfile().Gear.FindByPredicate([Slot](const FTPGearItem& Gear)
		{
			return Gear.bEquipped && !Gear.bStored && static_cast<int32>(Gear.Slot) == Slot;
		});
		Guardian->SetSlotModifiers(Slot, Mods.DamageMultiplier, Mods.ReloadMultiplier, Mods.ShieldBonus,
			Item ? Item->UpgradeRank : 0, Item ? static_cast<ETPWeaponRarity>(Item->Rarity) : ETPWeaponRarity::Common,
			Progression->GetEquippedWeaponId(Slot));
	}
	// A profile update can replace gear in any slot while preserving the player's current selection.
	Guardian->ApplyProfileLoadout(Progression->GetClassId(), NAME_None, Progression->GetPower());
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Melee, Progression->HasAbility(TEXT("Melee")));
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Grenade, Progression->HasAbility(TEXT("Grenade")));
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Class, Progression->HasAbility(TEXT("ClassAbility")));
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Ultimate, Progression->HasAbility(TEXT("Ultimate")));
}

ATPActivityDirector* ATPExpeditionController::GetDirector() const { return FindDirector(GetWorld()); }

void ATPExpeditionController::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) GetWorldTimerManager().SetTimer(PromptTimer, this, &ThisClass::UpdateInteractionPrompt, .12f, true);
	if (!IsLocalController()) return;
	BindNarrative();
	GConfig->GetFloat(TEXT("TuringPoint.Display"),TEXT("FOV"),BaseFOV,GGameUserSettingsIni);
	GConfig->GetFloat(TEXT("TuringPoint.Display"),TEXT("InterfaceScale"),InterfaceScale,GGameUserSettingsIni);
	BaseFOV = FMath::Clamp(BaseFOV, 65.f, 115.f);
	InterfaceScale = FMath::Clamp(InterfaceScale,.85f,1.35f);
	if (auto* Guardian = Cast<ATPGuardianCharacter>(GetPawn())) Guardian->SetBaseFOV(BaseFOV);
	if (GetLocalPlayer() && GetLocalPlayer()->ViewportClient)
	{
		FActorSpawnParameters Spawn;
		Spawn.Owner = this;
		GetWorld()->SpawnActor<ATPWeatherParticles>(Spawn);
		// Travel replaces the controller, but the viewport can still be in the old director's UI-only mode.
		bShowMouseCursor = false;
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(this, true);
		Interface = CreateWidget<UTPFieldInterface>(this, UTPFieldInterface::StaticClass());
		if (Interface) Interface->AddToPlayerScreen();
	}
}

void ATPExpeditionController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ATPExpeditionController, InteractionPrompt, COND_OwnerOnly);
}

void ATPExpeditionController::UpdateInteractionPrompt()
{
	const auto* Director = GetDirector();
	int32 Slot;
	const FName Target = Director ? Director->InteractionTarget(GetPawn(), Slot) : NAME_None;
	if (Target != InteractionPrompt)
	{
		InteractionPrompt = Target;
		ForceNetUpdate();
	}
}

void ATPExpeditionController::BindNarrative()
{
	if (IsLocalController())
		if (auto* State = GetExpeditionState())
			State->Progression->OnCinematicRequested.AddUniqueDynamic(this, &ThisClass::ShowCinematic);
}

void ATPExpeditionController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	BindNarrative();
}

void ATPExpeditionController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ThisClass::ToggleDirector);
	InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &ThisClass::ToggleDirector);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::ServerInteract);
	InputComponent->BindKey(EKeys::Gamepad_DPad_Right, IE_Pressed, this, &ThisClass::ServerInteract);
}

void ATPExpeditionController::ToggleDirector() { if (Interface) Interface->SetMenuOpen(!Interface->IsMenuOpen()); }
void ATPExpeditionController::SetFieldOfView(float Degrees)
{
	BaseFOV = FMath::Clamp(Degrees,65.f,115.f);
	if (auto* Guardian = Cast<ATPGuardianCharacter>(GetPawn())) Guardian->SetBaseFOV(BaseFOV);
	GConfig->SetFloat(TEXT("TuringPoint.Display"), TEXT("FOV"),BaseFOV,GGameUserSettingsIni);
	GConfig->Flush(false,GGameUserSettingsIni);
}
void ATPExpeditionController::SetInterfaceScale(float Scale)
{
	InterfaceScale = FMath::Clamp(Scale,.85f,1.35f);
	GConfig->SetFloat(TEXT("TuringPoint.Display"), TEXT("InterfaceScale"),InterfaceScale,GGameUserSettingsIni);
	GConfig->Flush(false,GGameUserSettingsIni);
}

void ATPExpeditionController::OnPossess(APawn* NewPawn)
{
	Super::OnPossess(NewPawn);
	if (auto* Guardian = Cast<ATPGuardianCharacter>(NewPawn))
	{
		Guardian->OnGuardianDowned.AddUniqueDynamic(this, &ThisClass::GuardianDowned);
		if (IsLocalController()) Guardian->SetBaseFOV(BaseFOV);
		if (auto* State = GetExpeditionState()) State->SyncLoadout();
	}
}
void ATPExpeditionController::AcknowledgePossession(APawn* NewPawn)
{
	Super::AcknowledgePossession(NewPawn);
	if (auto* Guardian = Cast<ATPGuardianCharacter>(NewPawn)) Guardian->SetBaseFOV(BaseFOV);
}
void ATPExpeditionController::GuardianDowned(ATPGuardianCharacter* Guardian, AController* Attacker)
{
	if (!HasAuthority() || Guardian != GetPawn()) return;
	if (auto* Director = GetDirector()) Director->ReportPlayerDefeat(Attacker, Guardian);
	GetWorldTimerManager().SetTimer(RespawnTimer,this,&ThisClass::Respawn,4.f,false);
}
void ATPExpeditionController::Respawn()
{
	if (APawn* Previous = GetPawn())
	{
		UnPossess();
		Previous->Destroy();
	}
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATPExpeditionMode>()) Mode->RestartPlayer(this);
}

void ATPExpeditionController::ServerInteract_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	auto* Guardian = Cast<ATPGuardianCharacter>(GetPawn());
	if (!Guardian || Guardian->GetGuardianHUDState().bDowned || Now < NextInteract) return;
	NextInteract = Now + .22;
	if (auto* Director = GetDirector())
	{
		Director->Interact(Guardian);
	}
}

void ATPExpeditionController::ServerLaunch_Implementation(FName Activity, int32 Difficulty)
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATPExpeditionMode>()) Mode->Launch(this,Activity,Difficulty);
}

void ATPExpeditionController::ServerInvite_Implementation(ATPExpeditionState* Target)
{
	auto* Self = GetExpeditionState();
	auto* Receiver = Target ? Cast<ATPExpeditionController>(Target->GetOwner()) : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Self || !Self->bLeadsFireteam || !Receiver || Target->GetWorld()!=GetWorld() ||
		Self->Fireteam == Target->Fireteam || Now < NextInvite) return;
	NextInvite = Now + 2.;
	Receiver->PendingInvite = Self;
	Receiver->InviteExpires = Now + 30.;
	Receiver->ClientNotice(Self->GetPlayerName()+TEXT(" invited you. Open Fireteam to accept within 30 seconds."));
	ClientNotice(TEXT("Fireteam invitation sent."));
}
void ATPExpeditionController::ServerAcceptInvite_Implementation()
{
	auto* Self = GetExpeditionState();
	auto* Leader = PendingInvite.Get();
	PendingInvite.Reset();
	if (!Leader || !Leader->bLeadsFireteam || !Self || GetWorld()->GetTimeSeconds() > InviteExpires)
	{
		ClientNotice(TEXT("No current invitation."));
		return;
	}
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATPExpeditionMode>()) Mode->LeaveTeam(Self);
	Self->Fireteam = Leader->Fireteam;
	Self->bLeadsFireteam = false;
	Self->ForceNetUpdate();
	ClientNotice(TEXT("Fireteam joined."));
}
void ATPExpeditionController::ServerLeaveFireteam_Implementation()
{
	auto* Mode = GetWorld()->GetAuthGameMode<ATPExpeditionMode>();
	auto* Self = GetExpeditionState();
	if (!Mode || !Self) return;
	Mode->LeaveTeam(Self);
	Mode->FormSoloTeam(Self);
	ClientNotice(TEXT("You are now solo."));
}
void ATPExpeditionController::ClientNotice_Implementation(const FString& Message) { Notice = Message; }

void ATPExpeditionController::ClientRequestProfile_Implementation()
{
	if (!IsLocalController() || !GetLocalPlayer()) return;
	// Null LAN has no identity service. Persist a random, private capability per host and local seat.
	// The capability travels only in this controller's RPC, never in a travel URL or public PlayerState.
	FString Host = TEXT("local");
	if (!HasAuthority())
	{
		UNetDriver* Driver = GetWorld()->GetNetDriver();
		if (!Driver || !Driver->ServerConnection) return;
		Host = Driver->ServerConnection->LowLevelGetRemoteAddress(false).ToLower();
		if (Host.IsEmpty()) return;
	}
	int32 Seat = GetLocalPlayer()->GetControllerId();
	FParse::Value(FCommandLine::Get(),TEXT("TPUserIndex="),Seat);
#if WITH_EDITOR
	if (auto* Context = GEngine->GetWorldContextFromWorld(GetWorld()); Context && Context->PIEInstance >= 0)
		Seat += Context->PIEInstance * 8;
#endif
	const FString Key = ITPProfileStore::KeyForIdentity(Host) + FString::FromInt(Seat);
	FString Saved;
	FGuid Proof;
	if (!GConfig->GetString(TEXT("TuringPoint.LocalProfiles"), *Key, Saved,GGameUserSettingsIni) || !FGuid::Parse(Saved,Proof))
	{
		Proof = FGuid::NewGuid();
		GConfig->SetString(TEXT("TuringPoint.LocalProfiles"),*Key,*Proof.ToString(),GGameUserSettingsIni);
		GConfig->Flush(false,GGameUserSettingsIni);
	}
	ServerIdentify(Proof);
}
void ATPExpeditionController::ServerIdentify_Implementation(FGuid Proof)
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATPExpeditionMode>()) Mode->Identify(this,Proof);
}
void ATPExpeditionController::ClientRoute_Implementation(const FString& Address)
{
	ClientTravel(Address,TRAVEL_Absolute);
}

void ATPExpeditionController::ShowCinematic(FName Id)
{
	if (!IsLocalController() || !GetPawn() || !GetExpeditionState()) return;
	const FTPCinematicShot* Shot = GetExpeditionState()->Progression->GetCatalog().Cinematics.Find(Id);
	if (!Shot) return;
	Notice = Shot->Transmission.ToString();
	const FTransform Pose = GetPawn()->GetActorTransform();
	FVector Eye = Pose.TransformPosition(Shot->CameraOffset);
	const FVector Target = Pose.TransformPosition(Shot->LookAtOffset);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NarrativeCamera),false,GetPawn());
	if (GetWorld()->LineTraceSingleByChannel(Hit,Target,Eye,ECC_Visibility,Params)) Eye = Hit.ImpactPoint + Hit.ImpactNormal * 10;
	if (auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye,(Target-Eye).Rotation()))
	{
		SetViewTargetWithBlend(Camera,.35f);
		const float Seconds = FMath::Clamp(Shot->Seconds, .5f, 15.f);
		Camera->SetLifeSpan(Seconds + .6f);
		GetWorldTimerManager().SetTimer(CinematicTimer,FTimerDelegate::CreateWeakLambda(this,[this]()
		{
			if (GetPawn()) SetViewTargetWithBlend(GetPawn(),.45f);
		}),Seconds,false);
	}
}

ATPExpeditionMode::ATPExpeditionMode()
{
	DefaultPawnClass = ATPExpeditionPawn::StaticClass();
	PlayerControllerClass = ATPExpeditionController::StaticClass();
	PlayerStateClass = ATPExpeditionState::StaticClass();
}
void ATPExpeditionMode::InitGameState()
{
	Super::InitGameState();
	FName Activity(*UGameplayStatics::ParseOption(OptionsString,TEXT("Activity")));
	const auto* Requested = ATPActivityDirector::Definition(Activity);
	if (!Requested || !Requested->MapPackage.IsEmpty()) Activity = TEXT("Hub");
	const FString Level = UGameplayStatics::GetCurrentLevelName(this);
	for (const auto& Entry : GetDefault<UTPActivityContent>()->Activities)
	{
		if (!Entry.MapPackage.IsEmpty() && FPackageName::GetShortName(Entry.MapPackage) == Level)
		{
			Activity = Entry.Id;
			break;
		}
	}
	int32 Difficulty = FMath::Clamp(UGameplayStatics::GetIntOption(OptionsString,TEXT("Difficulty"),1),1,4);
	Director = GetWorld()->SpawnActor<ATPActivityDirector>();
	if (!Director) return;
	Director->OnPlayerEvent.AddDynamic(this,&ThisClass::PlayerEvent);
	Director->OnActivityReward.AddDynamic(this,&ThisClass::Reward);
	Director->InitializeActivity(Activity,Difficulty);
	if (auto* Weather = GetWorld()->SpawnActor<ATPWeather>())
	{
		Weather->SetWeather(ATPWeather::Forecast(Director->Destination,
			UGameplayStatics::ParseOption(OptionsString, TEXT("Weather"))));
	}
	if (GameSession) GameSession->MaxPlayers = ATPActivityDirector::GetActivityCapacity(Activity);
}
void ATPExpeditionMode::SetWeather(FString PresetName)
{
	const int64 Value = StaticEnum<ETPWeather>()->GetValueByNameString(PresetName);
	if (Value < 0 || Value > int64(ETPWeather::Snow))
	{
		UE_LOG(LogTemp, Warning, TEXT("SetWeather accepts Sunny, Cloudy, Windy, Rain, Storm or Snow."));
		return;
	}
	for (TActorIterator<ATPWeather> It(GetWorld()); It; ++It)
	{
		It->SetWeather(static_cast<ETPWeather>(Value));
		break;
	}
}
void ATPExpeditionMode::BeginPlay()
{
	Super::BeginPlay();
	if (Director) GetGameInstance()->GetSubsystem<UTPSessions>()->Advertise(Director->ActivityId,
		ATPActivityDirector::GetActivityCapacity(Director->ActivityId));
}
void ATPExpeditionMode::PreLogin(const FString& Options, const FString& Address,const FUniqueNetIdRepl& Id,FString& Error)
{
	Super::PreLogin(Options,Address,Id,Error);
	if (bTravelling) Error = TEXT("Instance is changing destinations.");
	if (Director && GetNumPlayers() >= ATPActivityDirector::GetActivityCapacity(Director->ActivityId))
		Error = TEXT("Instance is full.");
}
FString ATPExpeditionMode::InitNewPlayer(APlayerController* PC,const FUniqueNetIdRepl& Id,const FString& Options,const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(PC,Id,Options,Portal);
	FGuid Arrival;
	if (Error.IsEmpty() && FGuid::Parse(UGameplayStatics::ParseOption(Options,TEXT("Rendezvous")),Arrival) && Arrival.IsValid())
		Arrivals.Add(PC,Arrival);
	return Error;
}
void ATPExpeditionMode::PostLogin(APlayerController* PC)
{
	Super::PostLogin(PC);
	if (auto* Expedition = Cast<ATPExpeditionController>(PC)) Expedition->ClientRequestProfile();
}
void ATPExpeditionMode::FormSoloTeam(ATPExpeditionState* Player)
{
	Player->Fireteam = FGuid::NewGuid();
	Player->bLeadsFireteam = true;
	Player->ForceNetUpdate();
}
void ATPExpeditionMode::LeaveTeam(ATPExpeditionState* Player)
{
	if (Player->bLeadsFireteam && Player->Fireteam.IsValid())
	{
		for (APlayerState* Other : GameState->PlayerArray)
		{
			auto* Member = Cast<ATPExpeditionState>(Other);
			if (Member && Member != Player && Member->Fireteam == Player->Fireteam)
			{
				Member->bLeadsFireteam = true;
				Member->ForceNetUpdate();
				break;
			}
		}
	}
	Player->Fireteam.Invalidate();
	Player->bLeadsFireteam = false;
}
void ATPExpeditionMode::Logout(AController* Player)
{
	if (auto* State = Player->GetPlayerState<ATPExpeditionState>()) LeaveTeam(State);
	Arrivals.Remove(Cast<APlayerController>(Player));
	Super::Logout(Player);
}
void ATPExpeditionMode::Identify(ATPExpeditionController* PC,const FGuid& Proof)
{
	auto* State = PC->GetExpeditionState();
	if (!State || !Proof.IsValid() || !State->ProfileIdentity.IsEmpty()) return;
	const FString Identity = TEXT("local-capability/") + ITPProfileStore::KeyForIdentity(Proof.ToString());
	for (APlayerState* Other : GameState->PlayerArray)
	{
		auto* Existing = Cast<ATPExpeditionState>(Other);
		if (Existing && Existing != State && Existing->ProfileIdentity == Identity)
		{
			GameSession->KickPlayer(PC,FText::FromString(TEXT("Profile already connected.")));
			return;
		}
	}
	if (!State->Progression->InitializeProfile(Identity))
	{
		PC->ClientNotice(TEXT("Profile could not be opened. Reconnect to retry."));
		return;
	}
	State->ProfileIdentity = Identity;
	State->Progression->OnProfileChanged.AddUniqueDynamic(State,&ATPExpeditionState::SyncLoadout);
	FormSoloTeam(State);
	auto* Sessions = GetGameInstance()->GetSubsystem<UTPSessions>();
	TPair<FGuid,bool> Saved;
	if (Sessions->RosterExpires >= FPlatformTime::Seconds() && Sessions->TravellingRoster.RemoveAndCopyValue(Identity,Saved))
	{
		State->Fireteam = Saved.Key;
		bool bHasLeader = false;
		for (APlayerState* Other : GameState->PlayerArray)
		{
			auto* Member = Cast<ATPExpeditionState>(Other);
			if (!Member || Member == State || Member->Fireteam != Saved.Key || !Member->bLeadsFireteam) continue;
			bHasLeader = true;
			if (Saved.Value)
			{
				Member->bLeadsFireteam = false;
				Member->ForceNetUpdate();
			}
		}
		State->bLeadsFireteam = Saved.Value || !bHasLeader;
	}
	else if (FGuid* Ticket = Arrivals.Find(PC))
	{
		const double Now = FPlatformTime::Seconds();
		for (auto It = ArrivalTeams.CreateIterator(); It; ++It)
			if (It.Value().Value < Now) It.RemoveCurrent();
		if (auto* Group = ArrivalTeams.Find(*Ticket))
		{
			const FGuid Team = Group->Key;
			for (APlayerState* Other : GameState->PlayerArray)
			{
				if (auto* Member = Cast<ATPExpeditionState>(Other); Member && Member->Fireteam == Team)
				{
					State->Fireteam = Team;
					State->bLeadsFireteam = false;
					break;
				}
			}
		}
		ArrivalTeams.FindOrAdd(*Ticket) = {State->Fireteam, Now + 90.};
	}
	Arrivals.Remove(PC);
	State->ForceNetUpdate();
	if (!PC->GetPawn()) HandleStartingNewPlayer(PC);
	else State->SyncLoadout();
}
void ATPExpeditionMode::RestartPlayer(AController* Player)
{
	if (Player && Player->IsPlayerController())
	{
		const auto* State = Player->GetPlayerState<ATPExpeditionState>();
		if (!State || State->ProfileIdentity.IsEmpty()) return;
	}
	if (Director && Player) RestartPlayerAtTransform(Player,Director->GetRespawnTransform(Player));
	else Super::RestartPlayer(Player);
}
void ATPExpeditionMode::PlayerEvent(AController* Player,FName Event,int32 Amount)
{
	auto* State = Player ? Player->GetPlayerState<ATPExpeditionState>() : nullptr;
	if (!State || State->ProfileIdentity.IsEmpty()) return;
	if (Event == TEXT("EnemyKill")) Event = TEXT("EnemyDefeated");
	else if (Event == TEXT("BossKill")) Event = TEXT("BossDefeated");
	else if (Event == TEXT("Lore")) Event = TEXT("LoreFound");
	else if (Event == TEXT("Vendor")) Event = TEXT("TalkArchivist");
	State->Progression->RecordEvent(Event,Amount);
}
void ATPExpeditionMode::Reward(AController* Player,FName Activity,int32 Difficulty)
{
	if (auto* State = Player ? Player->GetPlayerState<ATPExpeditionState>() : nullptr)
		State->Progression->GrantActivityReward(Activity,Difficulty);
}
void ATPExpeditionMode::Launch(ATPExpeditionController* Leader,FName Activity,int32 Difficulty)
{
	auto* State = Leader->GetExpeditionState();
	const int32 Capacity = ATPActivityDirector::GetActivityCapacity(Activity);
	if (bTravelling || !State || !State->bLeadsFireteam || Capacity < 1 || Difficulty < 1 || Difficulty > 4) return;
	TArray<ATPExpeditionController*> Crew;
	int32 Population = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = Cast<ATPExpeditionController>(It->Get());
		if (!PC) continue;
		++Population;
		if (auto* Member = PC->GetExpeditionState(); Member && Member->Fireteam == State->Fireteam) Crew.Add(PC);
	}
	if (Crew.Num() > Capacity) { Leader->ClientNotice(TEXT("This destination has fewer seats than your fireteam.")); return; }
	for (const auto& Route : InstanceRoutes)
	{
		if (Route.Activity != Activity || Route.Difficulty != Difficulty || Route.Address.IsEmpty()) continue;
		if (GetNetMode() == NM_ListenServer && Crew.Contains(GetWorld()->GetFirstPlayerController<ATPExpeditionController>()))
		{
			Leader->ClientNotice(TEXT("The listen host must stay with this server. Use a dedicated hub for routed departures."));
			return;
		}
		const FString URL = Route.Address + TEXT("?Rendezvous=") + FGuid::NewGuid().ToString();
		for (auto* Member : Crew) Member->ClientRoute(URL);
		return;
	}
	if (Crew.Num() != Population)
	{
		Leader->ClientNotice(TEXT("Invite the other players or choose a destination with a configured instance."));
		return;
	}
	auto* Sessions = GetGameInstance()->GetSubsystem<UTPSessions>();
	Sessions->TravellingRoster.Reset();
	Sessions->RosterExpires = FPlatformTime::Seconds() + 90.;
	for (auto* Member : Crew)
	{
		auto* Profile = Member->GetExpeditionState();
		Sessions->TravellingRoster.Add(Profile->ProfileIdentity,TPair<FGuid,bool>(Profile->Fireteam,Profile->bLeadsFireteam));
	}
	const FString& Package = ATPActivityDirector::Definition(Activity)->MapPackage;
	FString URL = FString::Printf(TEXT("%s?Activity=%s?Difficulty=%d"),Package.IsEmpty() ? UTPSessions::TransitMap : *Package,*Activity.ToString(),Difficulty);
	if (GetNetMode() == NM_ListenServer) URL += TEXT("?listen");
	bTravelling = GetWorld()->ServerTravel(URL,true);
	if (!bTravelling) Leader->ClientNotice(TEXT("Destination travel failed."));
}
