#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TreeFragGrenade.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UPointLightComponent;
class UNiagaraSystem;
class USoundBase;
class UTreeTacticalComponent;

/**
 * Battlefield-grade M67 Frag Grenade:
 * - Realistic ballistic arc & wall/floor bounces
 * - 2.3s fuse with subtle blinking warning glint
 * - Radial detonation triggers ALL TreeWorld destruction:
 *   BP_TW_YardWall (TW Ram Wall), BP_DamageCar (LoseDoor/LoseWheels/Wreck),
 *   BP_StreetTransport (TW Fracture Pane / TW Front Impact), BP_ExplosiveBarrel,
 *   Chaos GeometryCollections, physics impulses, and AI eliminations!
 */
UCLASS()
class TREECOMBAT_API ATreeFragGrenade : public AActor
{
	GENERATED_BODY()

public:
	ATreeFragGrenade();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void LaunchGrenade(const FVector& Velocity, UTreeTacticalComponent* InThrowerComp);

	static void TriggerTreeWorldDestructionOnActor(AActor* TargetActor, const FVector& ImpactPoint, const FVector& ImpulseDir, float DamageAmount, bool bIsExplosion, UTreeTacticalComponent* InstigatorComp);

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> GrenadeMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> ProjectileMove;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> ExplosionFX;

	UPROPERTY()
	TObjectPtr<USoundBase> ExplosionSound;

	UPROPERTY(EditAnywhere, Category = "Grenade")
	float FuseTime = 2.3f;

	UPROPERTY(EditAnywhere, Category = "Grenade")
	float BlastRadius = 720.0f;

	UPROPERTY(EditAnywhere, Category = "Grenade")
	float MaxBlastDamage = 260.0f;

	UPROPERTY(EditAnywhere, Category = "Grenade")
	float BlastImpulse = 85000.0f;

private:
	void Detonate();

	float ElapsedFuse = 0.0f;
	bool bDetonated = false;
	TWeakObjectPtr<UTreeTacticalComponent> ThrowerComp;
};
