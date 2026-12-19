#include "TreeAirTrafficSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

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

void UTreeAirTrafficSubsystem::ScanForAirVehicles()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Prune any streamed-out or destroyed actors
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

		// Skip blocking volumes or companion drones that already have their own AI
		if (Combined.Contains(TEXT("blockingvolume")) || Combined.Contains(TEXT("companion")) || Combined.Contains(TEXT("water_plane")))
		{
			continue;
		}

		bool bIsJet = Combined.Contains(TEXT("f15")) || Combined.Contains(TEXT("fighter")) || Combined.Contains(TEXT("uav_plane"));
		bool bIsHeli = Combined.Contains(TEXT("ka52")) || Combined.Contains(TEXT("heli"));

		// Also inspect SkeletalMeshComponent asset names in case it's a raw SkeletalMeshActor (like SK_West_Fighter_F15E)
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

		// Ensure root component is movable and disable physics simulation so flight path is silky smooth
		if (USceneComponent* Root = Actor->GetRootComponent())
		{
			Root->SetMobility(EComponentMobility::Movable);
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Root))
			{
				Prim->SetSimulatePhysics(false);
				Prim->SetEnableGravity(false);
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
			// Wide, fast, dramatic fighter jet racetrack high over the city
			Agent.OrbitRadiusX = 28000.0f;
			Agent.OrbitRadiusY = 18000.0f;
			Agent.BaseAltitude = FMath::Max(StartLoc.Z, 7500.0f);
			Agent.AltitudeWave = 600.0f;
			Agent.AngularSpeed = 0.18f; // ~4500 cm/s cruising speed
			Agent.BankMultiplier = 1.0f;
			Agent.OrbitCenter = FVector(StartLoc.X - Agent.OrbitRadiusX * FMath::Cos(Agent.Phase),
			                            StartLoc.Y - Agent.OrbitRadiusY * FMath::Sin(Agent.Phase),
			                            Agent.BaseAltitude);
		}
		else
		{
			// Lower-altitude tactical Ka-52 attack helicopter patrol circuit
			Agent.OrbitRadiusX = 11000.0f;
			Agent.OrbitRadiusY = 8500.0f;
			Agent.BaseAltitude = FMath::Max(StartLoc.Z, 3200.0f);
			Agent.AltitudeWave = 180.0f;
			Agent.AngularSpeed = 0.13f; // ~1250 cm/s patrol speed
			Agent.BankMultiplier = 0.65f;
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

	// Periodically scan for newly streamed-in World Partition air vehicles
	ScanTimer -= DeltaTime;
	if (ScanTimer <= 0.0f)
	{
		ScanForAirVehicles();
		ScanTimer = 2.0f;
	}

	for (FTreeFlightAgent& Agent : FlightAgents)
	{
		AActor* Actor = Agent.Actor.Get();
		if (!Actor)
		{
			continue;
		}

		Agent.Phase = FMath::Fmod(Agent.Phase + Agent.AngularSpeed * DeltaTime, UE_TWO_PI);

		// Compute smooth elliptical patrol position + gentle altitude wave
		const float CosP = FMath::Cos(Agent.Phase);
		const float SinP = FMath::Sin(Agent.Phase);
		const FVector NewLoc(
			Agent.OrbitCenter.X + Agent.OrbitRadiusX * CosP,
			Agent.OrbitCenter.Y + Agent.OrbitRadiusY * SinP,
			Agent.BaseAltitude + FMath::Sin(Agent.Phase * 2.0f) * Agent.AltitudeWave);

		// Analytical tangent velocity for silky-smooth heading
		const FVector Vel(
			-Agent.OrbitRadiusX * SinP * Agent.AngularSpeed,
			Agent.OrbitRadiusY * CosP * Agent.AngularSpeed,
			2.0f * FMath::Cos(Agent.Phase * 2.0f) * Agent.AltitudeWave * Agent.AngularSpeed);

		FRotator TargetRot = Vel.GetSafeNormal().Rotation();
		TargetRot.Yaw += Agent.YawOffsetDeg;

		if (Agent.bIsJet)
		{
			// Fighter jet banks naturally into the turn
			const float TurnCurvature = (Agent.OrbitRadiusX * Agent.OrbitRadiusY) /
				FMath::Pow(FMath::Square(Agent.OrbitRadiusX * SinP) + FMath::Square(Agent.OrbitRadiusY * CosP), 1.5f);
			const float BankDeg = FMath::Clamp(TurnCurvature * 420000.0f * Agent.BankMultiplier, 14.0f, 38.0f);
			TargetRot.Roll = -BankDeg;
		}
		else
		{
			// Helicopter pitches slightly nose-down for forward thrust and banks gently
			TargetRot.Pitch = FMath::Clamp(TargetRot.Pitch - 7.5f, -15.0f, 10.0f);
			TargetRot.Roll = -14.0f * Agent.BankMultiplier;
		}

		const FRotator SmoothRot = FMath::RInterpTo(Actor->GetActorRotation(), TargetRot, DeltaTime, 4.0f);
		Actor->SetActorLocationAndRotation(NewLoc, SmoothRot, false, nullptr, ETeleportType::TeleportPhysics);
		Agent.LastLocation = NewLoc;
	}
}
