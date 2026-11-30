#include "Guardian/TPGuardianEffects.h"
#include "Guardian/TPGuardianAttributes.h"
#include "NativeGameplayTags.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ValueTag, "Guardian.Data.Value");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(DurationTag, "Guardian.Data.Duration");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MeleeTag, "Guardian.Cooldown.Melee");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(GrenadeTag, "Guardian.Cooldown.Grenade");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ClassTag, "Guardian.Cooldown.Class");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(UltimateTag, "Guardian.Cooldown.Ultimate");

	FGameplayEffectModifierMagnitude ByCaller(FGameplayTag Tag)
	{
		FSetByCallerFloat Caller;
		Caller.DataTag = Tag;
		return FGameplayEffectModifierMagnitude(Caller);
	}

	void AddModifier(UGameplayEffect& Effect, FGameplayAttribute Attribute, FGameplayEffectModifierMagnitude Magnitude)
	{
		auto& Mod = Effect.Modifiers.AddDefaulted_GetRef();
		Mod.Attribute = Attribute;
		Mod.ModifierOp = EGameplayModOp::Additive;
		Mod.ModifierMagnitude = Magnitude;
	}
}

FGameplayTag TPGuardianEffects::Magnitude() { return ValueTag; }
FGameplayTag TPGuardianEffects::Duration() { return DurationTag; }
FGameplayTag TPGuardianEffects::Cooldown(ETPAbilitySlot Slot)
{
	switch (Slot)
	{
	case ETPAbilitySlot::Melee: return MeleeTag;
	case ETPAbilitySlot::Grenade: return GrenadeTag;
	case ETPAbilitySlot::Class: return ClassTag;
	case ETPAbilitySlot::Ultimate: return UltimateTag;
	default: return FGameplayTag();
	}
}

UTPIncomingDamageEffect::UTPIncomingDamageEffect()
{
	AddModifier(*this, UTPGuardianAttributes::GetIncomingDamageAttribute(), ByCaller(ValueTag));
}

UTPRestoreShieldEffect::UTPRestoreShieldEffect()
{
	AddModifier(*this, UTPGuardianAttributes::GetShieldAttribute(), ByCaller(ValueTag));
}

UTPGuardianCooldownEffect::UTPGuardianCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = ByCaller(DurationTag);
}

UTPGuardianWardEffect::UTPGuardianWardEffect()
{
	AddModifier(*this, UTPGuardianAttributes::GetImpactResistanceAttribute(), FScalableFloat(.32f));
	AddModifier(*this, UTPGuardianAttributes::GetFluxResistanceAttribute(), FScalableFloat(.32f));
}

UTPGuardianExposureEffect::UTPGuardianExposureEffect()
{
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackLimitCount = 1;
	AddModifier(*this, UTPGuardianAttributes::GetFluxResistanceAttribute(), FScalableFloat(-.25f));
}

UTPGuardianHasteEffect::UTPGuardianHasteEffect()
{
	AddModifier(*this, UTPGuardianAttributes::GetSpeedMultiplierAttribute(), FScalableFloat(.25f));
}
