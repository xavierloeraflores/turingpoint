#if WITH_DEV_AUTOMATION_TESTS

#include "Enemies/RevenantEnemy.h"
#include "Enemies/TPEnemyRound.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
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
		auto CheckClip = [&](UAnimSequence* Clip)
		{
			return TestTrue(Role + TEXT(" has a playable performance on its own skeleton"),
				Clip && Clip->GetSkeleton() == Data->Body->GetSkeleton() && Clip->GetPlayLength() > 0.f);
		};
		for (UAnimSequence* Clip : {Data->Run.Get(), Data->Sprint.Get(), Data->Trip.Get(), Data->AlternateAttack.Get()})
			if (!CheckClip(Clip)) return false;
		if (!Data->FireTimes.IsEmpty())
		{
			for (UAnimSequence* Clip : {Data->RollLeft.Get(), Data->RollRight.Get(), Data->CrouchIdle.Get(), Data->Reload.Get()})
				if (!CheckClip(Clip)) return false;
			TestTrue(Role + TEXT(" last volley falls inside the alternate attack"), Data->FireTimes.Last() < Data->AlternateAttack->GetPlayLength());
		}
		else
		{
			TestTrue(Role + TEXT(" contact window falls inside the alternate attack"), Data->ContactEnd <= Data->AlternateAttack->GetPlayLength());
		}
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
		// Start from the wind-up, even if the first sample happened mid-swing.
		for (int32 Frame = 0; Frame < 180 && Enemy->GetMotion() == ERevenantMotion::AlternateAttack; ++Frame) Advance(Fixture, 1);
		for (int32 Frame = 0; Frame < 600 && Enemy->GetMotion() != ERevenantMotion::AlternateAttack; ++Frame) Advance(Fixture, 1);
		TestEqual(Role + TEXT(" enters its alternate attack"), Enemy->GetMotion(), ERevenantMotion::AlternateAttack);
		Target->LastHitBy = nullptr;
		Advance(Fixture, FMath::CeilToInt((Data->AlternateAttack->GetPlayLength() + .30f) * 60.f));
		TestTrue(Role + TEXT(" alternate attack reaches the target"), Target->LastHitBy == Enemy->GetController());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRevenantPerformanceTest, "TuringPoint.Enemies.Performance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRevenantPerformanceTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) return false;
	UWorld* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	AddBlock(World, FVector(0, 0, -25), FVector(2200, 1400, 25));
	if (!Fixture.BeginPlayInTestWorld()) return false;

	auto* Mauler = LoadObject<URevenantLoadout>(nullptr, TEXT("/Game/Enemies/RevenantHero/Loadouts/DA_Mauler.DA_Mauler"));
	auto* Rifle = LoadObject<URevenantLoadout>(nullptr, TEXT("/Game/Enemies/RevenantHero/Loadouts/DA_Rifleman.DA_Rifleman"));
	if (!TestNotNull(TEXT("Mauler kit"), Mauler) || !TestNotNull(TEXT("Rifle kit"), Rifle)) return false;
	auto* Enemy = SpawnEnemy(World, Mauler, FVector(0, 0, 98));
	auto Await = [&](ERevenantMotion Motion, int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames && Enemy->GetMotion() != Motion; ++Frame) Advance(Fixture, 1);
		return Enemy->GetMotion() == Motion;
	};
	Advance(Fixture, 3);
	const FQuat Rest = Enemy->GetMesh()->GetSocketQuaternion(TEXT("head"));
	float MaxTurn = 0.f;
	for (int32 Sample = 0; Sample < 30; ++Sample)
	{
		Advance(Fixture, 10);
		MaxTurn = FMath::Max(MaxTurn, float(Rest.AngularDistance(Enemy->GetMesh()->GetSocketQuaternion(TEXT("head")))));
	}
	TestTrue(TEXT("Idle optics turn through a visible arc"), MaxTurn > FMath::DegreesToRadians(18.f));
	auto* Target = World->SpawnActor<ACharacter>(FVector(1400, 0, 98), FRotator::ZeroRotator);
	auto* Player = World->SpawnActor<APlayerController>();
	Player->Possess(Target);
	if (!TestTrue(TEXT("A distant visible target triggers a sprint"), Await(ERevenantMotion::Sprint, 120))) return false;
	FHitResult Leg;
	Leg.Component = Enemy->GetMesh();
	Leg.BoneName = TEXT("shin_l");
	UGameplayStatics::ApplyPointDamage(Enemy, 1, -FVector::ForwardVector, Leg, Player, Target, nullptr);
	TestEqual(TEXT("Clipping a moving shin interrupts pursuit"), Enemy->GetMotion(), ERevenantMotion::Trip);
	TestTrue(TEXT("Recovers, then runs on approach"), Await(ERevenantMotion::Run, 500));
	TestTrue(TEXT("Walks into striking distance"), Await(ERevenantMotion::Walk, 300));
	if (!TestTrue(TEXT("Follows the opening strike with a hook"), Await(ERevenantMotion::AlternateAttack, 480))) return false;
	Target->LastHitBy = nullptr;
	Advance(Fixture, 48);
	TestTrue(TEXT("Alternate strike connects through the animated fist"), Target->LastHitBy == Enemy->GetController());
	Enemy->Destroy();

	Target->SetActorLocation(FVector(650, 0, 98));
	int32 Fired = 0;
	const FDelegateHandle ShotCounter = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([&Fired](AActor* Actor)
	{
		if (Actor->IsA<ATPEnemyRound>()) ++Fired;
	}));
	ON_SCOPE_EXIT { World->RemoveOnActorSpawnedHandler(ShotCounter); };
	Enemy = SpawnEnemy(World, Rifle, FVector(0, 0, 98));
	if (!TestTrue(TEXT("Rifleman takes a low stance between bursts"), Await(ERevenantMotion::Crouch, 150))) return false;
	Advance(Fixture, 20);
	TestTrue(TEXT("Crouch lowers the live head hitbox"), Enemy->GetMesh()->GetSocketLocation(TEXT("head")).Z < 155.f);
	if (!TestTrue(TEXT("Rifleman empties its magazine and reloads"), Await(ERevenantMotion::Reload, 540))) return false;
	TestEqual(TEXT("One magazine produces exactly its configured rounds"), Fired, Rifle->MagazineSize);
	Advance(Fixture, 24);
	const FVector BeforeRoll = Enemy->GetActorLocation();
	UGameplayStatics::ApplyDamage(Enemy, 1, Player, Target, nullptr);
	TestTrue(TEXT("Under fire the rifleman breaks out of reload with a shoulder roll"),
		Enemy->GetMotion() == ERevenantMotion::RollLeft || Enemy->GetMotion() == ERevenantMotion::RollRight);
	const FVector DodgeSide = Enemy->GetActorRightVector() * (Enemy->GetMotion() == ERevenantMotion::RollRight ? 1.f : -1.f);
	Advance(Fixture, 18);
	const FVector Lean = Enemy->GetMesh()->GetSocketLocation(TEXT("head")) - Enemy->GetMesh()->GetSocketLocation(TEXT("pelvis"));
	TestTrue(TEXT("The roll tips into the direction of travel"), FVector::DotProduct(Lean, DodgeSide) > 5.f);
	if (!TestTrue(TEXT("Interrupted empty magazine still requires a reload"), Await(ERevenantMotion::Reload, 120))) return false;
	TestTrue(TEXT("The capsule travels with the roll"), FVector::DotProduct(Enemy->GetActorLocation() - BeforeRoll, DodgeSide) > 125.f);
	Advance(Fixture, FMath::FloorToInt(Rifle->Reload->GetPlayLength() * 60.f) - 3);
	TestEqual(TEXT("Reload and roll never emit a round"), Fired, Rifle->MagazineSize);
	Advance(Fixture, 155);
	TestTrue(TEXT("Firing resumes after the complete reload"), Fired > Rifle->MagazineSize);
	Enemy->Destroy();

	// A wall on one flank and an open drop on the other must veto both dodge lanes.
	AddBlock(World, FVector(0, 3120, -25), FVector(900, 170, 25));
	AddBlock(World, FVector(0, 3060, 120), FVector(90, 8, 120));
	Target->SetActorLocation(FVector(600, 3000, 98));
	Enemy = SpawnEnemy(World, Rifle, FVector(0, 3000, 98));
	Advance(Fixture, 20);
	UGameplayStatics::ApplyDamage(Enemy, 1, Player, Target, nullptr);
	TestEqual(TEXT("Blocked and unsupported rolls fall back to flinch"), Enemy->GetMotion(), ERevenantMotion::Flinch);
	UGameplayStatics::ApplyDamage(Enemy, 10000, Player, Target, nullptr);
	Advance(Fixture, 90);
	TestTrue(TEXT("Death overrides recovery"), Enemy->IsDefeated());
	return !HasAnyErrors();
}
#endif
