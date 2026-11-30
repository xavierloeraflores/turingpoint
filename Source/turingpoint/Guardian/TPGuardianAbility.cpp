#include "Guardian/TPGuardianAbility.h"
#include "AbilitySystemComponent.h"
#include "Guardian/TPGuardianCharacter.h"
#include "Guardian/TPGuardianEffects.h"
#include "GameFramework/CharacterMovementComponent.h"

UTPGuardianAbility::UTPGuardianAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UTPGuardianAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	auto* Guardian = Cast<ATPGuardianCharacter>(ActorInfo->AvatarActor.Get());
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	bool bExecuted = false;
	if (Guardian && Guardian->HasAuthority() && !Guardian->IsDowned() && Spec)
	{
		const auto Slot = static_cast<ETPAbilitySlot>(Spec->InputID);
		if (Guardian->IsAbilityUnlocked(Slot) && !Guardian->GetAbilitySystemComponent()->HasMatchingGameplayTag(TPGuardianEffects::Cooldown(Slot))
			&& CommitAbility(Handle, ActorInfo, ActivationInfo) && Perform(Guardian))
		{
			Guardian->FinishGuardianAbility(Slot, CooldownSeconds);
			bExecuted = true;
		}
	}
	EndAbility(Handle, ActorInfo, ActivationInfo, true, !bExecuted);
}

bool UTPGuardianAbility::Perform_Implementation(ATPGuardianCharacter* Guardian) { return false; }

UTPMeleeAbility::UTPMeleeAbility() { CooldownSeconds = 1.2f; }
bool UTPMeleeAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	Guardian->StrikeForward();
	return true;
}

UTPGrenadeAbility::UTPGrenadeAbility() { CooldownSeconds = 11.f; }
bool UTPGrenadeAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	return Guardian->LaunchFlux(65.f, 340.f, 1450.f, .8f);
}

UTPWardAbility::UTPWardAbility() { CooldownSeconds = 16.f; }
bool UTPWardAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	Guardian->ApplyGuardianEffect(UTPRestoreShieldEffect::StaticClass(), 45.f);
	Guardian->ApplyGuardianEffect(UTPGuardianWardEffect::StaticClass(), 0.f, 5.f);
	return true;
}

UTPDashAbility::UTPDashAbility() { CooldownSeconds = 9.f; }
bool UTPDashAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	const FVector Direction = Guardian->GetVelocity().SizeSquared2D() > 100.f
		? Guardian->GetVelocity().GetSafeNormal2D() : Guardian->GetActorForwardVector();
	Guardian->LaunchCharacter(Direction * 1050.f + FVector::UpVector * 100.f, true, true);
	Guardian->ApplyGuardianEffect(UTPGuardianHasteEffect::StaticClass(), 0.f, 3.f);
	return true;
}

UTPSurgeAbility::UTPSurgeAbility() { CooldownSeconds = 9.f; }
bool UTPSurgeAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	return Guardian->LaunchFlux(90.f, 290.f, 2200.f, 0.f);
}

UTPUltimateAbility::UTPUltimateAbility() { CooldownSeconds = 42.f; }
bool UTPUltimateAbility::Perform_Implementation(ATPGuardianCharacter* Guardian)
{
	return Guardian->LaunchFlux(175.f, 650.f, 1850.f, .12f);
}
