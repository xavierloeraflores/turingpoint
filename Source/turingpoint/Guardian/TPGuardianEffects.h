#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "GameplayEffect.h"
#include "Guardian/TPGuardianTypes.h"
#include "TPGuardianEffects.generated.h"

namespace TPGuardianEffects
{
	FGameplayTag Magnitude();
	FGameplayTag Duration();
	FGameplayTag Cooldown(ETPAbilitySlot Slot);
}

UCLASS()
class TURINGPOINT_API UTPFluxDamage : public UDamageType
{
	GENERATED_BODY()
};

UCLASS()
class UTPIncomingDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTPIncomingDamageEffect();
};

UCLASS()
class UTPRestoreShieldEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTPRestoreShieldEffect();
};

UCLASS()
class UTPGuardianCooldownEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTPGuardianCooldownEffect();
};

// Ward grants resistance, while a flux exposure reduces it. GAS restores
// the underlying class passives when the corresponding effect expires.
UCLASS()
class UTPGuardianWardEffect : public UTPGuardianCooldownEffect
{
	GENERATED_BODY()
public:
	UTPGuardianWardEffect();
};

UCLASS()
class UTPGuardianExposureEffect : public UTPGuardianCooldownEffect
{
	GENERATED_BODY()
public:
	UTPGuardianExposureEffect();
};

UCLASS()
class UTPGuardianHasteEffect : public UTPGuardianCooldownEffect
{
	GENERATED_BODY()
public:
	UTPGuardianHasteEffect();
};
