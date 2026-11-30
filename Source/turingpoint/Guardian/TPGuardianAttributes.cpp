#include "Guardian/TPGuardianAttributes.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

UTPGuardianAttributes::UTPGuardianAttributes()
{
	InitHealth(100.f);
	InitMaxHealth(100.f);
	InitShield(80.f);
	InitMaxShield(80.f);
	InitImpactResistance(0.f);
	InitFluxResistance(0.f);
	InitSpeedMultiplier(1.f);
}

void UTPGuardianAttributes::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, Shield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, MaxShield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, ImpactResistance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, FluxResistance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTPGuardianAttributes, SpeedMultiplier, COND_None, REPNOTIFY_Always);
}

void UTPGuardianAttributes::OnRep_Health(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, Health, Previous);
}

void UTPGuardianAttributes::OnRep_MaxHealth(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, MaxHealth, Previous);
}

void UTPGuardianAttributes::OnRep_Shield(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, Shield, Previous);
}

void UTPGuardianAttributes::OnRep_MaxShield(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, MaxShield, Previous);
}

void UTPGuardianAttributes::OnRep_ImpactResistance(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, ImpactResistance, Previous);
}

void UTPGuardianAttributes::OnRep_FluxResistance(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, FluxResistance, Previous);
}

void UTPGuardianAttributes::OnRep_SpeedMultiplier(const FGameplayAttributeData& Previous)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTPGuardianAttributes, SpeedMultiplier, Previous);
}

void UTPGuardianAttributes::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float Damage = FMath::Max(0.f, GetIncomingDamage());
		SetIncomingDamage(0.f);
		const float Absorbed = FMath::Min(GetShield(), Damage);
		SetShield(GetShield() - Absorbed);
		SetHealth(FMath::Max(0.f, GetHealth() - (Damage - Absorbed)));
	}
	else if (Data.EvaluatedData.Attribute == GetShieldAttribute())
	{
		SetShield(FMath::Clamp(GetShield(), 0.f, GetMaxShield()));
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
}
