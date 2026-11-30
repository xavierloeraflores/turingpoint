#pragma once

#include "Animation/AnimInstance.h"
#include "RevenantAnimInstance.generated.h"

/** Samples the replicated performance and blends from the pose visible at interruption. */
UCLASS(Transient)
class URevenantAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
