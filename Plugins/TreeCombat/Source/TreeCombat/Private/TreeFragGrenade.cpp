#include "TreeFragGrenade.h"
#include "TreeTacticalComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

ATreeFragGrenade::ATreeFragGrenade()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(9.0f);
	CollisionSphere->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	RootComponent = CollisionSphere;

	GrenadeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GrenadeMesh"));
	GrenadeMesh->SetupAttachment(RootComponent);
	GrenadeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrenadeMesh->SetRelativeScale3D(FVector(0.16f, 0.16f, 0.22f));
	if (UStaticMesh* SphereAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		GrenadeMesh->SetStaticMesh(SphereAsset);
	}

	ProjectileMove = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMove"));
	ProjectileMove->UpdatedComponent = CollisionSphere;
	ProjectileMove->InitialSpeed = 1450.0f;
	ProjectileMove->MaxSpeed = 2400.0f;
	ProjectileMove->bShouldBounce = true;
	ProjectileMove->Bounciness = 0.42f;
	ProjectileMove->Friction = 0.55f;
	ProjectileMove->ProjectileGravityScale = 1.05f;
}

void ATreeFragGrenade::BeginPlay()
{
	Super::BeginPlay();

	ExplosionFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Wall_Impact.Fx_Bullet_Wall_Impact"));
	ExplosionSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/AIvsAISystem/SFX/FirstPersonTemplateWeaponFire02.FirstPersonTemplateWeaponFire02"));
}

void ATreeFragGrenade::LaunchGrenade(const FVector& Velocity, UTreeTacticalComponent* InThrowerComp)
{
	ThrowerComp = InThrowerComp;
	if (ProjectileMove)
	{
		ProjectileMove->Velocity = Velocity;
	}
}

void ATreeFragGrenade::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bDetonated)
	{
		return;
	}

	ElapsedFuse += DeltaTime;
	if (ElapsedFuse >= FuseTime)
	{
		Detonate();
	}
}

void ATreeFragGrenade::TriggerTreeWorldDestructionOnActor(
	AActor* TargetActor,
	const FVector& ImpactPoint,
	const FVector& ImpulseDir,
	float DamageAmount,
	bool bIsExplosion,
	UTreeTacticalComponent* InstigatorComp)
{
	if (!TargetActor)
	{
		return;
	}

	const FString ClsName = TargetActor->GetClass()->GetName();

	auto InvokeZeroArgEvent = [](AActor* Actor, const FName& EventName) -> bool
	{
		if (!IsValid(Actor)) return false;
		if (UFunction* Fn = Actor->FindFunction(EventName))
		{
			if (Fn->ParmsSize == 0)
			{
				Actor->ProcessEvent(Fn, nullptr);
				return true;
			}
			void* Buf = FMemory::Malloc(Fn->ParmsSize, FMath::Max<uint32>(16, Fn->GetMinAlignment()));
			FMemory::Memzero(Buf, Fn->ParmsSize);
			for (TFieldIterator<FProperty> It(Fn); It && (It->PropertyFlags & CPF_Parm); ++It)
			{
				It->InitializeValue_InContainer(Buf);
			}
			Actor->ProcessEvent(Fn, Buf);
			for (TFieldIterator<FProperty> It(Fn); It && (It->PropertyFlags & CPF_Parm); ++It)
			{
				It->DestroyValue_InContainer(Buf);
			}
			FMemory::Free(Buf);
			return true;
		}
		return false;
	};

	// 1. Destructible Masonry Yard Walls (BP_TW_YardWall)
	if (ClsName.Contains(TEXT("YardWall")))
	{
		if (bIsExplosion || DamageAmount >= 80.0f)
		{
			if (InvokeZeroArgEvent(TargetActor, FName("TW Ram Wall")) && InstigatorComp)
			{
				InstigatorComp->PushKillfeedMessage(TEXT("BREACHED MASONRY WALL"), true);
			}
		}
		else
		{
			InvokeZeroArgEvent(TargetActor, FName("TW Stress Infill"));
		}
		return;
	}

	// 2. Destructible Cars (BP_DamageCar: HP, LoseDoor, LoseWheels, Wreck)
	if (ClsName.Contains(TEXT("DamageCar")))
	{
		float CurrentHP = 100.0f;
		if (FDoubleProperty* DHP = FindFProperty<FDoubleProperty>(TargetActor->GetClass(), FName("HP")))
		{
			CurrentHP = (float)DHP->GetPropertyValue_InContainer(TargetActor) - DamageAmount;
			DHP->SetPropertyValue_InContainer(TargetActor, (double)FMath::Max(0.0f, CurrentHP));
		}
		else if (FFloatProperty* FHP = FindFProperty<FFloatProperty>(TargetActor->GetClass(), FName("HP")))
		{
			CurrentHP = FHP->GetPropertyValue_InContainer(TargetActor) - DamageAmount;
			FHP->SetPropertyValue_InContainer(TargetActor, FMath::Max(0.0f, CurrentHP));
		}
		else
		{
			CurrentHP = bIsExplosion ? 0.0f : 50.0f;
		}

		if (bIsExplosion || CurrentHP <= 0.0f)
		{
			InvokeZeroArgEvent(TargetActor, FName("LoseDoor"));
			InvokeZeroArgEvent(TargetActor, FName("LoseWheels"));
			InvokeZeroArgEvent(TargetActor, FName("Wreck"));
			if (InstigatorComp)
			{
				InstigatorComp->PushKillfeedMessage(TEXT("VEHICLE WRECKED"), true);
			}
		}
		else if (CurrentHP <= 45.0f)
		{
			InvokeZeroArgEvent(TargetActor, FName("LoseWheels"));
		}
		else if (CurrentHP <= 75.0f)
		{
			InvokeZeroArgEvent(TargetActor, FName("LoseDoor"));
		}
		return;
	}

	// 3. Street Transport Vehicles (BP_StreetTransport: TW Fracture Pane, TW Front Impact)
	if (ClsName.Contains(TEXT("StreetTransport")))
	{
		InvokeZeroArgEvent(TargetActor, FName("TW Fracture Pane"));
		if (bIsExplosion || DamageAmount >= 45.0f)
		{
			InvokeZeroArgEvent(TargetActor, FName("TW Front Impact"));
		}
		return;
	}

	// 4. Explosive Barrels (BP_ExplosiveBarrel)
	if (ClsName.Contains(TEXT("ExplosiveBarrel")))
	{
		if (FDoubleProperty* DHP = FindFProperty<FDoubleProperty>(TargetActor->GetClass(), FName("Health")))
		{
			const double NewHP = DHP->GetPropertyValue_InContainer(TargetActor) - (double)DamageAmount;
			DHP->SetPropertyValue_InContainer(TargetActor, FMath::Max(0.0, NewHP));
		}
		else if (FFloatProperty* FHP = FindFProperty<FFloatProperty>(TargetActor->GetClass(), FName("Health")))
		{
			const float NewHP = FHP->GetPropertyValue_InContainer(TargetActor) - DamageAmount;
			FHP->SetPropertyValue_InContainer(TargetActor, FMath::Max(0.0f, NewHP));
		}
		return;
	}
}

void ATreeFragGrenade::Detonate()
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;

	UWorld* World = GetWorld();
	const FVector BlastLoc = GetActorLocation();
	UTreeTacticalComponent* InstComp = ThrowerComp.Get();
	AActor* InstActor = InstComp ? InstComp->GetOwner() : GetInstigator();
	AController* InstCtrl = InstActor ? InstActor->GetInstigatorController() : nullptr;

	// 1. Visual explosion VFX + low-pitched boom sound
	if (World && ExplosionFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			ExplosionFX,
			BlastLoc,
			FRotator::ZeroRotator,
			FVector(1.15f),
			true,
			true,
			ENCPoolMethod::None);
	}
	if (World && ExplosionSound)
	{
		UGameplayStatics::PlaySoundAtLocation(World, ExplosionSound, BlastLoc, 1.8f, 0.42f);
	}

	// 2. Standard UE Radial Damage (triggers ExplosiveBarrels, Chaos GeometryCollections, destructibles)
	if (World)
	{
		TArray<AActor*> IgnoreActors;
		IgnoreActors.Add(this);
		UGameplayStatics::ApplyRadialDamageWithFalloff(
			World,
			MaxBlastDamage,
			40.0f,
			BlastLoc,
			BlastRadius * 0.35f,
			BlastRadius,
			1.0f,
			nullptr,
			IgnoreActors,
			this,
			InstCtrl);

		// 3. Sweep all actors in blast radius to trigger TreeWorld custom destruction + AI damage + physics impulses
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TreeGrenadeBlast), false, this);
		FCollisionObjectQueryParams ObjParams;
		ObjParams.AddObjectTypesToQuery(ECC_Pawn);
		ObjParams.AddObjectTypesToQuery(ECC_PhysicsBody);
		ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
		ObjParams.AddObjectTypesToQuery(ECC_Vehicle);
		ObjParams.AddObjectTypesToQuery(ECC_Destructible);

		World->OverlapMultiByObjectType(
			Overlaps,
			BlastLoc,
			FQuat::Identity,
			ObjParams,
			FCollisionShape::MakeSphere(BlastRadius),
			QueryParams);

		TSet<AActor*> ProcessedActors;
		for (const FOverlapResult& Ov : Overlaps)
		{
			AActor* HitActor = Ov.GetActor();
			if (!HitActor || HitActor == this || ProcessedActors.Contains(HitActor))
			{
				continue;
			}
			ProcessedActors.Add(HitActor);

			const FVector ToTarget = HitActor->GetActorLocation() - BlastLoc;
			const float Dist = ToTarget.Size();
			const float Falloff = FMath::Clamp(1.0f - (Dist / BlastRadius), 0.15f, 1.0f);
			const float BlastDmg = MaxBlastDamage * Falloff;
			const FVector BlastDir = ToTarget.GetSafeNormal();

			// Trigger TreeWorld destruction Blueprints (YardWall, DamageCar, StreetTransport, ExplosiveBarrel)
			TriggerTreeWorldDestructionOnActor(HitActor, HitActor->GetActorLocation(), BlastDir, BlastDmg, true, InstComp);

			// Deliver lethal blast damage to AI combatants (BP_AI_TW / BP_Police)
			if (HitActor != InstActor && (HitActor->IsA<APawn>() || HitActor->FindFunction(FName("TakeDamage"))))
			{
				if (UFunction* TakeDmgFn = HitActor->FindFunction(FName("TakeDamage")))
				{
					if (TakeDmgFn->ParmsSize == 0)
					{
						HitActor->ProcessEvent(TakeDmgFn, nullptr);
					}
					else
					{
						void* Buf = FMemory::Malloc(TakeDmgFn->ParmsSize, FMath::Max<uint32>(16, TakeDmgFn->GetMinAlignment()));
						FMemory::Memzero(Buf, TakeDmgFn->ParmsSize);
						for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It)
						{
							It->InitializeValue_InContainer(Buf);
						}
						for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It)
						{
							FProperty* Prop = *It;
							if (!Prop || (Prop->PropertyFlags & CPF_ReturnParm)) continue;
							const FString PName = Prop->GetName().ToLower();
							if (PName.Contains(TEXT("damage")))
							{
								if (FDoubleProperty* DProp = CastField<FDoubleProperty>(Prop))
									DProp->SetPropertyValue_InContainer(Buf, (double)BlastDmg);
								else if (FFloatProperty* FProp = CastField<FFloatProperty>(Prop))
									FProp->SetPropertyValue_InContainer(Buf, BlastDmg);
							}
						}
						HitActor->ProcessEvent(TakeDmgFn, Buf);
						for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It)
						{
							It->DestroyValue_InContainer(Buf);
						}
						FMemory::Free(Buf);
					}
				}

				if (InstComp)
				{
					InstComp->OnExplosionHitCombatant(HitActor);
				}
			}

			// Apply physical radial impulse to any simulating physics bodies / chunks / cars
			TArray<UPrimitiveComponent*> Prims;
			HitActor->GetComponents<UPrimitiveComponent>(Prims);
			for (UPrimitiveComponent* Prim : Prims)
			{
				if (Prim && Prim->IsSimulatingPhysics())
				{
					Prim->AddRadialImpulse(BlastLoc, BlastRadius, BlastImpulse * Falloff, RIF_Linear, true);
				}
			}
		}

		// 4. Camera concussion impulse on nearby player
		if (InstComp)
		{
			const float PlayerDist = InstActor ? FVector::Dist(InstActor->GetActorLocation(), BlastLoc) : 9999.0f;
			if (PlayerDist < BlastRadius * 2.2f)
			{
				const float ShakeScale = FMath::Clamp(1.0f - (PlayerDist / (BlastRadius * 2.2f)), 0.15f, 1.0f);
				InstComp->AddCameraImpulse(ShakeScale * 3.5f);
			}
		}
	}

	Destroy();
}
