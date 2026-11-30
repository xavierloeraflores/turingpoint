#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TPWeather.generated.h"

class UDirectionalLightComponent;
class UAudioComponent;
class UPostProcessComponent;
class USoundWave;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class USkyLightComponent;
enum class ETPDestination : uint8;

UENUM(BlueprintType, meta=(ScriptName="TPWeatherPreset"))
enum class ETPWeather : uint8 { Sunny, Cloudy, Windy, Rain, Storm, Snow };

/** One authoritative forecast per expedition. Each rendering peer builds its own effects. */
UCLASS()
class TURINGPOINT_API ATPWeather : public AActor
{
	GENERATED_BODY()
public:
	ATPWeather();
	static ETPWeather Forecast(ETPDestination Destination, const FString& Override);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void SetWeather(ETPWeather Value);
	UPROPERTY(ReplicatedUsing=ApplyWeather, BlueprintReadOnly) ETPWeather Preset = ETPWeather::Sunny;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	float GetSkyRadiance() const { return SkyRadiance; }

private:
	UFUNCTION() void ApplyWeather();
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Dome;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SkyMaterial;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Haze;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Exposure;
	UPROPERTY() TObjectPtr<UAudioComponent> WindBed;
	UPROPERTY() TObjectPtr<UAudioComponent> RainBed;
	UPROPERTY() TObjectPtr<USoundWave> Thunder;
	float BaseSun = 1.f;
	float BaseFill = 1.f;
	float SkyRadiance = 1.f;
	float LastFlash = 0.f;
	int32 LastThunderInterval = INDEX_NONE;
};
