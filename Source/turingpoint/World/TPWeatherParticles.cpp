#include "World/TPWeatherParticles.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float Radius = 1250.f;
struct FParticleStyle
{
	int32 Count;
	FVector Velocity;
	float Length, Width, Opacity;
	FLinearColor Tint;
};

const FParticleStyle& Style(ETPWeather Weather)
{
	static const FParticleStyle Clear{0, {}, 0, 0, 0, {}};
	static const FParticleStyle Rain{340, {115,45,-1350}, 52, 2.4f, .64f, {.74f,.87f,1.f}};
	static const FParticleStyle Storm{480, {640,170,-1650}, 76, 3.0, .7f, {.77f,.83f,.98f}};
	static const FParticleStyle Snow{460, {43,18,-90}, 7.5f, 6.6f, 1.f, {1.7f,1.79f,1.9f}};
	static const FParticleStyle Wind{75, {820,155,-45}, 68, 4.5, .43f, {.94f,.80f,.58f}};
	switch (Weather)
	{
	case ETPWeather::Rain: return Rain;
	case ETPWeather::Storm: return Storm;
	case ETPWeather::Snow: return Snow;
	case ETPWeather::Windy: return Wind;
	default: return Clear;
	}
}
}

ATPWeatherParticles::ATPWeatherParticles()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Field = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AirborneParticles"));
	SetRootComponent(Field);
	Field->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Field->SetCanEverAffectNavigation(false);
	Field->SetGenerateOverlapEvents(false);
	Field->SetCastShadow(false);
	Field->SetOnlyOwnerSee(true);
	Field->SetReceivesDecals(false);
	Field->bAffectDistanceFieldLighting = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ParticleMaterial(TEXT("/Game/Operations/Weather/M_WeatherParticle"));
	Field->SetStaticMesh(Plane.Object);
	Field->SetMaterial(0, ParticleMaterial.Object);
}

void ATPWeatherParticles::BeginPlay()
{
	Super::BeginPlay();
	Viewer = Cast<APlayerController>(GetOwner());
	Material = Field->CreateDynamicMaterialInstance(0);
}

void ATPWeatherParticles::Configure()
{
	Active = Weather->Preset;
	const FParticleStyle& Type = Style(Active.GetValue());
	Field->ClearInstances();
	Particles.SetNum(Type.Count);
	Transforms.SetNum(Type.Count);
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Tint"), Type.Tint * Weather->GetSkyRadiance());
		Material->SetScalarParameterValue(TEXT("Opacity"), Type.Opacity);
		Material->SetScalarParameterValue(TEXT("Bend"), Active == ETPWeather::Windy ? 1.f : 0.f);
	}
}

void ATPWeatherParticles::Seed(FParticle& P, FVector Eye, bool bDistribute)
{
	const FParticleStyle& Type = Style(Active.GetValue());
	P.Velocity = Type.Velocity * FMath::FRandRange(.78f, 1.22f);
	P.Velocity.Y += FMath::FRandRange(-28.f, 28.f);
	P.Lifetime = Active == ETPWeather::Windy ? 2.8f : 1400.f / -P.Velocity.Z;
	P.Phase = FMath::FRandRange(0.f, 2.f*PI);
	P.Size = FMath::FRandRange(.65f, 1.4f);
	P.Age = bDistribute ? FMath::FRand() * P.Lifetime : 0.f;
	const float Scatter = Active == ETPWeather::Snow ? 830.f : Radius;
	P.Start = Eye + FVector(FMath::FRandRange(-Scatter, Scatter), FMath::FRandRange(-Scatter, Scatter), 0);
	if (Active == ETPWeather::Windy)
	{
		P.Start.X = Eye.X - Radius;
		P.Start.Z += FMath::FRandRange(-220.f, 580.f);
	}
	else
	{
		P.Start.Z += 950.f;
		P.Start.X -= P.Velocity.X * P.Lifetime * .5f;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WeatherFlight), false, Viewer->GetPawn());
	// A roof above the top of the field still shelters the entire path.
	const bool bUnderRoof = GetWorld()->LineTraceTestByChannel(P.Start, P.Start + FVector(0,0,12000), ECC_Visibility, Query);
	FHitResult Hit;
	P.ImpactTime = bUnderRoof ? 0.f : P.Lifetime;
	if (!bUnderRoof && GetWorld()->LineTraceSingleByChannel(Hit, P.Start, P.Start + P.Velocity*P.Lifetime, ECC_Visibility, Query))
		P.ImpactTime *= Hit.Time;
}

void ATPWeatherParticles::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Viewer.IsValid()) { Destroy(); return; }
	if (!Viewer->PlayerCameraManager) return;
	if (!Weather.IsValid())
	{
		for (TActorIterator<ATPWeather> It(GetWorld()); It; ++It) { Weather = *It; break; }
		if (!Weather.IsValid()) return;
	}
	if (GetOwner() != Viewer->GetViewTarget()) SetOwner(Viewer->GetViewTarget());
	const FVector Eye = Viewer->PlayerCameraManager->GetCameraLocation();
	const bool bChanged = Active != Weather->Preset;
	if (bChanged) Configure();
	if (Particles.IsEmpty()) return;
	const bool bReset = bChanged || FVector::DistSquared(Eye, PreviousEye) > FMath::Square(Radius);
	PreviousEye = Eye;
	const FParticleStyle& Type = Style(Active.GetValue());
	for (int32 I = 0; I < Particles.Num(); ++I)
	{
		FParticle& P = Particles[I];
		P.Age += DeltaSeconds;
		if (bReset || P.Age >= P.Lifetime) Seed(P, Eye, bReset);
		FVector Pos = P.Start + P.Velocity * P.Age;
		if (FVector::DistSquared2D(Pos, Eye) > FMath::Square(2.f * Radius))
		{
			Seed(P, Eye, true);
			Pos = P.Start + P.Velocity * P.Age;
		}
		if (Active == ETPWeather::Snow || Active == ETPWeather::Windy)
		{
			Pos.Y += (FMath::Sin(P.Phase + P.Age*2.f) - FMath::Sin(P.Phase))*13.f;
		}
		const FVector Facing = (Eye - Pos).GetSafeNormal();
		const FQuat Rotation = FRotationMatrix::MakeFromZX(Facing, P.Velocity).ToQuat();
		const float Scale = P.Age < P.ImpactTime ? P.Size*.01f : 0.f;
		Transforms[I] = FTransform(Rotation, Pos, FVector(Type.Length*Scale, Type.Width*Scale, 1));
	}
	if (Field->GetInstanceCount() == 0)
		Field->AddInstances(Transforms, false, false, false);
	else
		Field->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
}
