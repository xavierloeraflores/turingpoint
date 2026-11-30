#pragma once

#include "GameFramework/Actor.h"
#include "TPBenchmarkInstances.generated.h"

/** One serialized instance cluster per repeating prop in the visual review map. */
UCLASS()
class TURINGPOINT_API ATPBenchmarkInstances : public AActor
{
	GENERATED_BODY()

public:
	ATPBenchmarkInstances();
};
