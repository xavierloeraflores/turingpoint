#include "Benchmarks/TPBenchmarkInstances.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

ATPBenchmarkInstances::ATPBenchmarkInstances()
{
	auto* Instances = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Instances"));
	Instances->SetMobility(EComponentMobility::Static);
	Instances->SetCollisionProfileName(TEXT("BlockAll"));
	SetRootComponent(Instances);
}
