#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "World/TPWeather.h"
#include "World/TPActivityContent.h"
#include "World/TPWeatherParticles.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/NetTestHelpers.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPWeatherNetworkTest, "TuringPoint.Weather.Replication",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTPWeatherNetworkTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Boreal default"), ATPWeather::Forecast(ETPDestination::ArcticOutpost, TEXT("")), ETPWeather::Snow);
	TestEqual(TEXT("Unknown option keeps destination forecast"),
		ATPWeather::Forecast(ETPDestination::Substation, TEXT("Missing")), ETPWeather::Storm);
	UE::Net::FTestWorlds Worlds(TEXT("/Engine/Maps/Entry?listen?Game=/Script/Engine.GameModeBase"));
	auto* Weather = Worlds.Server.GetWorld()->SpawnActor<ATPWeather>();
	Weather->SetWeather(ETPWeather::Rain);
	if (!TestTrue(TEXT("Client connects"), Worlds.CreateAndConnectClient())) return false;
	Worlds.SetTickInSeconds(.1f);
	Worlds.TickAll(10);
	auto* Remote = Worlds.FindReplicatedObjectOnClient(Weather);
	if (!TestNotNull(TEXT("Forecast reaches late joiner"), Remote)) return false;
	TestEqual(TEXT("Late join receives rain"), Remote->Preset, ETPWeather::Rain);
	for (int32 I = 0; I <= int32(ETPWeather::Snow); ++I)
	{
		const ETPWeather P = static_cast<ETPWeather>(I);
		const FString Name = StaticEnum<ETPWeather>()->GetNameStringByValue(I);
		TestEqual(Name + TEXT(" launch option"), ATPWeather::Forecast(ETPDestination::ArcticOutpost, Name.ToLower()), P);
		Weather->SetWeather(P);
		Worlds.TickAll(5);
		TestEqual(Name + TEXT(" live change"), Remote->Preset, P);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTPWeatherGameTest, "TuringPoint.Weather.PlayablePresets",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTPWeatherGameTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.WorldType == EWorldType::Game && C.World()->GetNetMode() == NM_Standalone) World = C.World();
	if (!TestNotNull(TEXT("Standalone expedition"), World)) return false;
	TActorIterator<ATPWeatherParticles> Fields(World);
	TActorIterator<ATPWeather> SkyActors(World);
	if (!TestTrue(TEXT("Local precipitation and replicated sky exist"), bool(Fields) && bool(SkyActors))) return false;
	auto* Field = Fields->FindComponentByClass<UInstancedStaticMeshComponent>();
	auto* Sky = SkyActors->FindComponentByClass<UStaticMeshComponent>();
	if (!TestNotNull(TEXT("Sky material"), Sky->GetMaterial(0)) || !TestNotNull(TEXT("Particle material"), Field->GetMaterial(0))) return false;
	auto* PC = World->GetFirstPlayerController();
	const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("TPWeatherScreenshots"));
	const FRotator OriginalView = PC->GetControlRotation();
	const ETPWeather Original = SkyActors->Preset;
	if (bCapture) PC->SetControlRotation(FRotator(18, OriginalView.Yaw, 0));
	for (int32 I = 0; I <= int32(ETPWeather::Snow); ++I)
	{
		const ETPWeather P = static_cast<ETPWeather>(I);
		const FString Name = StaticEnum<ETPWeather>()->GetNameStringByValue(I);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([PC, Name]()
		{
			PC->ConsoleCommand(TEXT("SetWeather ") + Name);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(bCapture ? 2.f : .25f));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, SkyActor = *SkyActors, Field, P, Name, bCapture]()
		{
			TestEqual(Name + TEXT(" console selection"), SkyActor->Preset, P);
			TestEqual(Name + TEXT(" airborne effects"), Field->GetInstanceCount() > 0,
				P != ETPWeather::Sunny && P != ETPWeather::Cloudy);
			if (bCapture) FScreenshotRequest::RequestScreenshot(TEXT("Weather-") + Name, false, false);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.2f));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SkyActor = *SkyActors, Original, PC, OriginalView]()
	{
		SkyActor->SetWeather(Original);
		PC->SetControlRotation(OriginalView);
		return true;
	}));
	return true;
}
#endif
