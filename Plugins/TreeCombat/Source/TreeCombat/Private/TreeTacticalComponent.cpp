#include "TreeTacticalComponent.h"
#include "TreeTacticalHUDWidget.h"
#include "TreeTitleIntroSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Sound/SoundBase.h"
#include "Widgets/SWeakWidget.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/LineBatchComponent.h"
#include "Components/DecalComponent.h"

UTreeTacticalComponent::UTreeTacticalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UTreeTacticalComponent::BeginPlay()
{
	Super::BeginPlay();

	CurrentAmmo = MagazineSize;
	OwnerChar = Cast<ACharacter>(GetOwner());

	// Load existing TreeWorld weapon sound, montage, and clean impact VFX/decals (no BP_Bullet PointLights!)
	FireSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/AIvsAISystem/SFX/FirstPersonTemplateWeaponFire02.FirstPersonTemplateWeaponFire02"));
	FireMontage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/AIvsAISystem/DemoContent/FPS_Content/Animations/FirstPersonFire_Montage.FirstPersonFire_Montage"));
	ImpactWallFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Wall_Impact.Fx_Bullet_Wall_Impact"));
	ImpactMetalFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Metal_Impact.Fx_Bullet_Metal_Impact"));
	ImpactWoodFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Wood_Impact.Fx_Bullet_Wood_Impact"));
	ImpactGlassFX = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Prefabs/For_Games/Impact_Fx_Only/Fx_Bullet_Glass_Impact.Fx_Bullet_Glass_Impact"));
	DecalHoleWall = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Sources/MTL/Instance/MI_Hole_Wall.MI_Hole_Wall"));
	DecalHoleMetal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Sources/MTL/Instance/MI_Hole_Metal.MI_Hole_Metal"));
	DecalHoleWood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Sources/MTL/Instance/MI_Hole_Wood.MI_Hole_Wood"));
	DecalHoleGlass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Bullet_Impact_Hit/Sources/MTL/Instance/MI_Hole_Glass.MI_Hole_Glass"));

	CacheOwnerComponents();
	TryBindInputs();
	CreateTacticalHUD();
}

void UTreeTacticalComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Cleanly remove any applied camera roll before teardown
	if (APlayerController* PC = CachedPC.Get())
	{
		if (!FMath::IsNearlyZero(LastAppliedRoll))
		{
			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll -= LastAppliedRoll;
			PC->SetControlRotation(CtrlRot);
			LastAppliedRoll = 0.0f;
		}
	}

	RemoveTacticalHUD();
	Super::EndPlay(EndPlayReason);
}

void UTreeTacticalComponent::CacheOwnerComponents()
{
	ACharacter* Char = OwnerChar.Get();
	if (!Char)
	{
		return;
	}

	if (UCapsuleComponent* Cap = Char->GetCapsuleComponent())
	{
		StandingHalfHeight = FMath::Max(60.0f, Cap->GetUnscaledCapsuleHalfHeight());
		CurrentHalfHeight = StandingHalfHeight;
	}
	if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
	{
		StandWalkSpeed = FMath::Max(300.0f, Move->MaxWalkSpeed);
		Move->NavAgentProps.bCanCrouch = true;
	}
	// Prevent the inherited 3rd-person CharacterMesh0 from ever clipping into the 1st-person camera
	if (USkeletalMeshComponent* BaseMesh = Char->GetMesh())
	{
		BaseMesh->SetOwnerNoSee(true);
	}

	TArray<UActorComponent*> Comps;
	Char->GetComponents(Comps);
	for (UActorComponent* C : Comps)
	{
		if (!C) continue;
		const FString Name = C->GetName();

		if (UCameraComponent* Cam = Cast<UCameraComponent>(C))
		{
			if (Name.Contains(TEXT("FPS_Camera")))
			{
				FPSCamera = Cam;
				Cam->bUsePawnControlRotation = true;
			}
			else if (Name.Contains(TEXT("TW_CameraTP")) || Name.Contains(TEXT("CameraTP")))
			{
				TPCamera = Cam;
			}
		}
		else if (USpringArmComponent* Arm = Cast<USpringArmComponent>(C))
		{
			SpringArm = Arm;
		}
		else if (USkeletalMeshComponent* Skel = Cast<USkeletalMeshComponent>(C))
		{
			if (Name.Contains(TEXT("SK_Arms")))
			{
				ArmsMesh = Skel;
			}
			else if (Name.Contains(TEXT("SK_Gun")))
			{
				GunMesh = Skel;
			}
			else if (Name.Contains(TEXT("TW_ViewModel")))
			{
				ViewModelMesh = Skel;
			}
			else if (Name.Contains(TEXT("TW_Body")))
			{
				BodyMesh = Skel;
			}
		}
	}

	if (!bCachedBaseTransforms)
	{
		if (FPSCamera.IsValid())
		{
			BaseFPSCameraRelLoc = FPSCamera->GetRelativeLocation();
			StandingCameraZ = BaseFPSCameraRelLoc.Z;
			CurrentCameraZ = StandingCameraZ;
		}
		if (ArmsMesh.IsValid())
		{
			BaseArmsRelLoc = ArmsMesh->GetRelativeLocation();
			BaseArmsRelRot = ArmsMesh->GetRelativeRotation();
			bArmsAttachedToFPSCam = (ArmsMesh->GetAttachParent() == FPSCamera.Get());
		}
		if (GunMesh.IsValid())
		{
			BaseGunRelLoc = GunMesh->GetRelativeLocation();
			BaseGunRelRot = GunMesh->GetRelativeRotation();
			bGunAttachedToArms = (GunMesh->GetAttachParent() == ArmsMesh.Get());
			bGunAttachedToFPSCam = (GunMesh->GetAttachParent() == FPSCamera.Get());
		}
		if (BodyMesh.IsValid())
		{
			BaseBodyRelLoc = BodyMesh->GetRelativeLocation();
			BaseBodyRelRot = BodyMesh->GetRelativeRotation();
		}
		bCachedBaseTransforms = true;
	}
}

void UTreeTacticalComponent::TryBindInputs()
{
	if (bInputsBound)
	{
		return;
	}

	ACharacter* Char = OwnerChar.Get();
	if (!Char)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	if (!PC || !PC->IsLocalController() || !PC->InputComponent)
	{
		return;
	}

	CachedPC = PC;
	UInputComponent* IC = PC->InputComponent;

	// Helper to bind key on PlayerController InputComponent (higher priority than Pawn)
	auto BindKey = [&](const FKey& Key, EInputEvent Event, auto Func, bool bConsume)
	{
		FInputKeyBinding& Binding = IC->BindKey(Key, Event, this, Func);
		Binding.bConsumeInput = bConsume;
	};

	// Firing (consumes LMB so legacy inaccurate FPS_Character / BP_TreeHero2 LMB traces do not double-fire)
	BindKey(EKeys::LeftMouseButton, IE_Pressed, &UTreeTacticalComponent::StartFire, true);
	BindKey(EKeys::LeftMouseButton, IE_Released, &UTreeTacticalComponent::StopFire, true);
	BindKey(EKeys::Gamepad_RightTrigger, IE_Pressed, &UTreeTacticalComponent::StartFire, true);
	BindKey(EKeys::Gamepad_RightTrigger, IE_Released, &UTreeTacticalComponent::StopFire, true);

	// True Aim-Down-Sights (consumes RMB so legacy FOV-only ADS does not fight us)
	BindKey(EKeys::RightMouseButton, IE_Pressed, &UTreeTacticalComponent::StartADS, true);
	BindKey(EKeys::RightMouseButton, IE_Released, &UTreeTacticalComponent::StopADS, true);
	BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, &UTreeTacticalComponent::StartADS, true);
	BindKey(EKeys::Gamepad_LeftTrigger, IE_Released, &UTreeTacticalComponent::StopADS, true);

	// Reload
	BindKey(EKeys::R, IE_Pressed, &UTreeTacticalComponent::StartReload, true);
	BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, &UTreeTacticalComponent::StartReload, true);

	// Crouch (C toggle, LeftControl hold)
	BindKey(EKeys::C, IE_Pressed, &UTreeTacticalComponent::ToggleCrouch, true);
	BindKey(EKeys::LeftControl, IE_Pressed, &UTreeTacticalComponent::StartCrouchHold, true);
	BindKey(EKeys::LeftControl, IE_Released, &UTreeTacticalComponent::StopCrouchHold, true);
	BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, &UTreeTacticalComponent::ToggleCrouch, true);

	// Lay down / Prone (Z or X toggle)
	BindKey(EKeys::Z, IE_Pressed, &UTreeTacticalComponent::ToggleProne, true);
	BindKey(EKeys::X, IE_Pressed, &UTreeTacticalComponent::ToggleProne, true);

	// Lean Left / Right (Q / E)
	BindKey(EKeys::Q, IE_Pressed, &UTreeTacticalComponent::OnLeanLeftPressed, true);
	BindKey(EKeys::Q, IE_Released, &UTreeTacticalComponent::OnLeanLeftReleased, true);
	BindKey(EKeys::E, IE_Pressed, &UTreeTacticalComponent::OnLeanRightPressed, true);
	BindKey(EKeys::E, IE_Released, &UTreeTacticalComponent::OnLeanRightReleased, true);
	BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, &UTreeTacticalComponent::OnLeanLeftPressed, true);
	BindKey(EKeys::Gamepad_LeftShoulder, IE_Released, &UTreeTacticalComponent::OnLeanLeftReleased, true);
	BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, &UTreeTacticalComponent::OnLeanRightPressed, true);
	BindKey(EKeys::Gamepad_RightShoulder, IE_Released, &UTreeTacticalComponent::OnLeanRightReleased, true);

	// Space stands up from crouch/prone without consuming normal jump when standing
	BindKey(EKeys::SpaceBar, IE_Pressed, &UTreeTacticalComponent::OnJumpPressed, false);

	bInputsBound = true;
}

void UTreeTacticalComponent::CreateTacticalHUD()
{
	if (HUDViewportContainer.IsValid())
	{
		return;
	}

	ACharacter* Char = OwnerChar.Get();
	if (!Char)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (GEngine && GEngine->GameViewport)
	{
		HUDWidget = SNew(STreeTacticalHUDWidget).CombatComponent(this);
		HUDViewportContainer = SNew(SWeakWidget).PossiblyNullContent(HUDWidget.ToSharedRef());
		GEngine->GameViewport->AddViewportWidgetContent(HUDViewportContainer.ToSharedRef(), 50);
	}
}

void UTreeTacticalComponent::RemoveTacticalHUD()
{
	if (HUDViewportContainer.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(HUDViewportContainer.ToSharedRef());
	}
	HUDViewportContainer.Reset();
	HUDWidget.Reset();
}

void UTreeTacticalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!OwnerChar.IsValid())
	{
		OwnerChar = Cast<ACharacter>(GetOwner());
		if (!OwnerChar.IsValid())
		{
			return;
		}
	}

	if (!bCachedBaseTransforms)
	{
		CacheOwnerComponents();
	}
	if (!bInputsBound)
	{
		TryBindInputs();
		CreateTacticalHUD();
	}

	CheckRespawnAmmoReset();

	TimeSinceLastShot += DeltaTime;
	HitmarkerAlpha = FMath::Max(0.0f, HitmarkerAlpha - DeltaTime * 4.5f);
	HitFeedbackAlpha = FMath::Max(0.0f, HitFeedbackAlpha - DeltaTime * 1.15f);
	RecoilBloom = FMath::FInterpTo(RecoilBloom, 0.0f, DeltaTime, 8.0f);
	if (StatusBannerTimer > 0.0f)
	{
		StatusBannerTimer -= DeltaTime;
		if (StatusBannerTimer <= 0.0f)
		{
			StatusBanner.Empty();
		}
	}

	// Smooth recoil recovery
	if (RecoilPitchRecover > 0.001f && !bFireHeld && CachedPC.IsValid())
	{
		const float RecoverStep = FMath::Min(RecoilPitchRecover, DeltaTime * 4.5f);
		CachedPC->AddPitchInput(RecoverStep);
		RecoilPitchRecover -= RecoverStep;
	}

	// Reload progress
	if (bIsReloading)
	{
		ReloadElapsed += DeltaTime;
		if (ReloadElapsed >= ReloadDuration)
		{
			FinishReload();
		}
	}

	// Compute dynamic spread for HUD & firing
	float BaseSpread = 1.35f;
	if (bIsADS)
	{
		switch (CurrentStance)
		{
		case ETreeStance::Prone:     BaseSpread = 0.04f; break;
		case ETreeStance::Crouching: BaseSpread = 0.08f; break;
		default:                     BaseSpread = 0.12f; break;
		}
	}
	else
	{
		switch (CurrentStance)
		{
		case ETreeStance::Prone:     BaseSpread = 0.55f; break;
		case ETreeStance::Crouching: BaseSpread = 0.85f; break;
		default:                     BaseSpread = 1.35f; break;
		}
	}
	const float Speed2D = OwnerChar->GetVelocity().Size2D();
	const float MoveSpread = (Speed2D / FMath::Max(1.0f, StandWalkSpeed)) * (bIsADS ? 0.18f : 1.15f);
	const float TargetSpread = BaseSpread + MoveSpread + RecoilBloom;
	CurrentSpreadDegrees = FMath::FInterpTo(CurrentSpreadDegrees, TargetSpread, DeltaTime, 12.0f);

	// Full-auto fire loop
	if (bFireHeld && !bIsReloading && !IsOwnerDead())
	{
		if (TimeSinceLastShot >= FireInterval)
		{
			if (CurrentAmmo > 0)
			{
				ExecuteShot();
			}
			else
			{
				if (ReserveAmmo > 0)
				{
					StartReload();
				}
				else
				{
					TimeSinceLastShot = 0.0f;
					StatusBanner = TEXT("OUT OF AMMO");
					StatusBannerTimer = 1.2f;
				}
			}
		}
	}

	UpdateStanceAndMovement(DeltaTime);
	UpdateCameraADSAndLean(DeltaTime);
	UpdateViewModelADS(DeltaTime);
}

void UTreeTacticalComponent::StartFire()
{
	if (IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld()))
	{
		return;
	}
	bFireHeld = true;
	if (!bIsReloading && TimeSinceLastShot >= FireInterval)
	{
		if (CurrentAmmo > 0)
		{
			ExecuteShot();
		}
		else if (ReserveAmmo > 0)
		{
			StartReload();
		}
	}
}

void UTreeTacticalComponent::StopFire()
{
	bFireHeld = false;
}

void UTreeTacticalComponent::StartReload()
{
	if (bIsReloading || IsOwnerDead())
	{
		return;
	}
	if (CurrentAmmo >= MagazineSize || ReserveAmmo <= 0)
	{
		return;
	}

	bIsReloading = true;
	ReloadElapsed = 0.0f;
	StatusBanner = TEXT("RELOADING");
	StatusBannerTimer = ReloadDuration;
}

void UTreeTacticalComponent::CancelReload()
{
	bIsReloading = false;
	ReloadElapsed = 0.0f;
}

void UTreeTacticalComponent::FinishReload()
{
	bIsReloading = false;
	ReloadElapsed = 0.0f;

	const int32 Needed = MagazineSize - CurrentAmmo;
	const int32 ToLoad = FMath::Min(Needed, ReserveAmmo);
	CurrentAmmo += ToLoad;
	ReserveAmmo -= ToLoad;
}

void UTreeTacticalComponent::AddReserveAmmo(int32 Amount)
{
	ReserveAmmo = FMath::Clamp(ReserveAmmo + Amount, 0, MaxReserveAmmo);
}

void UTreeTacticalComponent::RefillAllAmmo()
{
	CurrentAmmo = MagazineSize;
	ReserveAmmo = FMath::Max(ReserveAmmo, 150);
	bIsReloading = false;
	ReloadElapsed = 0.0f;
}

void UTreeTacticalComponent::StartADS()
{
	if (IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld()))
	{
		return;
	}
	bIsADS = true;

	// If currently in 3rd-person, immediately switch to true 1st-person gun sights!
	if (TPCamera.IsValid() && FPSCamera.IsValid() && TPCamera->IsActive())
	{
		bWasThirdPersonBeforeADS = true;
		TPCamera->SetActive(false);
		FPSCamera->SetActive(true);
		if (ArmsMesh.IsValid()) ArmsMesh->SetVisibility(true, true);
		if (GunMesh.IsValid()) GunMesh->SetVisibility(true, true);
		if (BodyMesh.IsValid()) BodyMesh->SetVisibility(false, true);
	}
	else
	{
		bWasThirdPersonBeforeADS = false;
	}
}

void UTreeTacticalComponent::StopADS()
{
	bIsADS = false;

	if (bWasThirdPersonBeforeADS && TPCamera.IsValid() && FPSCamera.IsValid())
	{
		bWasThirdPersonBeforeADS = false;
		FPSCamera->SetActive(false);
		TPCamera->SetActive(true);
		if (ArmsMesh.IsValid()) ArmsMesh->SetVisibility(false, true);
		if (GunMesh.IsValid()) GunMesh->SetVisibility(false, true);
		if (BodyMesh.IsValid()) BodyMesh->SetVisibility(true, true);
	}
}

void UTreeTacticalComponent::ToggleCrouch()
{
	if (CurrentStance == ETreeStance::Crouching)
	{
		SetStance(ETreeStance::Standing);
	}
	else
	{
		SetStance(ETreeStance::Crouching);
	}
}

void UTreeTacticalComponent::StartCrouchHold()
{
	if (CurrentStance == ETreeStance::Standing)
	{
		SetStance(ETreeStance::Crouching);
	}
}

void UTreeTacticalComponent::StopCrouchHold()
{
	if (CurrentStance == ETreeStance::Crouching)
	{
		SetStance(ETreeStance::Standing);
	}
}

void UTreeTacticalComponent::ToggleProne()
{
	if (CurrentStance == ETreeStance::Prone)
	{
		SetStance(ETreeStance::Standing);
	}
	else
	{
		SetStance(ETreeStance::Prone);
	}
}

void UTreeTacticalComponent::SetStance(ETreeStance NewStance)
{
	if (NewStance == CurrentStance)
	{
		return;
	}

	float TargetHalf = StandingHalfHeight;
	if (NewStance == ETreeStance::Crouching) TargetHalf = CrouchHalfHeight;
	else if (NewStance == ETreeStance::Prone) TargetHalf = ProneHalfHeight;

	// If rising to a taller stance, verify overhead clearance first
	if (TargetHalf > CurrentHalfHeight && !HasStandUpClearance(TargetHalf))
	{
		// Try stepping up to crouch if standing is blocked
		if (NewStance == ETreeStance::Standing && CurrentStance == ETreeStance::Prone && HasStandUpClearance(CrouchHalfHeight))
		{
			CurrentStance = ETreeStance::Crouching;
		}
		return;
	}

	CurrentStance = NewStance;
}

void UTreeTacticalComponent::OnLeanLeftPressed()  { bLeanLeftHeld = true; }
void UTreeTacticalComponent::OnLeanLeftReleased() { bLeanLeftHeld = false; }
void UTreeTacticalComponent::OnLeanRightPressed()  { bLeanRightHeld = true; }
void UTreeTacticalComponent::OnLeanRightReleased() { bLeanRightHeld = false; }

void UTreeTacticalComponent::OnJumpPressed()
{
	if (CurrentStance == ETreeStance::Prone)
	{
		SetStance(ETreeStance::Crouching);
	}
	else if (CurrentStance == ETreeStance::Crouching)
	{
		SetStance(ETreeStance::Standing);
	}
}

float UTreeTacticalComponent::GetReloadProgress() const
{
	if (!bIsReloading || ReloadDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(ReloadElapsed / ReloadDuration, 0.0f, 1.0f);
}

bool UTreeTacticalComponent::TraceBallisticRay(const FVector& Start, const FVector& End, FHitResult& OutHit) const
{
	UWorld* World = GetWorld();
	ACharacter* Char = OwnerChar.Get();
	if (!World || !Char)
	{
		return false;
	}

	// ObjectTypes MUST include PhysicsBody (Ragdoll) because BP_AI_TW & BP_Police ignore ECC_Visibility!
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjParams.AddObjectTypesToQuery(ECC_Vehicle);
	ObjParams.AddObjectTypesToQuery(ECC_Destructible);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TreeTacticalShot), true, Char);
	QueryParams.bReturnPhysicalMaterial = true;

	TArray<FHitResult> Hits;
	if (!World->LineTraceMultiByObjectType(Hits, Start, End, ObjParams, QueryParams))
	{
		return false;
	}

	for (const FHitResult& H : Hits)
	{
		AActor* HitActor = H.GetActor();
		UPrimitiveComponent* HitComp = H.GetComponent();
		if (!HitActor || HitActor == Char)
		{
			continue;
		}
		if (HitComp && HitComp->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		// Skip already-dead ragdolls so bullets don't get eaten by corpses
		if (HitActor->IsA<APawn>() && IsActorAlreadyDead(HitActor))
		{
			continue;
		}
		OutHit = H;
		return true;
	}

	return false;
}

void UTreeTacticalComponent::DrawCleanTracer(const FVector& Start, const FVector& End) const
{
	UWorld* World = GetWorld();
	ULineBatchComponent* LineBatch = World ? World->GetLineBatcher(UWorld::ELineBatcherType::World) : nullptr;
	if (!LineBatch)
	{
		return;
	}
	// Short, crisp ballistic tracer streak (zero dynamic PointLights, zero wall-bounce artifacts)
	const FVector Dir = (End - Start).GetSafeNormal();
	const FVector VisualStart = Start + Dir * 22.0f;
	LineBatch->DrawLine(
		VisualStart,
		End,
		FLinearColor(1.0f, 0.88f, 0.52f, 0.85f),
		SDPG_World,
		1.15f,
		0.045f);
}

void UTreeTacticalComponent::SpawnCleanImpactFX(const FHitResult& Hit, bool bHitCombatant) const
{
	UWorld* World = GetWorld();
	if (!World || bHitCombatant)
	{
		return;
	}

	const FVector Loc = Hit.ImpactPoint + Hit.ImpactNormal * 0.8f;
	const FRotator NormalRot = Hit.ImpactNormal.Rotation();

	// Pick material-appropriate subtle Niagara puff + bullet hole decal
	UNiagaraSystem* ChosenFX = ImpactWallFX;
	UMaterialInterface* ChosenDecal = DecalHoleWall;

	if (Hit.PhysMaterial.IsValid())
	{
		switch (Hit.PhysMaterial->SurfaceType)
		{
		case SurfaceType3: // Metal
			ChosenFX = ImpactMetalFX ? ImpactMetalFX : ImpactWallFX;
			ChosenDecal = DecalHoleMetal ? DecalHoleMetal : DecalHoleWall;
			break;
		case SurfaceType4: // Wood
			ChosenFX = ImpactWoodFX ? ImpactWoodFX : ImpactWallFX;
			ChosenDecal = DecalHoleWood ? DecalHoleWood : DecalHoleWall;
			break;
		default:
			break;
		}
	}
	else if (Hit.GetActor() && Hit.GetActor()->GetName().ToLower().Contains(TEXT("glass")))
	{
		ChosenFX = ImpactGlassFX ? ImpactGlassFX : ImpactWallFX;
		ChosenDecal = DecalHoleGlass ? DecalHoleGlass : DecalHoleWall;
	}

	if (ChosenFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			ChosenFX,
			Loc,
			NormalRot,
			FVector(0.14f),
			true,
			true,
			ENCPoolMethod::None);
	}

	if (ChosenDecal)
	{
		const FRotator DecalRot = (-Hit.ImpactNormal).Rotation();
		UGameplayStatics::SpawnDecalAtLocation(
			World,
			ChosenDecal,
			FVector(2.0f, 1.4f, 1.4f),
			Hit.ImpactPoint,
			DecalRot,
			15.0f);
	}
}

void UTreeTacticalComponent::ExecuteShot()
{
	ACharacter* Char = OwnerChar.Get();
	UWorld* World = GetWorld();
	APlayerController* PC = CachedPC.Get();
	if (!Char || !World || !PC)
	{
		return;
	}

	TimeSinceLastShot = 0.0f;
	CurrentAmmo = FMath::Max(0, CurrentAmmo - 1);

	// 1. Get exact screen-center camera viewpoint
	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	// Apply tight stance/ADS spread cone
	const float HalfAngleRad = FMath::DegreesToRadians(CurrentSpreadDegrees * 0.5f);
	const FVector AimDir = (HalfAngleRad > 0.0001f)
		? FMath::VRandCone(CamRot.Vector(), HalfAngleRad)
		: CamRot.Vector();

	const FVector TraceEnd = CamLoc + AimDir * MaxTraceRange;

	FHitResult CamHit;
	const bool bCamHit = TraceBallisticRay(CamLoc, TraceEnd, CamHit);
	const FVector TargetPoint = bCamHit ? CamHit.ImpactPoint : TraceEnd;

	// 2. Determine muzzle origin & verify line-of-sight from barrel to target
	FVector MuzzleLoc = CamLoc + CamRot.Vector() * 45.0f;
	if (GunMesh.IsValid() && GunMesh->IsVisible())
	{
		if (GunMesh->DoesSocketExist(FName("Muzzle")))
		{
			MuzzleLoc = GunMesh->GetSocketLocation(FName("Muzzle"));
		}
		else
		{
			MuzzleLoc = GunMesh->GetComponentLocation();
		}
	}

	FHitResult FinalHit = CamHit;
	bool bHasHit = bCamHit;

	// Respect close cover (<100cm) right in front of the muzzle
	FHitResult MuzzleHit;
	const FVector MuzzleToTarget = (TargetPoint - MuzzleLoc);
	const float DistToTarget = MuzzleToTarget.Size();
	if (DistToTarget > 5.0f)
	{
		const FVector MuzzleDir = MuzzleToTarget / DistToTarget;
		const bool bMuzzleBlocked = TraceBallisticRay(MuzzleLoc, TargetPoint + MuzzleDir * 4.0f, MuzzleHit);
		if (bMuzzleBlocked && MuzzleHit.Distance < 100.0f && MuzzleHit.Distance + 25.0f < DistToTarget)
		{
			FinalHit = MuzzleHit;
			bHasHit = true;
		}
	}

	const FVector FinalImpact = bHasHit ? FinalHit.ImpactPoint : TargetPoint;

	// 3. Play sound & weapon fire montage
	if (FireSound)
	{
		UGameplayStatics::PlaySoundAtLocation(World, FireSound, MuzzleLoc, 1.0f, FMath::FRandRange(0.96f, 1.04f));
	}
	if (FireMontage && ArmsMesh.IsValid())
	{
		if (UAnimInstance* AnimInst = ArmsMesh->GetAnimInstance())
		{
			AnimInst->Montage_Play(FireMontage, 1.0f);
		}
	}

	// 4. Draw clean realistic ballistic tracer streak (no BP_Bullet PointLights!)
	DrawCleanTracer(MuzzleLoc, FinalImpact);

	// 5. Deliver accurate damage + guaranteed 1-hit headshot + crystal-clear hit/kill tracking
	if (bHasHit && FinalHit.GetActor())
	{
		AActor* HitActor = FinalHit.GetActor();
		const bool bIsCombatTarget = HitActor->IsA<APawn>() || (HitActor->FindFunction(FName("TakeDamage")) != nullptr);

		// Clean material-matched wall/metal/wood/glass impact puff + bullet hole decal
		SpawnCleanImpactFX(FinalHit, bIsCombatTarget);

		// Determine headshot: bone name OR physical surface "Head" (SurfaceType2) OR top 20% of character height
		const FString BoneLower = FinalHit.BoneName.ToString().ToLower();
		bool bHeadshot = BoneLower.Contains(TEXT("head")) || BoneLower.Contains(TEXT("neck"));
		if (!bHeadshot && FinalHit.PhysMaterial.IsValid() && FinalHit.PhysMaterial->SurfaceType == SurfaceType2)
		{
			bHeadshot = true;
		}
		if (!bHeadshot && bIsCombatTarget)
		{
			if (const ACharacter* HitChar = Cast<ACharacter>(HitActor))
			{
				const float HeadZ = HitChar->GetActorLocation().Z + HitChar->GetSimpleCollisionHalfHeight() * 0.58f;
				if (FinalHit.ImpactPoint.Z >= HeadZ)
				{
					bHeadshot = true;
				}
			}
		}

		// Headshots are ALWAYS a 1-hit kill no matter what gun!
		const float FinalDamage = bHeadshot ? HeadshotInstantKillDamage : BaseDamage;
		const bool bKilled = ApplyDamageToActor(HitActor, FinalHit, AimDir, FinalDamage, bHeadshot);

		if (bIsCombatTarget)
		{
			HitmarkerAlpha = 1.0f;
			bLastHitCritical = bHeadshot || bKilled;
			HitFeedbackAlpha = 1.0f;
			if (bHeadshot)
			{
				HitFeedbackText = TEXT("HEADSHOT");
			}
			else if (bKilled)
			{
				HitFeedbackText = TEXT("ELIMINATED");
			}
			else
			{
				HitFeedbackText = TEXT("HIT");
			}
			NotifyPlayerControllerHitmarker(bLastHitCritical);
		}
	}

	// 6. Controllable recoil kick (tighter when ADS / crouched / prone)
	float RecoilScale = bIsADS ? 0.55f : 1.0f;
	if (CurrentStance == ETreeStance::Crouching) RecoilScale *= 0.72f;
	else if (CurrentStance == ETreeStance::Prone) RecoilScale *= 0.45f;

	const float PitchKick = 0.28f * RecoilScale;
	const float YawKick = FMath::FRandRange(-0.10f, 0.10f) * RecoilScale;
	PC->AddPitchInput(-PitchKick);
	PC->AddYawInput(YawKick);
	RecoilPitchRecover = FMath::Min(RecoilPitchRecover + PitchKick * 0.65f, 1.6f);
	RecoilBloom = FMath::Min(RecoilBloom + (bIsADS ? 0.08f : 0.35f) * RecoilScale, 2.2f);
}

bool UTreeTacticalComponent::IsActorAlreadyDead(AActor* Actor) const
{
	if (!Actor) return false;
	if (UFunction* DeadFn = Actor->FindFunction(FName("CheckIfIsDead")))
	{
		if (DeadFn->ParmsSize > 0)
		{
			TArray<uint8> DeadParams;
			DeadParams.SetNumZeroed(DeadFn->ParmsSize);
			Actor->ProcessEvent(DeadFn, DeadParams.GetData());
			for (TFieldIterator<FBoolProperty> It(DeadFn); It; ++It)
			{
				if (It->GetPropertyValue_InContainer(DeadParams.GetData()))
				{
					return true;
				}
			}
		}
	}
	if (FBoolProperty* DeadProp = FindFProperty<FBoolProperty>(Actor->GetClass(), FName("IsDead?")))
	{
		if (DeadProp->GetPropertyValue_InContainer(Actor))
		{
			return true;
		}
	}
	return false;
}

bool UTreeTacticalComponent::ApplyDamageToActor(AActor* HitActor, const FHitResult& Hit, const FVector& ShotDir, float DamageAmount, bool bHeadshot)
{
	if (!HitActor)
	{
		return false;
	}

	const bool bWasDeadBefore = IsActorAlreadyDead(HitActor);
	ACharacter* Char = OwnerChar.Get();
	AController* InstigatorCtrl = Char ? Char->GetController() : nullptr;

	// If headshot, force bone name to "head" so AI Blueprints that branch on Bone == "head" also trigger instant death
	const FName EffectiveBone = bHeadshot ? FName(TEXT("head")) : Hit.BoneName;

	// 1. Call TreeWorld / AIvsAISystem MyInterface::TakeDamage(Damage, Bone) via reflection
	if (UFunction* TakeDmgFn = HitActor->FindFunction(FName("TakeDamage")))
	{
		TArray<uint8> Params;
		Params.SetNumZeroed(TakeDmgFn->ParmsSize);
		for (TFieldIterator<FProperty> It(TakeDmgFn); It; ++It)
		{
			FProperty* Prop = *It;
			if (!Prop || !(Prop->PropertyFlags & CPF_Parm) || (Prop->PropertyFlags & CPF_ReturnParm))
			{
				continue;
			}
			const FString PName = Prop->GetName().ToLower();
			if (PName.Contains(TEXT("damage")))
			{
				if (FDoubleProperty* DProp = CastField<FDoubleProperty>(Prop))
				{
					DProp->SetPropertyValue_InContainer(Params.GetData(), (double)DamageAmount);
				}
				else if (FFloatProperty* FProp = CastField<FFloatProperty>(Prop))
				{
					FProp->SetPropertyValue_InContainer(Params.GetData(), DamageAmount);
				}
			}
			else if (PName.Contains(TEXT("bone")))
			{
				if (FNameProperty* NProp = CastField<FNameProperty>(Prop))
				{
					NProp->SetPropertyValue_InContainer(Params.GetData(), EffectiveBone);
				}
			}
		}
		HitActor->ProcessEvent(TakeDmgFn, Params.GetData());
	}

	// 2. Also apply standard UE PointDamage for physics/destructibles/cars/glass
	UGameplayStatics::ApplyPointDamage(HitActor, DamageAmount, ShotDir, Hit, InstigatorCtrl, Char, nullptr);

	// 3. Check if target died and credit player via BP_TreeHero2::TW Credit
	const bool bIsDeadNow = IsActorAlreadyDead(HitActor);
	if (!bWasDeadBefore && bIsDeadNow)
	{
		if (Char)
		{
			if (UFunction* CreditFn = Char->FindFunction(FName("TW Credit")))
			{
				TArray<uint8> CreditParams;
				CreditParams.SetNumZeroed(CreditFn->ParmsSize);
				Char->ProcessEvent(CreditFn, CreditParams.GetData());
			}
		}
		return true;
	}
	return bHeadshot && bIsDeadNow;
}

void UTreeTacticalComponent::NotifyPlayerControllerHitmarker(bool bCritical)
{
	APlayerController* PC = CachedPC.Get();
	if (!PC)
	{
		return;
	}
	if (UFunction* FlashFn = PC->FindFunction(FName("FlashHitmarker")))
	{
		TArray<uint8> Params;
		Params.SetNumZeroed(FlashFn->ParmsSize);
		for (TFieldIterator<FBoolProperty> It(FlashFn); It; ++It)
		{
			It->SetPropertyValue_InContainer(Params.GetData(), bCritical);
		}
		PC->ProcessEvent(FlashFn, Params.GetData());
	}
}

void UTreeTacticalComponent::UpdateStanceAndMovement(float DeltaTime)
{
	ACharacter* Char = OwnerChar.Get();
	if (!Char)
	{
		return;
	}

	// If player starts sprinting while crouched/prone, smoothly stand up if clear
	if (IsOwnerSprinting() && CurrentStance != ETreeStance::Standing)
	{
		if (HasStandUpClearance(StandingHalfHeight))
		{
			CurrentStance = ETreeStance::Standing;
		}
	}

	float TargetHalf = StandingHalfHeight;
	float TargetCamZ = StandingCameraZ;
	float TargetSpeed = StandWalkSpeed;

	if (CurrentStance == ETreeStance::Crouching)
	{
		TargetHalf = CrouchHalfHeight;
		TargetCamZ = CrouchCameraZ;
		TargetSpeed = CrouchWalkSpeed;
	}
	else if (CurrentStance == ETreeStance::Prone)
	{
		TargetHalf = ProneHalfHeight;
		TargetCamZ = ProneCameraZ;
		TargetSpeed = ProneWalkSpeed;
	}

	if (bIsADS)
	{
		TargetSpeed *= 0.68f;
	}

	// Smooth capsule resize while keeping feet planted on ground
	const float PrevHalf = CurrentHalfHeight;
	CurrentHalfHeight = FMath::FInterpTo(CurrentHalfHeight, TargetHalf, DeltaTime, 10.0f);
	if (UCapsuleComponent* Cap = Char->GetCapsuleComponent())
	{
		if (!FMath::IsNearlyEqual(Cap->GetUnscaledCapsuleHalfHeight(), CurrentHalfHeight, 0.2f))
		{
			const float DeltaHalf = CurrentHalfHeight - PrevHalf;
			Cap->SetCapsuleHalfHeight(CurrentHalfHeight, true);
			if (FMath::Abs(DeltaHalf) > KINDA_SMALL_NUMBER)
			{
				Char->AddActorWorldOffset(FVector(0.0f, 0.0f, DeltaHalf), false);
			}
		}
	}

	// Keep 3rd-person body mesh aligned with capsule bottom (and pitch body flat when prone)
	if (BodyMesh.IsValid())
	{
		const float HalfDelta = StandingHalfHeight - CurrentHalfHeight;
		FVector BodyLoc = BaseBodyRelLoc;
		BodyLoc.Z += HalfDelta;
		FRotator BodyRot = BaseBodyRelRot;
		if (CurrentStance == ETreeStance::Prone)
		{
			BodyRot.Roll = FMath::FInterpTo(BodyMesh->GetRelativeRotation().Roll, -78.0f, DeltaTime, 8.0f);
			BodyLoc.Z -= 10.0f;
		}
		else
		{
			BodyRot.Roll = FMath::FInterpTo(BodyMesh->GetRelativeRotation().Roll, BaseBodyRelRot.Roll, DeltaTime, 10.0f);
		}
		BodyMesh->SetRelativeLocation(BodyLoc);
		BodyMesh->SetRelativeRotation(BodyRot);
	}

	// Apply movement speed when crouched/prone/ADS (don't clobber sprint when standing & not ADS)
	if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
	{
		if (CurrentStance != ETreeStance::Standing || bIsADS)
		{
			Move->MaxWalkSpeed = FMath::FInterpTo(Move->MaxWalkSpeed, TargetSpeed, DeltaTime, 10.0f);
		}
	}

	CurrentCameraZ = FMath::FInterpTo(CurrentCameraZ, TargetCamZ, DeltaTime, 10.0f);
}

void UTreeTacticalComponent::UpdateCameraADSAndLean(float DeltaTime)
{
	ACharacter* Char = OwnerChar.Get();
	APlayerController* PC = CachedPC.Get();
	if (!Char || !FPSCamera.IsValid())
	{
		return;
	}

	// Ensure FPS_Camera always follows full pitch/yaw control rotation so looking down keeps sights aligned
	FPSCamera->bUsePawnControlRotation = true;

	// Only modify FPSCamera FOV when ADS is active (preserve BP_TreeHero2's native Bodycam FOV when hipfiring!)
	const float TargetADS = (bIsADS && !bIsReloading) ? 1.0f : 0.0f;
	const float PrevADS = ADSAlpha;
	ADSAlpha = FMath::FInterpTo(ADSAlpha, TargetADS, DeltaTime, ADSInterpSpeed);
	if (ADSAlpha > 0.001f || PrevADS > 0.001f)
	{
		if (PrevADS <= 0.001f && TargetADS > 0.5f)
		{
			// Capture whatever Bodycam FOV BP_TreeHero2 is currently using
			HipFOV = FMath::Clamp(FPSCamera->FieldOfView, 75.0f, 115.0f);
		}
		const float DesiredFOV = FMath::Lerp(HipFOV, FMath::Max(52.0f, HipFOV * 0.62f), ADSAlpha);
		FPSCamera->SetFieldOfView(DesiredFOV);
	}

	// Lean direction (-1 left, +1 right, 0 neutral); disabled while sprinting
	float DesiredLean = 0.0f;
	if (!IsOwnerSprinting())
	{
		if (bLeanLeftHeld && !bLeanRightHeld) DesiredLean = -1.0f;
		else if (bLeanRightHeld && !bLeanLeftHeld) DesiredLean = 1.0f;
	}

	// Wall-clip check so leaning into cover stops cleanly
	float AllowedLeanScale = 1.0f;
	if (!FMath::IsNearlyZero(DesiredLean) && GetWorld())
	{
		const FVector EyeBase = Char->GetActorLocation() + FVector(0.0f, 0.0f, CurrentCameraZ);
		const FVector RightDir = Char->GetActorRightVector() * DesiredLean;
		FHitResult WallHit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TreeLeanCheck), false, Char);
		const bool bBlocked = GetWorld()->SweepSingleByChannel(
			WallHit,
			EyeBase,
			EyeBase + RightDir * (LeanOffsetDistance + 12.0f),
			FQuat::Identity,
			ECC_Visibility,
			FCollisionShape::MakeSphere(12.0f),
			Params);
		if (bBlocked)
		{
			AllowedLeanScale = FMath::Clamp((WallHit.Distance - 6.0f) / FMath::Max(1.0f, LeanOffsetDistance), 0.0f, 1.0f);
		}
	}

	CurrentLeanAlpha = FMath::FInterpTo(CurrentLeanAlpha, DesiredLean * AllowedLeanScale, DeltaTime, LeanInterpSpeed);

	// Only apply camera offset when crouched/prone OR leaning — when standing & neutral,
	// leave FPSCamera completely untouched so BP_TreeHero2's Bodycam gait/bob/sway works 100% natively!
	const float StanceDeltaZ = CurrentCameraZ - StandingCameraZ;
	if (FMath::Abs(StanceDeltaZ) > 0.2f || FMath::Abs(CurrentLeanAlpha) > 0.005f)
	{
		FVector CamRelLoc = FPSCamera->GetRelativeLocation();
		CamRelLoc.Z = StandingCameraZ + StanceDeltaZ - FMath::Abs(CurrentLeanAlpha) * 4.5f;
		CamRelLoc.Y = BaseFPSCameraRelLoc.Y + CurrentLeanAlpha * LeanOffsetDistance;
		FPSCamera->SetRelativeLocation(CamRelLoc);
	}

	// Also adjust 3rd-person SpringArm height & lean offset when in 3rd-person
	if (SpringArm.IsValid())
	{
		FVector ArmLoc = SpringArm->GetRelativeLocation();
		ArmLoc.Z = FMath::FInterpTo(ArmLoc.Z, CurrentCameraZ - 4.0f, DeltaTime, 10.0f);
		SpringArm->SetRelativeLocation(ArmLoc);
		FVector SockOff = SpringArm->SocketOffset;
		SockOff.Y = FMath::FInterpTo(SockOff.Y, CurrentLeanAlpha * LeanOffsetDistance * 1.15f, DeltaTime, LeanInterpSpeed);
		SpringArm->SocketOffset = SockOff;
	}

	// Apply smooth camera roll delta for lean (cleanly tracks delta so mouse look never drifts)
	if (PC)
	{
		const float TargetRoll = CurrentLeanAlpha * LeanRollDegrees;
		const float RollDelta = TargetRoll - LastAppliedRoll;
		if (!FMath::IsNearlyZero(RollDelta, 0.001f))
		{
			FRotator CtrlRot = PC->GetControlRotation();
			CtrlRot.Roll += RollDelta;
			PC->SetControlRotation(CtrlRot);
			LastAppliedRoll = TargetRoll;
		}
	}
}

void UTreeTacticalComponent::UpdateViewModelADS(float DeltaTime)
{
	if (!FPSCamera.IsValid() || !ArmsMesh.IsValid())
	{
		return;
	}

	// Reload dip visual feedback
	const float TargetReloadTilt = bIsReloading ? 1.0f : 0.0f;
	const float PrevReloadTilt = ReloadTiltAlpha;
	ReloadTiltAlpha = FMath::FInterpTo(ReloadTiltAlpha, TargetReloadTilt, DeltaTime, 9.0f);

	// Only touch SK_Arms during active ADS or reload — when neutral, leave BP_TreeHero2's native Bodycam pose 100% untouched!
	if (ADSAlpha <= 0.001f && ReloadTiltAlpha <= 0.001f && PrevReloadTilt <= 0.001f)
	{
		return;
	}

	const FVector ADSArmsOffset(0.0f, -4.5f, 2.2f);
	const FRotator ADSArmsRot(0.0f, 0.0f, -3.5f);
	const FVector ReloadOffset(-3.0f, 1.5f, -9.0f);
	const FRotator ReloadRot(-16.0f, 6.0f, -18.0f);

	const FVector TargetArmsLoc = BaseArmsRelLoc + ADSArmsOffset * ADSAlpha + ReloadOffset * ReloadTiltAlpha;
	const FRotator TargetArmsRot = BaseArmsRelRot + ADSArmsRot * ADSAlpha + ReloadRot * ReloadTiltAlpha;

	ArmsMesh->SetRelativeLocation(TargetArmsLoc);
	ArmsMesh->SetRelativeRotation(TargetArmsRot);
}

bool UTreeTacticalComponent::HasStandUpClearance(float TargetHalfHeight) const
{
	ACharacter* Char = OwnerChar.Get();
	UWorld* World = GetWorld();
	if (!Char || !World)
	{
		return true;
	}
	UCapsuleComponent* Cap = Char->GetCapsuleComponent();
	if (!Cap)
	{
		return true;
	}

	const float Radius = FMath::Max(10.0f, Cap->GetUnscaledCapsuleRadius() - 4.0f);
	const float ExtraHeight = (TargetHalfHeight - CurrentHalfHeight) * 2.0f;
	if (ExtraHeight <= 1.0f)
	{
		return true;
	}

	const FVector Start = Char->GetActorLocation() + FVector(0.0f, 0.0f, CurrentHalfHeight - Radius);
	const FVector End = Start + FVector(0.0f, 0.0f, ExtraHeight + 6.0f);

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TreeStandCheck), false, Char);
	return !World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Params);
}

bool UTreeTacticalComponent::IsOwnerSprinting() const
{
	AActor* Owner = GetOwner();
	if (!Owner) return false;
	if (FBoolProperty* Prop = FindFProperty<FBoolProperty>(Owner->GetClass(), FName("TW_Sprinting")))
	{
		return Prop->GetPropertyValue_InContainer(Owner);
	}
	return false;
}

bool UTreeTacticalComponent::IsOwnerDead() const
{
	AActor* Owner = GetOwner();
	if (!Owner) return false;
	if (FBoolProperty* Prop = FindFProperty<FBoolProperty>(Owner->GetClass(), FName("TWDead")))
	{
		return Prop->GetPropertyValue_InContainer(Owner);
	}
	return false;
}

void UTreeTacticalComponent::CheckRespawnAmmoReset()
{
	const bool bDeadNow = IsOwnerDead();
	if (bWasDeadLastFrame && !bDeadNow)
	{
		RefillAllAmmo();
		CurrentStance = ETreeStance::Standing;
		bIsADS = false;
	}
	bWasDeadLastFrame = bDeadNow;
}
