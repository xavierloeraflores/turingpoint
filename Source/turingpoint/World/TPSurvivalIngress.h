#pragma once

#include "Engine/TargetPoint.h"
#include "TPSurvivalIngress.generated.h"

class URevenantLoadout;

/** A wave entry lane in the authored level. The reference also stages its enemy kit. */
UCLASS()
class TURINGPOINT_API ATPSurvivalIngress : public ATargetPoint
{
	GENERATED_BODY()
public:
	UPROPERTY(EditInstanceOnly, Category="Survival") TObjectPtr<URevenantLoadout> Loadout;
};
