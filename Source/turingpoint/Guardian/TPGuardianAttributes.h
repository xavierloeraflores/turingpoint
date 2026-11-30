#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "TPGuardianAttributes.generated.h"

UCLASS()
class TURINGPOINT_API UTPGuardianAttributes : public UAttributeSet
{
	GENERATED_BODY()

public:
	UTPGuardianAttributes();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Health, Category="Guardian")
	FGameplayAttributeData Health;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, Health)
	UFUNCTION() void OnRep_Health(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxHealth, Category="Guardian")
	FGameplayAttributeData MaxHealth;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, MaxHealth)
	UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Shield, Category="Guardian")
	FGameplayAttributeData Shield;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, Shield)
	UFUNCTION() void OnRep_Shield(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxShield, Category="Guardian")
	FGameplayAttributeData MaxShield;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, MaxShield)
	UFUNCTION() void OnRep_MaxShield(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_ImpactResistance, Category="Guardian")
	FGameplayAttributeData ImpactResistance;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, ImpactResistance)
	UFUNCTION() void OnRep_ImpactResistance(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_FluxResistance, Category="Guardian")
	FGameplayAttributeData FluxResistance;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, FluxResistance)
	UFUNCTION() void OnRep_FluxResistance(const FGameplayAttributeData& Previous);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_SpeedMultiplier, Category="Guardian")
	FGameplayAttributeData SpeedMultiplier;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, SpeedMultiplier)
	UFUNCTION() void OnRep_SpeedMultiplier(const FGameplayAttributeData& Previous);

	// Transient input to the damage effect. Only the resulting vitals replicate.
	UPROPERTY() FGameplayAttributeData IncomingDamage;
	ATTRIBUTE_ACCESSORS_BASIC(UTPGuardianAttributes, IncomingDamage)
};
