#if WITH_DEV_AUTOMATION_TESTS

#include "Enemies/RevenantEnemy.h"
#include "Enemies/TPEnemyRound.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"
#include "ShooterProjectile.h"
#include "Tests/AutomationCommon.h"

namespace
{
	AActor* AddBlock(UWorld* World, FVector Location, FVector Extent)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Actor;
	}

	ARevenantEnemy* SpawnEnemy(UWorld* World, URevenantLoadout* Loadout, FVector Location)
	{
		const FTransform Transform(Location);
		ARevenantEnemy* Enemy = World->SpawnActorDeferred<ARevenantEnemy>(ARevenantEnemy::StaticClass(), Transform);
		Enemy->Loadout = Loadout;
		Enemy->FinishSpawning(Transform);
		return Enemy;
	}

	void Advance(FTestWorldWrapper& Fixture, int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Fixture.TickTestWorld(1.f / 60.f);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyRoundFlightTest, "TuringPoint.Enemies.RoundFlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FEnemyRoundFlightTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) return false;
	UWorld* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	AddBlock(World, FVector(0, 0, -25), FVector(2000, 2000, 25));
	if (!Fixture.BeginPlayInTestWorld()) return false;

	const FVector Origin(0, 0, 100);
	const FVector TargetPosition(660, 0, 100);
	auto* Shooter = World->SpawnActor<APawn>(Origin, FRotator::ZeroRotator);
	auto* AI = World->SpawnActor<AAIController>();
	AI->Possess(Shooter);
	auto* Target = World->SpawnActor<ACharacter>(TargetPosition, FRotator::ZeroRotator);
	World->SpawnActor<APlayerController>()->Possess(Target);
	auto Fire = [&](float Range)
	{
		ATPEnemyRound::Fire(Shooter, Origin, FVector::ForwardVector, Range, 10.f);
	};

	Fire(1000.f);
	Advance(Fixture, 5);
	TestNull(TEXT("Damage waits for the round to arrive"), Target->LastHitBy.Get());
	Target->SetActorLocation(TargetPosition + FVector(0, 150, 0));
	Advance(Fixture, 30);
	TestNull(TEXT("Moving out of the flight path evades the round"), Target->LastHitBy.Get());
	Target->SetActorLocation(TargetPosition);
	Fire(1000.f);
	Advance(Fixture, 4);
	auto* Wall = AddBlock(World, FVector(350, 0, 100), FVector(2, 100, 100));
	Advance(Fixture, 30);
	TestNull(TEXT("Cover added during flight stops the round"), Target->LastHitBy.Get());
	Wall->Destroy();
	Fire(500.f);
	Advance(Fixture, 30);
	TestNull(TEXT("Round expires at weapon range"), Target->LastHitBy.Get());
	Fire(1000.f);
	Advance(Fixture, 30);
	TestTrue(TEXT("Unobstructed impact credits the firing controller"), Target->LastHitBy.Get() == AI);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevenantCombatTest, "TuringPoint.Enemies.AnimatedCombat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRevenantCombatTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game))
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	AddBlock(World, FVector(0, 0, -25), FVector(2000, 2000, 25));
	if (!Fixture.BeginPlayInTestWorld())
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	APlayerController* Player = World->SpawnActor<APlayerController>();
	ACharacter* Target = World->SpawnActor<ACharacter>(FVector(400, 0, 100), FRotator::ZeroRotator);
	Player->Possess(Target);
	UClass* Bullet = LoadClass<AShooterProjectile>(nullptr, TEXT("/Game/Variant_Shooter/Blueprints/Pickups/Projectiles/BP_ShooterProjectile_Bullet.BP_ShooterProjectile_Bullet_C"));
	if (!TestNotNull(TEXT("Player bullet Blueprint"), Bullet))
	{
		return false;
	}
	for (const FString Role : {TEXT("Mauler"), TEXT("Cleaver"), TEXT("Scattergun"), TEXT("Rifleman"), TEXT("Marksman")})
	{
		URevenantLoadout* Data = LoadObject<URevenantLoadout>(nullptr, *FString::Printf(TEXT("/Game/Enemies/RevenantHero/Loadouts/DA_%s.DA_%s"), *Role, *Role));
		if (!TestNotNull(Role + TEXT(" loadout"), Data))
		{
			return false;
		}
		if (!TestNotNull(Role + TEXT(" skeletal mesh"), Data->Body.Get()))
		{
			return false;
		}
		for (const FSkeletalMaterial& Slot : Data->Body->GetMaterials())
		{
			TestNotNull(Role + TEXT(" material for ") + Slot.MaterialSlotName.ToString(), Slot.MaterialInterface.Get());
		}
		if (!TestNotNull(Role + TEXT(" equipment"), Data->Equipment.Get()))
		{
			return false;
		}
		TestEqual(Role + TEXT(" equipment skeleton"), Data->Equipment->GetSkeleton(), Data->Body->GetSkeleton());
		Target->SetActorLocation(FVector(350, 0, 98));
		Target->LastHitBy = nullptr;
		AActor* Wall = AddBlock(World, FVector(170, 0, 140), FVector(10, 350, 140));
		ARevenantEnemy* Enemy = SpawnEnemy(World, Data, FVector(0, 0, 98));
		Advance(Fixture, 140);
		TestNull(Role + TEXT(" respects solid cover"), Target->LastHitBy.Get());
		TArray<USkeletalMeshComponent*> Meshes;
		Enemy->GetComponents(Meshes);
		USkeletalMeshComponent** Kit = Meshes.FindByPredicate([Data](USkeletalMeshComponent* Mesh)
		{
			return Mesh->GetSkeletalMeshAsset() == Data->Equipment;
		});
		if (!TestNotNull(Role + TEXT(" equipped mesh"), Kit))
		{
			return false;
		}
		const FName GripBone = Data->AttackSocket == TEXT("edge") ? FName(TEXT("forearm_r")) : FName(TEXT("hand_r"));
		TestTrue(Role + TEXT(" equipment follows the animated arm"), (*Kit)->GetSocketTransform(GripBone).Equals(
			Enemy->GetMesh()->GetSocketTransform(GripBone), .01f));
		Wall->Destroy();
		Advance(Fixture, 300);
		TestNotNull(Role + TEXT(" has an AI controller"), Enemy->GetController());
		TestTrue(Role + TEXT(" lands its authored attack"), Target->LastHitBy != nullptr && Target->LastHitBy == Enemy->GetController());
		Enemy->Destroy();
	}

	// Use the shipping bullet Blueprint and the same sphere sweep it uses in a level.
	Target->SetActorLocation(FVector(0, 1400, 98));
	auto* Data = LoadObject<URevenantLoadout>(nullptr, TEXT("/Game/Enemies/RevenantHero/Loadouts/DA_Mauler.DA_Mauler"));
	const FFloatProperty* DamageProperty = FindFProperty<FFloatProperty>(Bullet, TEXT("HitDamage"));
	if (!TestNotNull(TEXT("Projectile damage property"), DamageProperty))
	{
		return false;
	}
	const float ShotDamage = DamageProperty->GetPropertyValue_InContainer(Bullet->GetDefaultObject());
	for (const FName Bone : {FName(TEXT("head")), FName(TEXT("chest"))})
	{
		ARevenantEnemy* Enemy = SpawnEnemy(World, Data, FVector(0, -700, 98));
		UGameplayStatics::ApplyDamage(Enemy, Data->MaxHealth - 1.5f * ShotDamage, nullptr, nullptr, nullptr);
		Advance(Fixture, 36);
		FBodyInstance* Body = Enemy->GetMesh()->GetBodyInstance(Bone);
		if (!TestNotNull(Bone.ToString() + TEXT(" physics body"), Body))
		{
			return false;
		}
		const FVector Center = Body->GetBodyBounds().GetCenter();
		const FVector Origin = Center + FVector(135, 0, 0);
		FHitResult Hit;
		World->LineTraceSingleByChannel(Hit, Origin, Center - FVector(30, 0, 0), ECC_Visibility);
		TestEqual(Bone.ToString() + TEXT(" animated aim trace"), Hit.BoneName, Bone);
		FActorSpawnParameters Params;
		Params.Instigator = Target;
		Params.Owner = Target;
		World->SpawnActor<AShooterProjectile>(Bullet, Origin, (Center - Origin).Rotation(), Params);
		Advance(Fixture, 20);
		TestEqual(Bone.ToString() + TEXT(" actual bullet lethality"), Enemy->ActorHasTag(TEXT("Dead")), Bone == TEXT("head"));
		if (Bone == TEXT("chest"))
		{
			UGameplayStatics::ApplyDamage(Enemy, .55f * ShotDamage, Player, Target, nullptr);
			TestTrue(TEXT("Torso bullet applied ordinary damage"), Enemy->ActorHasTag(TEXT("Dead")));
		}
		Enemy->Destroy();
	}
	return !HasAnyErrors();
}
#endif
