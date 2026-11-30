#include "World/TPWeather.h"
#include "World/TPActivityContent.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
struct FWeatherSky
{
	FLinearColor Zenith, Horizon, Cloud, Sunlight;
	float Coverage, Drift, Stretch, SunPower, FillPower, FogDensity;
	float WindVolume, RainVolume;
};

const FWeatherSky Skies[] = {
	// Sunny
	{{.08f,.30f,.76f}, {.70f,.82f,.98f}, {1.20f,1.16f,1.08f}, {1,.91f,.73f},
	 .27f,.009f,1.f, 1.20f,1.f,.005f, 0,0},
	// Cloudy
	{{.22f,.31f,.43f}, {.61f,.68f,.72f}, {.79f,.83f,.88f}, {.83f,.90f,1},
	 .78f,.019f,1.f, .68f,1.12f,.012f, 0,0},
	// Windy
	{{.12f,.32f,.49f}, {.83f,.74f,.57f}, {.93f,.88f,.76f}, {1,.87f,.65f},
	 .62f,.14f,3.1f, .93f,.98f,.019f, .7f,0},
	// Rain
	{{.105f,.18f,.25f}, {.37f,.46f,.50f}, {.36f,.43f,.49f}, {.66f,.79f,.92f},
	 .90f,.046f,1.35f, .42f,.84f,.028f, 0,.55f},
	// Storm
	{{.033f,.051f,.11f}, {.18f,.22f,.31f}, {.18f,.20f,.27f}, {.58f,.67f,.87f},
	 .98f,.095f,1.55f, .22f,.62f,.045f, .85f,.85f},
	// Snow
	{{.36f,.50f,.67f}, {.81f,.88f,.94f}, {.98f,1.04f,1.10f}, {.80f,.89f,1},
	 .85f,.024f,1.25f, .72f,1.1f,.032f, .2f,0},
};
static_assert(UE_ARRAY_COUNT(Skies) == int32(ETPWeather::Snow) + 1);
}

ETPWeather ATPWeather::Forecast(ETPDestination Destination, const FString& Override)
{
	const int64 Value = StaticEnum<ETPWeather>()->GetValueByNameString(Override);
	if (Value >= 0 && Value < UE_ARRAY_COUNT(Skies)) return static_cast<ETPWeather>(Value);
	switch (Destination)
	{
	case ETPDestination::ArcticOutpost: return ETPWeather::Snow;
	case ETPDestination::Floodplain: return ETPWeather::Rain;
	case ETPDestination::Substation: return ETPWeather::Storm;
	case ETPDestination::Foundry:
	case ETPDestination::Switchyard: return ETPWeather::Windy;
	case ETPDestination::Archive:
	case ETPDestination::City: return ETPWeather::Cloudy;
	default: return ETPWeather::Sunny;
	}
}

ATPWeather::ATPWeather()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Dome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeatherSky"));
	SetRootComponent(Dome);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->SetGenerateOverlapEvents(false);
	Dome->SetCanEverAffectNavigation(false);
	Dome->SetCastShadow(false);
	Dome->bAffectDistanceFieldLighting = false;
	Dome->SetReceivesDecals(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Operations/Weather/M_WeatherSky"));
	Dome->SetStaticMesh(Sphere.Object);
	Dome->SetMaterial(0, Material.Object);
	WindBed = CreateDefaultSubobject<UAudioComponent>(TEXT("Wind"));
	RainBed = CreateDefaultSubobject<UAudioComponent>(TEXT("Rain"));
	static ConstructorHelpers::FObjectFinder<USoundWave> Wind(TEXT("/Game/Operations/Weather/A_WeatherWind"));
	static ConstructorHelpers::FObjectFinder<USoundWave> Rain(TEXT("/Game/Operations/Weather/A_WeatherRain"));
	static ConstructorHelpers::FObjectFinder<USoundWave> Rumble(TEXT("/Game/Operations/Weather/A_WeatherThunder"));
	for (UAudioComponent* Bed : {WindBed.Get(), RainBed.Get()})
	{
		Bed->SetupAttachment(Dome);
		Bed->bAutoActivate = false;
		Bed->bAllowSpatialization = false;
	}
	WindBed->SetSound(Wind.Object);
	RainBed->SetSound(Rain.Object);
	Thunder = Rumble.Object;
}

void ATPWeather::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPWeather, Preset);
}

void ATPWeather::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	SetActorScale3D(FVector(8000)); // Four-kilometre radius around the expedition.
	SkyMaterial = Dome->CreateDynamicMaterialInstance(0);
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!Sun) continue;
		Sun->SetMobility(EComponentMobility::Movable);
		BaseSun = Sun->Intensity;
		const FVector Direction = -Sun->GetForwardVector();
		if (SkyMaterial) SkyMaterial->SetVectorParameterValue(TEXT("SunDir"), FLinearColor(Direction));
		break;
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		SkyLight = It->GetLightComponent();
		BaseFill = SkyLight->Intensity;
		break;
	}
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		Haze = It->GetComponent();
		break;
	}
	if (!Haze)
	{
		Haze = NewObject<UExponentialHeightFogComponent>(this);
		Haze->RegisterComponent();
	}
	SkyRadiance = FMath::Max(1.f, BaseSun * .15f);
	Exposure = NewObject<UPostProcessComponent>(this);
	Exposure->bUnbound = true;
	Exposure->Priority = -1.f;
	Exposure->Settings.bOverride_AutoExposureBias = true;
	Exposure->Settings.AutoExposureBias -= 1.6f;
	Exposure->RegisterComponent();
	ApplyWeather();
}

void ATPWeather::SetWeather(ETPWeather Value)
{
	if (!HasAuthority() || static_cast<uint8>(Value) >= UE_ARRAY_COUNT(Skies)) return;
	Preset = Value;
	ApplyWeather();
	ForceNetUpdate();
}

void ATPWeather::ApplyWeather()
{
	if (!SkyMaterial) return; // Initial replication can precede BeginPlay.
	const FWeatherSky& Sky = Skies[static_cast<uint8>(Preset)];
	SkyMaterial->SetVectorParameterValue(TEXT("Zenith"), Sky.Zenith);
	SkyMaterial->SetVectorParameterValue(TEXT("Horizon"), Sky.Horizon);
	SkyMaterial->SetVectorParameterValue(TEXT("Cloud"), Sky.Cloud);
	SkyMaterial->SetScalarParameterValue(TEXT("Coverage"), Sky.Coverage);
	SkyMaterial->SetScalarParameterValue(TEXT("Speed"), Sky.Drift);
	SkyMaterial->SetScalarParameterValue(TEXT("Stretch"), Sky.Stretch);
	SkyMaterial->SetScalarParameterValue(TEXT("Radiance"), SkyRadiance);
	SkyMaterial->SetScalarParameterValue(TEXT("Flash"), 0.f);
	LastFlash = 0.f;
	auto MixBed = [](UAudioComponent* Bed, float Volume)
	{
		if (Volume == 0.f) { Bed->Stop(); return; }
		Bed->SetVolumeMultiplier(Volume);
		if (!Bed->IsPlaying()) Bed->Play();
	};
	MixBed(WindBed, Sky.WindVolume);
	MixBed(RainBed, Sky.RainVolume);
	Exposure->BlendWeight = Preset == ETPWeather::Storm ? 1.f : Preset == ETPWeather::Rain ? .3f : 0.f;
	if (Sun)
	{
		Sun->SetLightColor(Sky.Sunlight);
		Sun->SetIntensity(BaseSun * Sky.SunPower);
	}
	if (SkyLight)
	{
		SkyLight->SetIntensity(BaseFill * Sky.FillPower);
		if (SkyLight->SourceType == SLS_CapturedScene) SkyLight->RecaptureSky();
	}
	if (Haze)
	{
		Haze->SetFogDensity(Sky.FogDensity);
		Haze->SetFogInscatteringColor(Sky.Horizon * SkyRadiance);
		Haze->SetStartDistance(Preset == ETPWeather::Sunny ? 4500.f : 1200.f);
	}
	SetActorTickEnabled(Preset == ETPWeather::Storm);
}

void ATPWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AGameStateBase* State = GetWorld()->GetGameState();
	const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	// Vary the strike time and bearing per interval; late joiners see the same bolt.
	const int32 Interval = FMath::FloorToInt(Now / 12.);
	FRandomStream Strike(7351 + Interval);
	const double Delay = Strike.FRandRange(3.f, 9.f);
	const float Age = float(Now - Interval * 12. - Delay);
	if (Age >= 1.4f && Age < 3.f && Interval != LastThunderInterval)
	{
		LastThunderInterval = Interval;
		UGameplayStatics::PlaySound2D(this, Thunder, .85f);
	}
	const float Flash = Age < 0 ? 0.f : FMath::Exp(-Age * 6.f);
	if (Flash < .005f && LastFlash == 0.f) return;
	LastFlash = Flash < .005f ? 0.f : Flash;
	SkyMaterial->SetScalarParameterValue(TEXT("Bearing"), Strike.FRandRange(-PI, PI));
	SkyMaterial->SetScalarParameterValue(TEXT("Flash"), LastFlash);
	if (Sun) Sun->SetIntensity(BaseSun * (Skies[int32(Preset)].SunPower + LastFlash * 1.8f));
}
