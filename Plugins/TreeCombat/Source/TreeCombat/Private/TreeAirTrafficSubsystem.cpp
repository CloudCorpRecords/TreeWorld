#include "TreeAirTrafficSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

bool UTreeAirTrafficSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	UWorld* World = Cast<UWorld>(Outer);
	return World && (World->IsGameWorld());
}

TStatId UTreeAirTrafficSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTreeAirTrafficSubsystem, STATGROUP_Tickables);
}

bool UTreeAirTrafficSubsystem::IsAlreadyTracked(const AActor* Actor) const
{
	for (const FTreeFlightAgent& Agent : FlightAgents)
	{
		if (Agent.Actor.Get() == Actor)
		{
			return true;
		}
	}
	return false;
}

bool UTreeAirTrafficSubsystem::DamageAircraft(AActor* HitActor, float DamageAmount, bool& bOutDestroyed, FString& OutAircraftName)
{
	bOutDestroyed = false;
	if (!HitActor) return false;

	for (FTreeFlightAgent& Agent : FlightAgents)
	{
		if (Agent.Actor.Get() == HitActor && !Agent.bCrashing && Agent.RespawnTimer <= 0.0f)
		{
			OutAircraftName = Agent.bIsJet ? TEXT("F-15E STRIKE EAGLE") : TEXT("KA-52 ATTACK HELI");
			Agent.HullHP = FMath::Max(0.0f, Agent.HullHP - DamageAmount);
			if (Agent.HullHP <= 0.0f)
			{
				Agent.bCrashing = true;
				Agent.CrashElapsed = 0.0f;
				Agent.CrashVelocity = HitActor->GetActorForwardVector() * (Agent.bIsJet ? 2800.0f : 1100.0f) + FVector(0.0f, 0.0f, -650.0f);
				bOutDestroyed = true;
			}
			return true;
		}
	}
	return false;
}

void UTreeAirTrafficSubsystem::ScanForAirVehicles()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!bTriedLoadExplosionFX)
	{
		bTriedLoadExplosionFX = true;
		CrashExplosionFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Wall_Impact.Fx_Bullet_Wall_Impact"));
	}

	FlightAgents.RemoveAll([](const FTreeFlightAgent& A) { return !A.Actor.IsValid(); });

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || IsAlreadyTracked(Actor))
		{
			continue;
		}

		const FString ClassName = Actor->GetClass()->GetName().ToLower();
		const FString ObjName = Actor->GetName().ToLower();
		const FString Combined = ClassName + TEXT(" ") + ObjName;

		if (Combined.Contains(TEXT("blockingvolume")) || Combined.Contains(TEXT("companion")) || Combined.Contains(TEXT("water_plane"))
			|| Combined.Contains(TEXT("hlod")) || Combined.Contains(TEXT("citysample")) || Combined.Contains(TEXT("building"))
			|| Combined.Contains(TEXT("landscape")) || Combined.Contains(TEXT("worldpartition")))
		{
			continue;
		}

		bool bIsJet = Combined.Contains(TEXT("f15e")) || Combined.Contains(TEXT("f_15")) || Combined.Contains(TEXT("f-15"))
			|| Combined.Contains(TEXT("fighter")) || Combined.Contains(TEXT("uav_plane"));
		bool bIsHeli = Combined.Contains(TEXT("ka52")) || Combined.Contains(TEXT("ka_52")) || Combined.Contains(TEXT("heli"));

		if (!bIsJet && !bIsHeli)
		{
			if (USkeletalMeshComponent* Skel = Actor->FindComponentByClass<USkeletalMeshComponent>())
			{
				if (Skel->GetSkeletalMeshAsset())
				{
					const FString MeshName = Skel->GetSkeletalMeshAsset()->GetName().ToLower();
					if (MeshName.Contains(TEXT("f15")) || MeshName.Contains(TEXT("fighter")))
					{
						bIsJet = true;
					}
					else if (MeshName.Contains(TEXT("ka52")) || MeshName.Contains(TEXT("heli")))
					{
						bIsHeli = true;
					}
				}
			}
		}

		if (!bIsJet && !bIsHeli)
		{
			continue;
		}

		if (USceneComponent* Root = Actor->GetRootComponent())
		{
			Root->SetMobility(EComponentMobility::Movable);
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Root))
			{
				Prim->SetSimulatePhysics(false);
				Prim->SetEnableGravity(false);
				Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			}
		}

		const FVector StartLoc = Actor->GetActorLocation();
		FTreeFlightAgent Agent;
		Agent.Actor = Actor;
		Agent.bIsJet = bIsJet;
		Agent.LastLocation = StartLoc;
		Agent.Phase = FMath::FRandRange(0.0f, UE_TWO_PI);

		if (bIsJet)
		{
			Agent.OrbitRadiusX = 28000.0f;
			Agent.OrbitRadiusY = 18000.0f;
			Agent.BaseAltitude = FMath::Max(StartLoc.Z, 7500.0f);
			Agent.AltitudeWave = 600.0f;
			Agent.AngularSpeed = 0.18f;
			Agent.BankMultiplier = 1.0f;
			Agent.MaxHullHP = 350.0f;
			Agent.HullHP = 350.0f;
			Agent.OrbitCenter = FVector(StartLoc.X - Agent.OrbitRadiusX * FMath::Cos(Agent.Phase),
			                            StartLoc.Y - Agent.OrbitRadiusY * FMath::Sin(Agent.Phase),
			                            Agent.BaseAltitude);
		}
		else
		{
			Agent.OrbitRadiusX = 11000.0f;
			Agent.OrbitRadiusY = 8500.0f;
			Agent.BaseAltitude = FMath::Max(StartLoc.Z, 3200.0f);
			Agent.AltitudeWave = 180.0f;
			Agent.AngularSpeed = 0.13f;
			Agent.BankMultiplier = 0.65f;
			Agent.MaxHullHP = 220.0f;
			Agent.HullHP = 220.0f;
			Agent.OrbitCenter = FVector(StartLoc.X - Agent.OrbitRadiusX * FMath::Cos(Agent.Phase),
			                            StartLoc.Y - Agent.OrbitRadiusY * FMath::Sin(Agent.Phase),
			                            Agent.BaseAltitude);
		}

		Agent.bInitialized = true;
		FlightAgents.Add(Agent);
		UE_LOG(LogTemp, Log, TEXT("TreeAirTraffic: Activated %s flight for %s at alt %.0f"),
			bIsJet ? TEXT("JET") : TEXT("HELI"), *Actor->GetName(), Agent.BaseAltitude);
	}
}

void UTreeAirTrafficSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (DeltaTime <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	ScanTimer -= DeltaTime;
	if (ScanTimer <= 0.0f)
	{
		ScanForAirVehicles();
		ScanTimer = (FlightAgents.Num() > 0) ? 8.0f : 2.5f;
	}

	UWorld* World = GetWorld();

	for (FTreeFlightAgent& Agent : FlightAgents)
	{
		AActor* Actor = Agent.Actor.Get();
		if (!Actor)
		{
			continue;
		}

		// Handle respawn cooldown after being shot down
		if (Agent.RespawnTimer > 0.0f)
		{
			Agent.RespawnTimer -= DeltaTime;
			if (Agent.RespawnTimer <= 0.0f)
			{
				Agent.HullHP = Agent.MaxHullHP;
				Agent.bCrashing = false;
				Actor->SetActorHiddenInGame(false);
			}
			continue;
		}

		// Dramatic spiraling crash sequence when shot down!
		if (Agent.bCrashing)
		{
			Agent.CrashElapsed += DeltaTime;
			Agent.CrashVelocity.Z -= 980.0f * DeltaTime;
			const FVector NextLoc = Actor->GetActorLocation() + Agent.CrashVelocity * DeltaTime;
			FRotator SpinRot = Actor->GetActorRotation();
			SpinRot.Roll += 160.0f * DeltaTime;
			SpinRot.Pitch = FMath::Clamp(SpinRot.Pitch - 28.0f * DeltaTime, -65.0f, 15.0f);
			Actor->SetActorLocationAndRotation(NextLoc, SpinRot, false, nullptr, ETeleportType::TeleportPhysics);

			if (Agent.CrashElapsed >= 3.2f || NextLoc.Z < 300.0f)
			{
				if (World && CrashExplosionFX)
				{
					UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, CrashExplosionFX, NextLoc, FRotator::ZeroRotator, FVector(3.2f), true, true, ENCPoolMethod::None);
				}
				Actor->SetActorHiddenInGame(true);
				Agent.bCrashing = false;
				Agent.RespawnTimer = 25.0f;
			}
			continue;
		}

		Agent.Phase = FMath::Fmod(Agent.Phase + Agent.AngularSpeed * DeltaTime, UE_TWO_PI);

		const float CosP = FMath::Cos(Agent.Phase);
		const float SinP = FMath::Sin(Agent.Phase);
		const FVector NewLoc(
			Agent.OrbitCenter.X + Agent.OrbitRadiusX * CosP,
			Agent.OrbitCenter.Y + Agent.OrbitRadiusY * SinP,
			Agent.BaseAltitude + FMath::Sin(Agent.Phase * 2.0f) * Agent.AltitudeWave);

		const FVector Vel(
			-Agent.OrbitRadiusX * SinP * Agent.AngularSpeed,
			Agent.OrbitRadiusY * CosP * Agent.AngularSpeed,
			2.0f * FMath::Cos(Agent.Phase * 2.0f) * Agent.AltitudeWave * Agent.AngularSpeed);

		FRotator TargetRot = Vel.GetSafeNormal().Rotation();
		TargetRot.Yaw += Agent.YawOffsetDeg;

		if (Agent.bIsJet)
		{
			const float TurnCurvature = (Agent.OrbitRadiusX * Agent.OrbitRadiusY) /
				FMath::Pow(FMath::Square(Agent.OrbitRadiusX * SinP) + FMath::Square(Agent.OrbitRadiusY * CosP), 1.5f);
			const float BankDeg = FMath::Clamp(TurnCurvature * 420000.0f * Agent.BankMultiplier, 14.0f, 38.0f);
			TargetRot.Roll = -BankDeg;
		}
		else
		{
			TargetRot.Pitch = FMath::Clamp(TargetRot.Pitch - 7.5f, -15.0f, 10.0f);
			TargetRot.Roll = -14.0f * Agent.BankMultiplier;
		}

		const FRotator SmoothRot = FMath::RInterpTo(Actor->GetActorRotation(), TargetRot, DeltaTime, 4.0f);
		Actor->SetActorLocationAndRotation(NewLoc, SmoothRot, false, nullptr, ETeleportType::TeleportPhysics);
		Agent.LastLocation = NewLoc;
	}
}
