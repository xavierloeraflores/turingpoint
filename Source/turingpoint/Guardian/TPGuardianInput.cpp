#include "Guardian/TPGuardianCharacter.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

void ATPGuardianCharacter::RemoveInputContext()
{
	if (BoundInputSubsystem.IsValid() && InputContext) BoundInputSubsystem->RemoveMappingContext(InputContext);
	BoundInputSubsystem.Reset();
}

void ATPGuardianCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	auto* Enhanced = Cast<UEnhancedInputComponent>(Input);
	auto* PC = Cast<APlayerController>(GetController());
	auto* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!Enhanced || !Subsystem) return;
	RemoveInputContext();
	Enhanced->ClearBindingsForObject(this);
	InputContext = NewObject<UInputMappingContext>(this);
	auto MakeAxis = [this]()
	{
		auto* Action = NewObject<UInputAction>(InputContext);
		Action->ValueType = EInputActionValueType::Axis2D;
		return Action;
	};
	auto* Movement = MakeAxis();
	Movement->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	auto MapDirection = [this, Movement](FKey Key, bool bForward, bool bNegative)
	{
		auto& Mapping = InputContext->MapKey(Movement, Key);
		if (bNegative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InputContext));
		if (bForward) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(InputContext));
	};
	MapDirection(EKeys::W, true, false);
	MapDirection(EKeys::S, true, true);
	MapDirection(EKeys::D, false, false);
	MapDirection(EKeys::A, false, true);
	InputContext->MapKey(Movement, EKeys::Gamepad_Left2D).Modifiers.Add(NewObject<UInputModifierDeadZone>(InputContext));
	Enhanced->BindAction(Movement, ETriggerEvent::Triggered, this, &ThisClass::Move);
	auto* Mouse = MakeAxis();
	InputContext->MapKey(Mouse, EKeys::Mouse2D);
	Enhanced->BindAction(Mouse, ETriggerEvent::Triggered, this, &ThisClass::MouseLook);
	auto* Stick = MakeAxis();
	InputContext->MapKey(Stick, EKeys::Gamepad_Right2D).Modifiers.Add(NewObject<UInputModifierDeadZone>(InputContext));
	Enhanced->BindAction(Stick, ETriggerEvent::Triggered, this, &ThisClass::StickLook);

	const auto Bind = [this, Enhanced](ETPGuardianInput Command, FKey Key, FKey Pad = FKey(), bool bHeld = false)
	{
		auto* Action = NewObject<UInputAction>(InputContext);
		InputContext->MapKey(Action, Key);
		if (Pad.IsValid()) InputContext->MapKey(Action, Pad);
		Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ThisClass::InputCommand, Command, true);
		if (bHeld)
		{
			Enhanced->BindAction(Action, ETriggerEvent::Completed, this, &ThisClass::InputCommand, Command, false);
			Enhanced->BindAction(Action, ETriggerEvent::Canceled, this, &ThisClass::InputCommand, Command, false);
		}
	};
	Bind(ETPGuardianInput::Jump, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom, true);
	Bind(ETPGuardianInput::Sprint, EKeys::LeftShift, EKeys::Gamepad_LeftThumbstick, true);
	Bind(ETPGuardianInput::Crouch, EKeys::LeftControl, EKeys::Gamepad_FaceButton_Right, true);
	Bind(ETPGuardianInput::Aim, EKeys::RightMouseButton, EKeys::Gamepad_LeftTrigger, true);
	Bind(ETPGuardianInput::Fire, EKeys::LeftMouseButton, EKeys::Gamepad_RightTrigger, true);
	Bind(ETPGuardianInput::Reload, EKeys::R, EKeys::Gamepad_FaceButton_Left);
	Bind(ETPGuardianInput::First, EKeys::One);
	Bind(ETPGuardianInput::Second, EKeys::Two);
	Bind(ETPGuardianInput::Third, EKeys::Three);
	Bind(ETPGuardianInput::Next, EKeys::MouseScrollUp, EKeys::Gamepad_FaceButton_Top);
	Bind(ETPGuardianInput::Previous, EKeys::MouseScrollDown);
	Bind(ETPGuardianInput::Melee, EKeys::V, EKeys::Gamepad_RightThumbstick);
	Bind(ETPGuardianInput::Grenade, EKeys::G, EKeys::Gamepad_LeftShoulder);
	Bind(ETPGuardianInput::Class, EKeys::Q, EKeys::Gamepad_RightShoulder);
	Bind(ETPGuardianInput::Ultimate, EKeys::X, EKeys::Gamepad_DPad_Up);
	Subsystem->AddMappingContext(InputContext, 1);
	BoundInputSubsystem = Subsystem;
}

void ATPGuardianCharacter::Move(const FInputActionValue& Value)
{
	if (bDowned || Stance.bMantling) return;
	const FVector2D Axis = Value.Get<FVector2D>().GetClampedToMaxSize(1.f);
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void ATPGuardianCharacter::MouseLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * (Stance.bAiming ? .56f : 1.f);
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(-Axis.Y);
}

void ATPGuardianCharacter::StickLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * GetWorld()->GetDeltaSeconds() * (Stance.bAiming ? 60.f : 120.f);
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(-Axis.Y);
}

void ATPGuardianCharacter::InputCommand(ETPGuardianInput Command, bool bPressed)
{
	if (bDowned) return;
	switch (Command)
	{
	case ETPGuardianInput::Jump:
		if (!bPressed) StopJumping();
		else if (!Stance.bMantling)
		{
			FVector Target;
			if (FindMantleTarget(Target)) ServerTryMantle();
			else Jump();
		}
		break;
	case ETPGuardianInput::Sprint:
	case ETPGuardianInput::Aim:
		if (Command == ETPGuardianInput::Sprint) Stance.bSprinting = bPressed;
		else Stance.bAiming = bPressed;
		UpdateMovement();
		ServerSetStance(Stance.bSprinting, Stance.bAiming);
		break;
	case ETPGuardianInput::Crouch:
		if (!HasAuthority())
		{
			bCrouchHeld = bPressed;
			if (bPressed) Crouch();
			else if (!Stance.bSliding) UnCrouch();
		}
		ServerCrouchInput(bPressed);
		break;
	case ETPGuardianInput::Fire: ServerTrigger(bPressed); break;
	case ETPGuardianInput::Reload: ServerReload(); break;
	case ETPGuardianInput::First: ServerEquipSlot(0); break;
	case ETPGuardianInput::Second: ServerEquipSlot(1); break;
	case ETPGuardianInput::Third: ServerEquipSlot(2); break;
	case ETPGuardianInput::Next:
	case ETPGuardianInput::Previous:
		if (WeaponSlots.Num() > 0)
		{
			const int32 Step = Command == ETPGuardianInput::Next ? 1 : -1;
			ServerEquipSlot((ActiveSlot + Step + WeaponSlots.Num()) % WeaponSlots.Num());
		}
		break;
	case ETPGuardianInput::Melee: ServerUseAbility(ETPAbilitySlot::Melee); break;
	case ETPGuardianInput::Grenade: ServerUseAbility(ETPAbilitySlot::Grenade); break;
	case ETPGuardianInput::Class: ServerUseAbility(ETPAbilitySlot::Class); break;
	case ETPGuardianInput::Ultimate: ServerUseAbility(ETPAbilitySlot::Ultimate); break;
	}
}
