#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TreeAirTrafficSubsystem.generated.h"

USTRUCT()
struct FTreeFlightAgent
{
	GENERATED_BODY()

	TWeakObjectPtr<AActor> Actor;
	bool bIsJet = false;
	FVector OrbitCenter = FVector::ZeroVector;
	float OrbitRadiusX = 18000.0f;
	float OrbitRadiusY = 12000.0f;
	float BaseAltitude = 4500.0f;
	float AltitudeWave = 350.0f;
	float AngularSpeed = 0.22f;
	float Phase = 0.0f;
	float BankMultiplier = 1.0f;
	float YawOffsetDeg = 0.0f;
	FVector LastLocation = FVector::ZeroVector;
	bool bInitialized = false;
};

/**
 * Automatically animates static/showcase air vehicles (F-15E fighter jets,
 * Ka-52 helicopters, UAVs) in any loaded game world so they genuinely fly
 * smooth banked patrol circuits over the city with minimal CPU cost.
 */
UCLASS()
class TREECOMBAT_API UTreeAirTrafficSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	UFUNCTION(BlueprintPure, Category = "TreeCombat|Air")
	int32 GetActiveAircraftCount() const { return FlightAgents.Num(); }

private:
	void ScanForAirVehicles();
	bool IsAlreadyTracked(const AActor* Actor) const;

	UPROPERTY()
	TArray<FTreeFlightAgent> FlightAgents;

	float ScanTimer = 0.0f;
};
