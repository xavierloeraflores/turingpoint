#include "World/TPGrayboxLayout.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum { Concrete, Structure, TransitBlue, Terminal, Resource, Danger, TeamBlue, TeamGold, ColorCount };
const FLinearColor Colors[] = {
	{.24f,.28f,.29f}, {.13f,.17f,.20f}, {.08f,.47f,.66f}, {.90f,.65f,.18f},
	{.12f,.63f,.37f}, {.86f,.22f,.08f}, {.12f,.38f,.90f}, {.90f,.49f,.07f}
};
const TCHAR* SectorNames[][3] = {
	{TEXT("Arrivals"),TEXT("Concourse"),TEXT("Platform")},
	{TEXT("Street exchange"),TEXT("Evacuation lane"),TEXT("Signal tower")},
	{TEXT("Spillway"),TEXT("Flood gauges"),TEXT("Pump station")},
	{TEXT("Breaker yard"),TEXT("Busbar hall"),TEXT("Transformer bank")},
	{TEXT("Intake"),TEXT("Feed cutoff"),TEXT("Line control")},
	{TEXT("Address bus"),TEXT("Cold aisles"),TEXT("Archive core")},
	{TEXT("Access lock"),TEXT("Interlocks"),TEXT("Quorum vault")},
	{TEXT("Blue siding"),TEXT("Control ring"),TEXT("Amber siding")}
};
}

UTPGrayboxLayout::UTPGrayboxLayout()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Cube = Box.Object;
	Cylinder = Round.Object;
	Material = Mat.Object;
}

FVector UTPGrayboxLayout::Origin() const { return GetOwner()->GetActorLocation(); }
FVector UTPGrayboxLayout::Sector(int32 I) const { return Origin() + FVector(900 + 2200 * FMath::Clamp(I, 0, 2), 0, 0); }
FVector UTPGrayboxLayout::Plate(int32 I, int32 Slot) const { return Sector(I) + FVector(0, (FMath::Clamp(Slot, 0, 2) - 1) * 610, 0); }
FVector UTPGrayboxLayout::Transit(int32 I) const { return Sector(I) + FVector(-650, -1190, 0); }
FVector UTPGrayboxLayout::Cache(int32 I) const { return Sector(I) + FVector(280, 1150, 0); }
FVector UTPGrayboxLayout::Hazard(int32 I) const { return Sector(I) + FVector(420, -535, 0); }
FVector UTPGrayboxLayout::ArchiveLog() const { return Origin() + FVector(310, 410, 0); }
FVector UTPGrayboxLayout::Vendor() const { return Origin() + FVector(460, -470, 0); }
FVector UTPGrayboxLayout::EnemyStart(int32 I, int32 Slot) const
{
	// Drop lanes behind each objective. Positions are clear of cover and each other.
	return Sector(I) + FVector(680 + (Slot / 5) * 120, (Slot % 5 - 2) * 350, 115);
}

void UTPGrayboxLayout::Block(FVector Center, FVector Size, int32 Palette, bool bCylinder, bool bSolid, float Pitch)
{
	const int32 Key = Palette + ColorCount * (int32(bCylinder) + 2 * int32(bSolid));
	if (!Batches[Key])
	{
		// Character movement sends references to the floor or cover a pawn stands on.
		// Both peers construct this batch under the same director with the same name.
		const FName BatchName(*FString::Printf(TEXT("GrayboxBatch_%d"), Key));
		auto* Mesh = NewObject<UInstancedStaticMeshComponent>(GetOwner(), BatchName);
		Mesh->SetNetAddressable();
		Mesh->SetupAttachment(GetOwner()->GetRootComponent());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(bCylinder ? Cylinder : Cube);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		Mesh->SetGenerateOverlapEvents(false);
		if (Material)
		{
			auto* Tint = UMaterialInstanceDynamic::Create(Material, Mesh);
			Tint->SetVectorParameterValue(TEXT("Color"), Colors[Palette]);
			Mesh->SetMaterial(0, Tint);
		}
		Mesh->RegisterComponent();
		Batches[Key] = Mesh;
	}
	Batches[Key]->AddInstance(FTransform(FRotator(Pitch, 0, 0), Center, Size / 100.f));
}

UTextRenderComponent* UTPGrayboxLayout::Label(FVector Position, const FString& Text)
{
	if (GetWorld()->GetNetMode() == NM_DedicatedServer) return nullptr;
	auto* Result = NewObject<UTextRenderComponent>(GetOwner());
	Result->SetupAttachment(GetOwner()->GetRootComponent());
	Result->SetRelativeLocation(Position);
	Result->SetHorizontalAlignment(EHTA_Center);
	Result->SetWorldSize(27);
	Result->SetTextRenderColor(FColor(235, 240, 245));
	Result->SetText(FText::FromString(Text));
	Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Result->RegisterComponent();
	Labels.Add(Result);
	return Result;
}

void UTPGrayboxLayout::Build(ETPDestination Destination)
{
	for (UInstancedStaticMeshComponent* Batch : Batches) if (Batch) Batch->ClearInstances();
	for (UTextRenderComponent* Sign : Labels) if (Sign) Sign->DestroyComponent();
	Batches.SetNum(ColorCount * 4);
	Labels.Reset();
	CoverCenters.Reset();
	Routes.Reset();
	if (Destination == ETPDestination::ArcticOutpost) return; // Authored geometry and baked navigation.
	Block({3100,0,-60}, {8200,3480,120});
	for (const int32 Side : {-1, 1})
	{
		Block({3100., Side*1750., 135.}, {8200,55,270}, Structure);
		Block({3100.+Side*4110.,0,135}, {55,3540,270}, Structure);
	}
	for (int32 I = 0; I < 3; ++I) BuildSector(Destination, I);
	if (Destination != ETPDestination::Switchyard)
	{
		Block(ArchiveLog()-Origin()+FVector(0,0,36), {64,80,72}, TransitBlue);
		Label(ArchiveLog()-Origin()+FVector(0,0,118), TEXT("Archive log  /  Interact"));
	}
	if (Destination == ETPDestination::Exchange)
	{
		Block(Vendor()-Origin()+FVector(0,0,58), {120,92,116}, Terminal);
		Label(Vendor()-Origin()+FVector(0,0,182), TEXT("Quartermaster  /  Interact"));
	}
	if (GetOwner()->HasAuthority() && Destination != ETPDestination::Exchange && Destination != ETPDestination::Switchyard)
	{
		BuildRoutes();
	}
}

void UTPGrayboxLayout::BuildSector(ETPDestination Theme, int32 Index)
{
	const FVector Base = Sector(Index)-Origin();
	const bool bPvP = Theme == ETPDestination::Switchyard;
	const bool bHub = Theme == ETPDestination::Exchange;
	const TCHAR* Name = SectorNames[FMath::Clamp(int32(Theme),0,7)][Index];
	Label(Base+FVector(0,0,260), Name);
	// Three readable lanes. Cover/chicanes divide adjacent sectors without closing the flanks.
	for (int32 Side : {-1, 1})
	{
		const FVector Cover = Base+FVector(Side*355, Side*340, 0);
		Block(Cover+FVector(0,0,66), {230,140,132}, Structure);
		CoverCenters.Add(Origin()+Cover);
		Block(Base+FVector(0,Side*1540,110), {760,140,220}, Structure);
		switch (Theme)
		{
		case ETPDestination::Exchange:
			Block(Base+FVector(80,Side*1110,275), {1040,290,44});
			for (int32 End : {-1, 1}) Block(Base+FVector(80+End*440,Side*1220,132), {52,52,264}, Structure);
			break;
		case ETPDestination::City:
			Block(Base+FVector(-400,Side*1450,315), {510,410,630});
			Block(Base+FVector(280,Side*1540,230), {470,250,460});
			break;
		case ETPDestination::Floodplain:
			Block(Base+FVector(-350,Side*935,60), {580,120,120});
			Block(Base+FVector(225,Side*1430,147), {295,295,294}, Structure, true);
			break;
		case ETPDestination::Foundry:
		case ETPDestination::Substation:
			Block(Base+FVector(-200,Side*1380,185), {285,285,370}, Structure, true);
			Block(Base+FVector(230,Side*1440,225), {300,300,450}, Concrete, Theme == ETPDestination::Foundry);
			Block(Base+FVector(0,Side*1400,430), {680,80,60}, Terminal);
			break;
		case ETPDestination::Archive:
			for (int32 Row = -1; Row <= 1; ++Row)
				Block(Base+FVector(Row*380,Side*1390,150), {140,420,300}, Structure);
			break;
		case ETPDestination::Vault:
			Block(Base+FVector(-260,Side*1410,200), {390,420,400});
			Block(Base+FVector(280,Side*1450,280), {390,420,560}, Structure);
			break;
		case ETPDestination::Switchyard:
			Block(Base+FVector(-Side*340,Side*1100,125), {580,250,250}, Structure);
			break;
		}
	}
	if (Theme == ETPDestination::Vault) Block(Base+FVector(-260,0,425), {180,3030,48}, Structure);
	if (bPvP)
	{
		Block(Base+FVector(0,0,3), {520,520,6}, Index == 1 ? Terminal : (Index == 0 ? TeamBlue : TeamGold), true, false);
		return;
	}
	Block(Transit(Index)-Origin()+FVector(0,0,4), {205,205,8}, TransitBlue, true);
	Label(Transit(Index)-Origin()+FVector(0,0,95), TEXT("Transit pad  /  Interact"));
	Block(Cache(Index)-Origin()+FVector(0,0,36), {92,84,72}, Resource);
	Label(Cache(Index)-Origin()+FVector(0,0,117), TEXT("Salvage  /  Interact"));
	if (bHub) return;

	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FVector P = Plate(Index,Slot)-Origin();
		Block(P+FVector(0,0,3), {235,235,6}, Terminal, true);
		Block(P+FVector(65,0,36), {42,72,72}, Terminal);
		Label(P+FVector(60,0,112), FString::Printf(TEXT("Relay %c"), 'A'+Slot));
	}
	Block(Hazard(Index)-Origin()+FVector(0,0,3), {280,280,6}, Danger, true, false);
	Label(Hazard(Index)-Origin()+FVector(0,0,68), TEXT("Live conduit"));
}

void UTPGrayboxLayout::FaceLabels(const FVector& Viewer)
{
	for (UTextRenderComponent* Sign : Labels)
	{
		const FVector Offset = Viewer-Sign->GetComponentLocation();
		const bool bNear = Offset.SizeSquared() < FMath::Square(2700.f);
		Sign->SetVisibility(bNear);
		if (bNear)
		{
			Sign->SetWorldSize(FMath::Clamp(Offset.Size() * .035f, 5.f, 27.f));
			Sign->SetWorldRotation(FRotator(0, Offset.Rotation().Yaw, 0));
		}
	}
}

bool UTPGrayboxLayout::ClearPath(FVector A, FVector B) const
{
	// The floor and thin objective pads are below the sweep. Pawns steer independently.
	A.Z = B.Z = Origin().Z + 78;
	return !GetWorld()->SweepTestByObjectType(A, B, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
		FCollisionShape::MakeSphere(47));
}

void UTPGrayboxLayout::BuildRoutes()
{
	// A baked navmesh cannot contain this runtime geometry. Link walkable cells using capsule-width sweeps.
	constexpr int32 Across = 9;
	TArray<int32> Grid;
	Grid.Init(INDEX_NONE, 24*Across);
	for (int32 X = 0; X < 24; ++X)
	{
		for (int32 Y = 0; Y < Across; ++Y)
		{
			const FVector P = Origin()+FVector(-720+X*330, (Y-4)*340, 0);
			if (!ClearPath(P, P+FVector(1,0,0))) continue;
			const int32 Node = Routes.AddDefaulted();
			Routes[Node].Location = P;
			Grid[X*Across+Y] = Node;
			for (const FIntPoint Delta : {FIntPoint(0,-1), FIntPoint(-1,-1), FIntPoint(-1,0), FIntPoint(-1,1)})
			{
				const int32 NY = Y+Delta.Y;
				if (X+Delta.X < 0 || NY < 0 || NY >= Across) continue;
				const int32 Other = Grid[(X+Delta.X)*Across+NY];
				if (Other != INDEX_NONE && ClearPath(P,Routes[Other].Location))
				{
					Routes[Node].Neighbors.Add(Other);
					Routes[Other].Neighbors.Add(Node);
				}
			}
		}
	}
}

FVector UTPGrayboxLayout::NextWaypoint(FVector From, FVector To) const
{
	if (ClearPath(From, To)) return To;
	auto Nearest = [this](FVector P)
	{
		double BestDistance = DBL_MAX;
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < Routes.Num(); ++I)
		{
			const double D = FVector::DistSquared2D(P,Routes[I].Location);
			if (D < BestDistance && ClearPath(P, Routes[I].Location)) { BestDistance = D; Best = I; }
		}
		return Best;
	};
	const int32 Start = Nearest(From), End = Nearest(To);
	if (Start == INDEX_NONE || End == INDEX_NONE) return From;
	TArray<int32> Parents, Queue;
	Parents.Init(INDEX_NONE, Routes.Num());
	Queue.Add(Start);
	Parents[Start] = Start;
	for (int32 Q = 0; Q < Queue.Num() && Parents[End] == INDEX_NONE; ++Q)
	{
		const int32 Current = Queue[Q];
		for (int32 N : Routes[Current].Neighbors)
		{
			if (Parents[N] != INDEX_NONE) continue;
			Parents[N] = Current;
			Queue.Add(N);
		}
	}
	if (Parents[End] == INDEX_NONE) return From;
	int32 Step = End;
	while (Step != Start && !ClearPath(From,Routes[Step].Location)) Step = Parents[Step];
	return Routes[Step].Location;
}

FVector UTPGrayboxLayout::NearestCover(FVector From, FVector Threat) const
{
	double Best = DBL_MAX;
	FVector Result = From;
	for (const FVector& Center : CoverCenters)
	{
		const FVector Away = (Center-Threat).GetSafeNormal2D();
		const FVector Behind = Center+Away*200;
		const double D = FVector::DistSquared2D(Behind,From);
		if (D < Best && !ClearPath(Behind,Threat)) { Best = D; Result = Behind; }
	}
	return Result;
}
