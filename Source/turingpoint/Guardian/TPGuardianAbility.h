#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TPGuardianAbility.generated.h"

class ATPGuardianCharacter;

UCLASS(Abstract, Blueprintable)
class TURINGPOINT_API UTPGuardianAbility : public UGameplayAbility
{
	GENERATED_BODY()
public:
	UTPGuardianAbility();
protected:
	UPROPERTY(EditDefaultsOnly, Category="Guardian") float CooldownSeconds = 12.f;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	UFUNCTION(BlueprintNativeEvent, Category="Guardian") bool Perform(ATPGuardianCharacter* Guardian);
};

UCLASS()
class UTPMeleeAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPMeleeAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};

UCLASS()
class UTPGrenadeAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPGrenadeAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};

UCLASS()
class UTPWardAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPWardAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};

UCLASS()
class UTPDashAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPDashAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};

UCLASS()
class UTPSurgeAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPSurgeAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};

UCLASS()
class UTPUltimateAbility : public UTPGuardianAbility
{
	GENERATED_BODY()
public:
	UTPUltimateAbility();
	virtual bool Perform_Implementation(ATPGuardianCharacter* Guardian) override;
};
