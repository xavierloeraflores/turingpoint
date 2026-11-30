#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "World/TPActivityContent.h"
#include "TPGrayboxLayout.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UTextRenderComponent;

// All locations returned to gameplay code are in world space.
UCLASS()
class UTPGrayboxLayout : public UActorComponent
{
	GENERATED_BODY()

public:
	UTPGrayboxLayout();
	void Build(ETPDestination Destination);
	void FaceLabels(const FVector& Viewer);
	FVector Origin() const;
	FVector Sector(int32 Index) const;
	FVector Plate(int32 SectorIndex, int32 Slot) const;
	FVector Transit(int32 SectorIndex) const;
	FVector Cache(int32 SectorIndex) const;
	FVector Hazard(int32 SectorIndex) const;
	FVector ArchiveLog() const;
	FVector Vendor() const;
	FVector EnemyStart(int32 SectorIndex, int32 Slot) const;
	FVector NearestCover(FVector From, FVector Threat) const;
	FVector NextWaypoint(FVector From, FVector To) const;
	bool ClearPath(FVector A, FVector B) const;

private:
	UPROPERTY() TObjectPtr<UStaticMesh> Cube;
	UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY() TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Batches;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextRenderComponent>> Labels;
	TArray<FVector> CoverCenters;
	struct FRouteNode { FVector Location; TArray<int32> Neighbors; };
	TArray<FRouteNode> Routes;

	void Block(FVector Center, FVector Size, int32 Palette = 0, bool bCylinder = false, bool bSolid = true, float Pitch = 0);
	UTextRenderComponent* Label(FVector Position, const FString& Text);
	void BuildSector(ETPDestination Destination, int32 Index);
	void BuildRoutes();
};
