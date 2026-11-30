#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPFluxProjectile.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "Tests/NetTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPGuardianNetworkTest, "TuringPoint.Guardian.NetworkCombat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPGuardianNetworkTest::RunTest(const FString& Parameters)
{
	UE::Net::FTestWorlds Worlds;
	if (!TestTrue(TEXT("Remote player connected"), Worlds.CreateAndConnectClient())) return false;
	if (!TestTrue(TEXT("Player state replicated"), Worlds.TickUntil([&] { return Worlds.GetServerPlayerControllerOfClient(0) != nullptr; }))) return false;
	UWorld* World = Worlds.Server.GetWorld();
	auto* PC = Worlds.GetServerPlayerControllerOfClient(0);
	auto* ClientPC = Worlds.Clients[0].GetWorld()->GetFirstPlayerController();
	auto* Guardian = World->SpawnActor<ATPGuardianCharacter>(FVector(0, 0, 900), FRotator::ZeroRotator);
	auto* Target = World->SpawnActor<ATPGuardianCharacter>(FVector(500, 0, 900), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Guardian"), Guardian) || !TestNotNull(TEXT("Target"), Target)) return false;
	PC->Possess(Guardian);
	Guardian->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	Target->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	ATPGuardianCharacter* Owner = nullptr;
	if (!TestTrue(TEXT("Possessed Guardian replicated to owner"), Worlds.TickUntil([&] {
		Owner = Cast<ATPGuardianCharacter>(ClientPC->GetPawn());
		return Owner && Owner->GetWeaponSlots().Num() == 3;
	}))) return false;
	ClientPC->SetControlRotation(FRotator::ZeroRotator);
	PC->SetControlRotation(FRotator::ZeroRotator);
	if (!TestTrue(TEXT("Possession installs native Enhanced Input"), Worlds.TickUntil([&] {
		return Owner->BoundInputSubsystem.IsValid() && Owner->BoundInputSubsystem->HasMappingContext(Owner->InputContext);
	}, 180))) return false;
	// These test worlds tick their own net drivers without ticking the editor's input module.
	FModifyContextOptions Rebuild;
	Rebuild.bForceImmediately = true;
	Owner->BoundInputSubsystem->RequestRebuildControlMappings(Rebuild);
	auto SendKey = [ClientPC](FKey Key, EInputEvent Event)
	{
		ClientPC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, Event, FPlatformTime::Cycles64()));
	};
	Owner->SetBaseFOV(105.f);
	Worlds.TickAll();
	TestEqual(TEXT("Local FOV setting reaches the camera"), Owner->Camera->FieldOfView, 105.f);

	auto CheckGrips = [&]
	{
		const auto& Style = Owner->FindWeapon(Owner->EquippedWeapon)->Presentation;
		auto CheckArm = [&](USkeletalMeshComponent* Arm, FName Knuckle, FName Thumb, const FVector& Grip)
		{
			TestNotNull(TEXT("First-person arm has a skinned mesh"), Arm->GetSkeletalMeshAsset());
			TestTrue(TEXT("Only the owner sees the first-person arm"), Arm->bOnlyOwnerSee && Arm->IsVisible());
			TestTrue(TEXT("Fingers use the equipped grasp pose"), Arm->GetSingleNodeInstance() && Arm->GetSingleNodeInstance()->GetCurrentAsset() == Style.Idle);
			const FVector Palm = (Arm->GetSocketLocation(Knuckle) + Arm->GetSocketLocation(Thumb)) * .5f;
			TestTrue(TEXT("Palm follows the equipped weapon contact"), Palm.Equals(Owner->ViewWeapon->GetComponentTransform().TransformPosition(Grip), .1f));
		};
		CheckArm(Owner->TriggerArm, TEXT("middle_01_r"), TEXT("thumb_03_r"), Style.TriggerGrip);
		CheckArm(Owner->SupportArm, TEXT("middle_01_l"), TEXT("thumb_03_l"), Style.SupportGrip);
	};
	CheckGrips();

	const auto Full = Guardian->GetGuardianHUDState();
	TestEqual(TEXT("Warden passive shield capacity"), Full.Shield, 110.f);
	const float Absorbed = Guardian->TakeDamage(20.f, FDamageEvent(), PC, Target);
	TestNearlyEqual(TEXT("Impact resistance reduces damage"), Absorbed, 17.f, .01f);
	TestEqual(TEXT("Shields absorb damage before health"), Guardian->GetGuardianHUDState().Health, Full.Health);
	Guardian->SetWeaponRoll(TEXT("PulseCarbine"), 42, 1, ETPWeaponRarity::Uncommon, ETPAttachment::ExpandedCell);
	Guardian->SetSlotModifiers(0, 1.2f, .65f, 10.f, 2, ETPWeaponRarity::Exotic);
	Guardian->SetSlotModifiers(0, 1.2f, .65f, 10.f, 2, ETPWeaponRarity::Exotic);
	Guardian->SetSlotModifiers(1, 1.f, 1.f, 10.f);
	TestEqual(TEXT("Reapplying armor is idempotent"), Guardian->GetGuardianHUDState().MaxShield, 120.f);
	const auto ProfileSlot = Guardian->GetWeaponSlots()[0];
	TestEqual(TEXT("Profile replaces the starter perk"), ProfileSlot.Perk, ETPWeaponPerk::Balanced);
	TestEqual(TEXT("Profile replaces the starter attachment"), ProfileSlot.Attachment, ETPAttachment::Standard);
	TestEqual(TEXT("Profile rarity survives sync"), ProfileSlot.Rarity, ETPWeaponRarity::Exotic);
	TestEqual(TEXT("Profile upgrade survives sync"), ProfileSlot.Upgrade, 2);

	SendKey(EKeys::LeftMouseButton, IE_Pressed);
	Worlds.TickAll();
	SendKey(EKeys::LeftMouseButton, IE_Released);
	if (!TestTrue(TEXT("Client shot consumes authoritative ammo"), Worlds.TickUntil([&] {
		return Owner->GetGuardianHUDState().Magazine == Full.Magazine - 1;
	}))) return false;
	TestTrue(TEXT("Hitscan impacts the remote target"), Target->GetGuardianHUDState().Shield < 110.f);
	SendKey(EKeys::R, IE_Pressed);
	Worlds.TickAll();
	SendKey(EKeys::R, IE_Released);
	if (!TestTrue(TEXT("Reload completes on both machines"), Worlds.TickUntil([&] {
		return Owner->GetGuardianHUDState().Magazine == Full.Magazine;
	}, 210))) return false;
	TestEqual(TEXT("Reload conserves reserve"), Owner->GetGuardianHUDState().Reserve, Full.Reserve - 1);

	Guardian->ApplyProfileLoadout(TEXT("Strider"), TEXT("Scattercaster"), 42);
	TestTrue(TEXT("Class and equipped slot reach owning HUD"), Worlds.TickUntil([&] {
		auto View = Owner->GetGuardianHUDState();
		return View.Power == 42 && View.WeaponId == TEXT("Scattercaster") && View.ClassId == TEXT("Strider") && View.ActiveSlot == 1;
	}));
	CheckGrips();
	TestEqual(TEXT("Class config changes air jumps"), Owner->JumpMaxCount, 3);
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Class, false);
	Owner->ServerUseAbility(ETPAbilitySlot::Class);
	Worlds.TickAll(12);
	TestFalse(TEXT("Locked class ability stays inactive"), Guardian->GetAbilityCooldownRemaining(ETPAbilitySlot::Class) > 0.f);
	Guardian->SetAbilityUnlocked(ETPAbilitySlot::Class, true);
	Owner->ServerUseAbility(ETPAbilitySlot::Class);
	TestTrue(TEXT("Granted GAS ability activates with replicated cooldown"), Worlds.TickUntil([&] {
		return Owner->GetAbilityCooldownRemaining(ETPAbilitySlot::Class) > 0.f;
	}));

	// Use a clear lane for the projectile, independent of the Strider's launch.
	Guardian->GetCharacterMovement()->StopMovementImmediately();
	Guardian->SetActorLocation(FVector(0, 0, 900), false, nullptr, ETeleportType::TeleportPhysics);
	Guardian->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	Guardian->ApplyProfileLoadout(TEXT("Channeler"), TEXT("ArcLance"), 42);
	Target->SetActorLocation(FVector(1500, 0, 900), false, nullptr, ETeleportType::TeleportPhysics);
	Worlds.TickAll(24);
	CheckGrips();
	const auto& Arc = Owner->FindWeapon(TEXT("ArcLance"))->Presentation;
	const auto ExpectedAsset = [](const TCHAR* Benchmark, const TCHAR* Fallback) -> FString
	{
		const FString Package = FString(TEXT("/Game/Benchmarks/ArcLance/")) + Benchmark;
		return FPackageName::DoesPackageExist(Package) ? FString(Benchmark) : FString(Fallback);
	};
	TestEqual(TEXT("Arc model resolves"), GetNameSafe(Owner->ViewWeapon->GetStaticMesh()), ExpectedAsset(TEXT("SM_ArcLance"), TEXT("SM_Pistol")));
	TestEqual(TEXT("Arc discharge sound resolves"), GetNameSafe(Arc.FireSound.Get()), ExpectedAsset(TEXT("SW_ArcDischarge"), TEXT("FirstPersonTemplateWeaponFire02")));
	TestEqual(TEXT("Arc charge sound resolves"), GetNameSafe(Arc.ReloadSound.Get()), ExpectedAsset(TEXT("SW_ArcCharge"), TEXT("None")));
	TestEqual(TEXT("Arc projectile material resolves"), GetNameSafe(Arc.ProjectileMaterial.Get()), ExpectedAsset(TEXT("M_ArcField"), TEXT("None")));
	auto SeeBolt = [&](UMaterialInterface* Expected)
	{
		for (TActorIterator<ATPFluxProjectile> It(Owner->GetWorld()); It; ++It)
		{
			const auto* Visual = It->FindComponentByClass<UStaticMeshComponent>();
			if (Visual && Visual->GetMaterial(0) == (Expected ? Expected : Visual->GetStaticMesh()->GetMaterial(0))) return true;
		}
		return false;
	};
	ClientPC->SetControlRotation(FRotator::ZeroRotator);
	PC->SetControlRotation(FRotator::ZeroRotator);
	const float BeforeBolt = Target->GetGuardianHUDState().Shield + Target->GetGuardianHUDState().Health;
	Owner->ServerTrigger(true);
	Owner->ServerTrigger(false);
	TestTrue(TEXT("Remote client sees the Arc projectile material"), Worlds.TickUntil([&] { return SeeBolt(Arc.ProjectileMaterial); }));
	TestTrue(TEXT("Replicated projectile reaches target and applies flux damage"), Worlds.TickUntil([&] {
		const auto View = Target->GetGuardianHUDState();
		return View.Shield + View.Health < BeforeBolt;
	}, 110));
	Owner->ServerUseAbility(ETPAbilitySlot::Grenade);
	TestTrue(TEXT("Grenades retain their own material while Arc is equipped"), Worlds.TickUntil([&] { return SeeBolt(nullptr); }));

	World->GetAuthGameMode()->DefaultPawnClass = ATPGuardianCharacter::StaticClass();
	World->SpawnActor<APlayerStart>(FVector(0, 0, 900), FRotator::ZeroRotator);
	Guardian->TakeDamage(10000.f, FDamageEvent(), PC, Target);
	TestTrue(TEXT("Lethal damage replicates downed state"), Worlds.TickUntil([&] { return Owner->IsDowned(); }));
	TestFalse(TEXT("Downed owner hides the first-person arms"), Owner->TriggerArm->IsVisible() || Owner->SupportArm->IsVisible());
	TestEqual(TEXT("Downed Guardian declines subsequent damage"), Guardian->TakeDamage(10.f, FDamageEvent(), PC, Target), 0.f);
	TestTrue(TEXT("Respawn gives the client a fresh playable Guardian"), Worlds.TickUntil([&] {
		auto* NewPawn = Cast<ATPGuardianCharacter>(ClientPC->GetPawn());
		return NewPawn && NewPawn != Owner && !NewPawn->IsDowned() && NewPawn->BoundInputSubsystem.IsValid();
	}, 440));
	return true;
}

#endif
