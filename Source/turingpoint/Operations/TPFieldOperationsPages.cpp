#include "Operations/TPFieldMenu.h"

#include "Operations/TPExpedition.h"
#include "Operations/TPFieldStyle.h"
#include "Operations/TPSessions.h"
#include "Progression/TPProgressionComponent.h"
#include "World/TPActivityDirector.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"

using namespace TPFieldStyle;

void STPFieldMenu::Destinations()
{
	if (!Owner.IsValid()) return;
	const auto* Director = Owner->GetDirector();
	const auto* Self = Owner->GetExpeditionState();
	const auto Ids = ATPActivityDirector::GetActivityIds();
	if (!Ids.Contains(Destination))
		Destination = Director && Ids.Contains(Director->ActivityId) ? Director->ActivityId : Ids.IsEmpty() ? NAME_None : Ids[0];
	auto* Sessions = Owner->GetGameInstance()->GetSubsystem<UTPSessions>();
	const bool bAvailable = Sessions && !Sessions->IsBusy();
	const bool bSoloWorld = Owner->GetNetMode() == NM_Standalone;
	if (Director) Line(TEXT("Current location   /   ") + ATPActivityDirector::GetActivityDisplayName(Director->ActivityId));
	for (FName Id : Ids)
	{
		const auto* Def = ATPActivityDirector::Definition(Id);
		if (!Def) continue;
		const FString Caption = FString::Printf(TEXT("%s   /   %s   /   %d seats"), *Def->DisplayName, *Name(Id), Def->Capacity);
		Action(TEXT("route/") + Id.ToString(), Caption, [this, Id] { Destination = Id; Rebuild(); },
			true, Destination == Id);
	}
	const auto* Selected = ATPActivityDirector::Definition(Destination);
	if (!Selected) return;
	Section(Selected->DisplayName);
	if (!Selected->Stages.IsEmpty()) Line(FString::Printf(TEXT("%d encounters   /   %s"),
		Selected->Stages.Num(), *Selected->Stages[0].Instruction));
	if (Selected->bTeamControl) Line(FString::Printf(TEXT("Team control   /   First to %d points"), Selected->ScoreLimit));
	if (Selected->Destination == ETPDestination::ArcticOutpost) Line(TEXT("Endless waves   /   Clear each wave to start the next."));

	int32 Crew = 0;
	if (Self && Self->Fireteam.IsValid())
	{
		if (const auto* Game = Owner->GetWorld()->GetGameState())
			for (const auto& Player : Game->PlayerArray)
				if (const auto* Member = Cast<ATPExpeditionState>(Player.Get()); Member && Member->Fireteam == Self->Fireteam) ++Crew;
	}
	Action(TEXT("tier"), FString::Printf(TEXT("Difficulty   /   Tier %d of 4   /   Change"), Difficulty),
		[this] { Difficulty = Difficulty % 4 + 1; Rebuild(); });
	const bool bLeader = Self && Self->bLeadsFireteam;
	const FString LaunchCaption = !bLeader ? TEXT("Only the fireteam leader can launch") :
		Crew > Selected->Capacity ? TEXT("Fireteam exceeds destination capacity") :
		FString::Printf(TEXT("Launch %s   /   %d of %d seats"), *Selected->DisplayName, Crew, Selected->Capacity);
	Action(TEXT("launch"), LaunchCaption, [this] { Owner->ServerLaunch(Destination, Difficulty); },
		bLeader && Crew <= Selected->Capacity && bAvailable);

	Section(TEXT("LAN discovery"));
	Line(TEXT("Search joins an open instance of the selected destination. The host sets its difficulty."));
	Action(TEXT("search"), TEXT("Find and join   /   ") + Selected->DisplayName, [this]
	{
		Owner->GetGameInstance()->GetSubsystem<UTPSessions>()->Matchmake(Destination);
		Refresh();
	}, bSoloWorld && bAvailable);
	Action(TEXT("host"), TEXT("Host a shared Transit Exchange"), [this]
	{
		Owner->GetGameInstance()->GetSubsystem<UTPSessions>()->HostHub();
	}, bSoloWorld && bAvailable);
	if (!bSoloWorld) Line(TEXT("Leave the network session in Fireteam to host or search again."));
}

void STPFieldMenu::Fireteam()
{
	if (!Owner.IsValid()) return;
	auto* Self = Owner->GetExpeditionState();
	const auto* Game = Owner->GetWorld()->GetGameState();
	if (!Self || !Self->Fireteam.IsValid() || !Game) { Line(TEXT("Synchronizing roster.")); return; }
	int32 Size = 0;
	Section(TEXT("Your fireteam"));
	for (const auto& Player : Game->PlayerArray)
	{
		const auto* State = Cast<ATPExpeditionState>(Player.Get());
		if (!State || State->Fireteam != Self->Fireteam) continue;
		++Size;
		Line(FString::Printf(TEXT("%s%s   /   %s   /   %d power"), *State->GetPlayerName(), State == Self ? TEXT(" (you)") : TEXT(""),
			State->bLeadsFireteam ? TEXT("Leader") : TEXT("Member"), State->Progression ? State->Progression->GetPower() : 0));
	}
	Action(TEXT("accept"), TEXT("Accept latest invitation"), [this] { Owner->ServerAcceptInvite(); });
	Action(TEXT("leave"), TEXT("Leave fireteam"), [this] { Owner->ServerLeaveFireteam(); }, Size > 1);
	Section(TEXT("Players at this destination"));
	int32 Others = 0;
	for (const auto& Player : Game->PlayerArray)
	{
		auto* State = Cast<ATPExpeditionState>(Player.Get());
		if (!State || State->Fireteam == Self->Fireteam) continue;
		++Others;
		TWeakObjectPtr<ATPExpeditionState> Target(State);
		Action(FString::Printf(TEXT("invite/%d"), State->GetPlayerId()), TEXT("Invite   /   ") + State->GetPlayerName(),
			[this, Target] { if (Target.IsValid()) Owner->ServerInvite(Target.Get()); }, Self->bLeadsFireteam && State->Fireteam.IsValid());
	}
	if (!Others) Line(TEXT("No other fireteams are present."));
	if (Owner->GetNetMode() != NM_Standalone)
	{
		Section(TEXT("Network session"));
		const bool bHosting = Owner->GetNetMode() == NM_ListenServer;
		const auto* Sessions = Owner->GetGameInstance()->GetSubsystem<UTPSessions>();
		if (bConfirmLeave && bHosting) Line(TEXT("Closing the host disconnects everyone in this session."));
		Action(TEXT("disconnect"), bConfirmLeave ? TEXT("Confirm return to solo hub") : bHosting ?
			TEXT("Close hosted session") : TEXT("Disconnect from session"), [this]
		{
			if (bConfirmLeave) Owner->GetGameInstance()->GetSubsystem<UTPSessions>()->Leave();
			bConfirmLeave = !bConfirmLeave;
			Rebuild();
		}, Sessions && !Sessions->IsBusy());
		if (bConfirmLeave) Action(TEXT("stay"), TEXT("Stay in session"), [this] { bConfirmLeave = false; Rebuild(); });
	}
}

void STPFieldMenu::Settings()
{
	if (!Owner.IsValid()) return;
	Section(FString::Printf(TEXT("Field of view   /   %.0f°"), Owner->BaseFOV));
	Action(TEXT("fov-"), TEXT("Narrow by 5°"), [this] { Owner->SetFieldOfView(Owner->BaseFOV - 5); Rebuild(); }, Owner->BaseFOV > 65);
	Action(TEXT("fov+"), TEXT("Widen by 5°"), [this] { Owner->SetFieldOfView(Owner->BaseFOV + 5); Rebuild(); }, Owner->BaseFOV < 115);
	Section(FString::Printf(TEXT("Interface size   /   %.0f%%"), Owner->InterfaceScale * 100.f));
	Action(TEXT("scale-"), TEXT("Decrease by 5%"), [this] { Owner->SetInterfaceScale(Owner->InterfaceScale - .05f); Rebuild(); }, Owner->InterfaceScale > .851f);
	Action(TEXT("scale+"), TEXT("Increase by 5%"), [this] { Owner->SetInterfaceScale(Owner->InterfaceScale + .05f); Rebuild(); }, Owner->InterfaceScale < 1.349f);
	Action(TEXT("defaults"), TEXT("Restore 90° field of view and 100% interface size"), [this]
	{
		Owner->SetFieldOfView(90.f);
		Owner->SetInterfaceScale(1.f);
		Rebuild();
	});
	Section(TEXT("Field controls   /   Keyboard + mouse   /   Gamepad"));
	Line(TEXT("Move   /   WASD   /   Left stick"));
	Line(TEXT("Look   /   Mouse   /   Right stick"));
	Line(TEXT("Jump, double jump, mantle   /   Space   /   A"));
	Line(TEXT("Sprint   /   Hold Shift   /   Hold left stick click"));
	Line(TEXT("Crouch, slide while sprinting   /   Hold Ctrl   /   Hold B"));
	Line(TEXT("Aim and fire   /   Right and left mouse   /   LT and RT"));
	Line(TEXT("Reload   /   R   /   X"));
	Line(TEXT("Swap weapon   /   1–3 or mouse wheel   /   Y"));
	Line(TEXT("Melee   /   V   /   Right stick click"));
	Line(TEXT("Grenade   /   G   /   Left bumper"));
	Line(TEXT("Class ability   /   Q   /   Right bumper"));
	Line(TEXT("Ultimate   /   X   /   D-pad up"));
	Line(TEXT("Interact   /   E   /   D-pad right"));
	Line(TEXT("Field director   /   Tab   /   Menu"));
	Section(TEXT("Radar   /   35 m"));
	Line(TEXT("Forward is up. Triangles mark hostiles, dots mark allies and the diamond points toward the objective."));
}
