#include "TreeTacticalComponent.h"
#include "TreeTacticalHUDWidget.h"
#include "TreeTitleIntroSubsystem.h"
#include "TreeFragGrenade.h"
#include "TreeAirTrafficSubsystem.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InputComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "Widgets/SWeakWidget.h"

UTreeTacticalComponent::UTreeTacticalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UTreeTacticalComponent::InitWeaponSlots()
{
	if (WeaponSlots.Num() > 0) return;

	FTreeWeaponSlotState Carbine;
	Carbine.Name = TEXT("M4A1 CARBINE");
	Carbine.MagSize = 30; Carbine.CurAmmo = 30; Carbine.ResAmmo = 150; Carbine.MaxRes = 240;
	Carbine.FireRate = 0.125f; Carbine.ReloadTime = 1.85f; Carbine.BodyDmg = 35.0f; Carbine.bFullAuto = true;

	FTreeWeaponSlotState Dmr;
	Dmr.Name = TEXT("MK14 EBR DMR");
	Dmr.MagSize = 15; Dmr.CurAmmo = 15; Dmr.ResAmmo = 90; Dmr.MaxRes = 150;
	Dmr.FireRate = 0.25f; Dmr.ReloadTime = 2.0f; Dmr.BodyDmg = 55.0f; Dmr.bFullAuto = false;

	FTreeWeaponSlotState Smg;
	Smg.Name = TEXT("MP7 CQB SMG");
	Smg.MagSize = 40; Smg.CurAmmo = 40; Smg.ResAmmo = 200; Smg.MaxRes = 320;
	Smg.FireRate = 0.085f; Smg.ReloadTime = 1.35f; Smg.BodyDmg = 28.0f; Smg.bFullAuto = true;

	WeaponSlots.Add(Carbine);
	WeaponSlots.Add(Dmr);
	WeaponSlots.Add(Smg);
}

void UTreeTacticalComponent::BeginPlay()
{
	Super::BeginPlay();

	InitWeaponSlots();
	CurrentAmmo = MagazineSize;
	FragGrenades = MaxFragGrenades;
	OwnerChar = Cast<ACharacter>(GetOwner());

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
	if (bDrivingVehicle)
	{
		ExitVehicle();
	}
	if (VehicleCamera.IsValid())
	{
		VehicleCamera->Destroy();
		VehicleCamera.Reset();
	}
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
	if (!Char) return;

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
			if (Name.Contains(TEXT("SK_Arms"))) ArmsMesh = Skel;
			else if (Name.Contains(TEXT("SK_Gun"))) GunMesh = Skel;
			else if (Name.Contains(TEXT("TW_ViewModel"))) ViewModelMesh = Skel;
			else if (Name.Contains(TEXT("TW_Body"))) BodyMesh = Skel;
		}
	}

	// Attach a dynamic Bodycam Tactical Weapon Flashlight to FPS_Camera (toggled with L)
	if (!TacticalFlashlight && FPSCamera.IsValid())
	{
		TacticalFlashlight = NewObject<USpotLightComponent>(Char, TEXT("TreeBodycamFlashlight"));
		if (TacticalFlashlight)
		{
			TacticalFlashlight->RegisterComponent();
			TacticalFlashlight->AttachToComponent(FPSCamera.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			TacticalFlashlight->SetRelativeLocation(FVector(18.0f, 8.0f, -6.0f));
			TacticalFlashlight->SetIntensity(38000.0f);
			TacticalFlashlight->SetAttenuationRadius(3600.0f);
			TacticalFlashlight->SetInnerConeAngle(14.0f);
			TacticalFlashlight->SetOuterConeAngle(28.0f);
			TacticalFlashlight->SetLightColor(FLinearColor(0.95f, 0.97f, 1.0f));
			TacticalFlashlight->SetCastShadows(false); // Zero shadow perf hit
			TacticalFlashlight->SetVisibility(false);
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
	if (bInputsBound) return;

	ACharacter* Char = OwnerChar.Get();
	if (!Char) return;

	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	if (!PC || !PC->IsLocalController() || !PC->InputComponent) return;

	CachedPC = PC;
	UInputComponent* IC = PC->InputComponent;

	auto BindKey = [&](const FKey& Key, EInputEvent Event, auto Func, bool bConsume)
	{
		FInputKeyBinding& Binding = IC->BindKey(Key, Event, this, Func);
		Binding.bConsumeInput = bConsume;
	};

	// Firing & ADS
	BindKey(EKeys::LeftMouseButton, IE_Pressed, &UTreeTacticalComponent::StartFire, true);
	BindKey(EKeys::LeftMouseButton, IE_Released, &UTreeTacticalComponent::StopFire, true);
	BindKey(EKeys::Gamepad_RightTrigger, IE_Pressed, &UTreeTacticalComponent::StartFire, true);
	BindKey(EKeys::Gamepad_RightTrigger, IE_Released, &UTreeTacticalComponent::StopFire, true);

	BindKey(EKeys::RightMouseButton, IE_Pressed, &UTreeTacticalComponent::StartADS, true);
	BindKey(EKeys::RightMouseButton, IE_Released, &UTreeTacticalComponent::StopADS, true);
	BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, &UTreeTacticalComponent::StartADS, true);
	BindKey(EKeys::Gamepad_LeftTrigger, IE_Released, &UTreeTacticalComponent::StopADS, true);

	// Reload, Frag Grenade, Flashlight, Fire Mode, Weapon Slots
	BindKey(EKeys::R, IE_Pressed, &UTreeTacticalComponent::StartReload, true);
	BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, &UTreeTacticalComponent::StartReload, true);
	BindKey(EKeys::G, IE_Pressed, &UTreeTacticalComponent::ThrowFragGrenade, true);
	BindKey(EKeys::L, IE_Pressed, &UTreeTacticalComponent::ToggleFlashlight, true);
	BindKey(EKeys::MiddleMouseButton, IE_Pressed, &UTreeTacticalComponent::ToggleFireMode, true);
	BindKey(EKeys::K, IE_Pressed, &UTreeTacticalComponent::ToggleFireMode, true);
	BindKey(EKeys::One, IE_Pressed, &UTreeTacticalComponent::SelectSlot1, true);
	BindKey(EKeys::Two, IE_Pressed, &UTreeTacticalComponent::SelectSlot2, true);
	BindKey(EKeys::Three, IE_Pressed, &UTreeTacticalComponent::SelectSlot3, true);

	// Enter / Exit ANY Vehicle (F) & Vehicle Camera Toggle (V, non-consuming so on-foot V still works!)
	BindKey(EKeys::F, IE_Pressed, &UTreeTacticalComponent::ToggleEnterExitVehicle, true);
	BindKey(EKeys::V, IE_Pressed, &UTreeTacticalComponent::ToggleVehicleCameraView, false);

	// Stance & Lean
	BindKey(EKeys::C, IE_Pressed, &UTreeTacticalComponent::ToggleCrouch, true);
	BindKey(EKeys::LeftControl, IE_Pressed, &UTreeTacticalComponent::StartCrouchHold, true);
	BindKey(EKeys::LeftControl, IE_Released, &UTreeTacticalComponent::StopCrouchHold, true);
	BindKey(EKeys::Gamepad_FaceButton_Right, IE_Pressed, &UTreeTacticalComponent::ToggleCrouch, true);

	BindKey(EKeys::Z, IE_Pressed, &UTreeTacticalComponent::ToggleProne, true);
	BindKey(EKeys::X, IE_Pressed, &UTreeTacticalComponent::ToggleProne, true);

	BindKey(EKeys::Q, IE_Pressed, &UTreeTacticalComponent::OnLeanLeftPressed, true);
	BindKey(EKeys::Q, IE_Released, &UTreeTacticalComponent::OnLeanLeftReleased, true);
	BindKey(EKeys::E, IE_Pressed, &UTreeTacticalComponent::OnLeanRightPressed, true);
	BindKey(EKeys::E, IE_Released, &UTreeTacticalComponent::OnLeanRightReleased, true);
	BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, &UTreeTacticalComponent::OnLeanLeftPressed, true);
	BindKey(EKeys::Gamepad_LeftShoulder, IE_Released, &UTreeTacticalComponent::OnLeanLeftReleased, true);
	BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, &UTreeTacticalComponent::OnLeanRightPressed, true);
	BindKey(EKeys::Gamepad_RightShoulder, IE_Released, &UTreeTacticalComponent::OnLeanRightReleased, true);

	BindKey(EKeys::SpaceBar, IE_Pressed, &UTreeTacticalComponent::OnJumpPressed, false);

	bInputsBound = true;
}

void UTreeTacticalComponent::CreateTacticalHUD()
{
	if (HUDViewportContainer.IsValid()) return;
	ACharacter* Char = OwnerChar.Get();
	if (!Char) return;
	APlayerController* PC = Cast<APlayerController>(Char->GetController());
	if (!PC || !PC->IsLocalController()) return;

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

void UTreeTacticalComponent::PushKillfeedMessage(const FString& Message, bool bHighlight)
{
	FTreeKillfeedEntry Entry;
	Entry.Text = Message;
	Entry.bHighlight = bHighlight;
	Entry.TimeRemaining = 5.5f;
	Killfeed.Insert(Entry, 0);
	if (Killfeed.Num() > 4)
	{
		Killfeed.SetNum(4);
	}
}

void UTreeTacticalComponent::OnExplosionHitCombatant(AActor* HitActor)
{
	if (!HitActor) return;
	HitmarkerAlpha = 1.0f;
	if (IsActorAlreadyDead(HitActor))
	{
		bLastHitCritical = true;
		HitFeedbackAlpha = 1.0f;
		HitFeedbackText = TEXT("FRAG KILL");
		PushKillfeedMessage(TEXT("YOU  [M67 FRAG]  HOSTILE"), true);
		NotifyPlayerControllerHitmarker(true);
		if (ACharacter* Char = OwnerChar.Get())
		{
			if (UFunction* CreditFn = Char->FindFunction(FName("TW Credit")))
			{
				if (CreditFn->ParmsSize == 0)
				{
					Char->ProcessEvent(CreditFn, nullptr);
				}
				else
				{
					void* Buf = FMemory::Malloc(CreditFn->ParmsSize, FMath::Max<uint32>(16, CreditFn->GetMinAlignment()));
					FMemory::Memzero(Buf, CreditFn->ParmsSize);
					for (TFieldIterator<FProperty> It(CreditFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
					Char->ProcessEvent(CreditFn, Buf);
					for (TFieldIterator<FProperty> It(CreditFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
					FMemory::Free(Buf);
				}
			}
		}
	}
	else
	{
		NotifyPlayerControllerHitmarker(false);
	}
}

void UTreeTacticalComponent::AddCameraImpulse(float Strength)
{
	if (APlayerController* PC = CachedPC.Get())
	{
		PC->AddPitchInput(FMath::FRandRange(-Strength, Strength * 0.4f));
		PC->AddYawInput(FMath::FRandRange(-Strength * 0.7f, Strength * 0.7f));
	}
}

FString UTreeTacticalComponent::GetActiveWeaponName() const
{
	if (WeaponSlots.IsValidIndex(ActiveWeaponSlot))
	{
		return WeaponSlots[ActiveWeaponSlot].Name;
	}
	return TEXT("M4A1 CARBINE");
}

void UTreeTacticalComponent::SelectWeaponSlot(int32 SlotIndex)
{
	if (bDrivingVehicle || IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	InitWeaponSlots();
	if (!WeaponSlots.IsValidIndex(SlotIndex) || SlotIndex == ActiveWeaponSlot) return;

	// Save current slot ammo state
	if (WeaponSlots.IsValidIndex(ActiveWeaponSlot))
	{
		WeaponSlots[ActiveWeaponSlot].CurAmmo = CurrentAmmo;
		WeaponSlots[ActiveWeaponSlot].ResAmmo = ReserveAmmo;
	}

	ActiveWeaponSlot = SlotIndex;
	const FTreeWeaponSlotState& Slot = WeaponSlots[ActiveWeaponSlot];
	MagazineSize = Slot.MagSize;
	CurrentAmmo = Slot.CurAmmo;
	ReserveAmmo = Slot.ResAmmo;
	MaxReserveAmmo = Slot.MaxRes;
	FireInterval = Slot.FireRate;
	ReloadDuration = Slot.ReloadTime;
	BaseDamage = Slot.BodyDmg;
	bFullAutoMode = Slot.bFullAuto;
	CancelReload();
	PushKillfeedMessage(FString::Printf(TEXT("EQUIPPED %s"), *Slot.Name), false);
}

void UTreeTacticalComponent::ToggleFireMode()
{
	if (bDrivingVehicle || IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	bFullAutoMode = !bFullAutoMode;
	if (WeaponSlots.IsValidIndex(ActiveWeaponSlot))
	{
		WeaponSlots[ActiveWeaponSlot].bFullAuto = bFullAutoMode;
	}
}

void UTreeTacticalComponent::ToggleFlashlight()
{
	if (IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	bFlashlightOn = !bFlashlightOn;
	if (TacticalFlashlight)
	{
		TacticalFlashlight->SetVisibility(bFlashlightOn);
	}
}

void UTreeTacticalComponent::ThrowFragGrenade()
{
	if (bDrivingVehicle || IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	if (FragGrenades <= 0)
	{
		HitFeedbackText = TEXT("NO GRENADES");
		HitFeedbackAlpha = 0.85f;
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* PC = CachedPC.Get();
	ACharacter* Char = OwnerChar.Get();
	if (!World || !PC || !Char) return;

	FragGrenades--;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	const FVector SpawnLoc = CamLoc + CamRot.Vector() * 65.0f + FVector(0.0f, 0.0f, -8.0f);
	const FVector ThrowVel = (CamRot.Vector() + FVector(0.0f, 0.0f, 0.24f)).GetSafeNormal() * 1450.0f + Char->GetVelocity() * 0.35f;

	FActorSpawnParameters Params;
	Params.Owner = Char;
	Params.Instigator = Char;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (ATreeFragGrenade* Grenade = World->SpawnActor<ATreeFragGrenade>(ATreeFragGrenade::StaticClass(), SpawnLoc, CamRot, Params))
	{
		Grenade->LaunchGrenade(ThrowVel, this);
		HitFeedbackText = TEXT("FRAG OUT!");
		HitFeedbackAlpha = 0.9f;
		bLastHitCritical = false;
	}
}

bool UTreeTacticalComponent::IsDrivableVehicleActor(AActor* Actor) const
{
	if (!Actor || Actor == OwnerChar.Get()) return false;
	const FString Cls = Actor->GetClass()->GetName().ToLower();
	const FString Name = Actor->GetName().ToLower();
	const FString Combined = Cls + TEXT(" ") + Name;

	if (Combined.Contains(TEXT("streettransport")) || Combined.Contains(TEXT("damagecar")))
	{
		return true;
	}
	if (Combined.Contains(TEXT("vehcar")) || Combined.Contains(TEXT("vehtruck")) || Combined.Contains(TEXT("vehvan")))
	{
		// Avoid broken/debris fragments
		if (!Combined.Contains(TEXT("chunk")) && !Combined.Contains(TEXT("bumper")) && !Combined.Contains(TEXT("glass")))
		{
			return true;
		}
	}
	return false;
}

void UTreeTacticalComponent::ToggleEnterExitVehicle()
{
	if (IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;

	if (bDrivingVehicle)
	{
		ExitVehicle();
	}
	else if (NearbyVehicle.IsValid())
	{
		EnterVehicle(NearbyVehicle.Get());
	}
}

void UTreeTacticalComponent::ToggleVehicleCameraView()
{
	if (bDrivingVehicle)
	{
		bVehicleCockpitCam = !bVehicleCockpitCam;
	}
}

void UTreeTacticalComponent::EnterVehicle(AActor* VehicleActor)
{
	ACharacter* Char = OwnerChar.Get();
	APlayerController* PC = CachedPC.Get();
	UWorld* World = GetWorld();
	if (!VehicleActor || !Char || !PC || !World) return;

	// Stop ADS / reload / firing cleanly
	StopFire();
	StopADS();
	CancelReload();

	// Make vehicle root movable so we can drive ANY city vehicle smoothly!
	if (USceneComponent* VRoot = VehicleActor->GetRootComponent())
	{
		VRoot->SetMobility(EComponentMobility::Movable);
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(VRoot))
		{
			Prim->SetSimulatePhysics(false);
		}
	}

	DrivenVehicle = VehicleActor;
	bDrivingVehicle = true;
	bVehicleCockpitCam = false;
	VehicleForwardSpeed = 0.0f;
	VehicleHullHP = VehicleMaxHullHP;

	// Hide player & disable player collision while seated
	Char->SetActorHiddenInGame(true);
	Char->SetActorEnableCollision(false);
	if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}

	// Spawn smooth vehicle camera
	if (!VehicleCamera.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		VehicleCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), VehicleActor->GetActorLocation() + FVector(0, 0, 220), VehicleActor->GetActorRotation(), Params);
		if (VehicleCamera.IsValid() && VehicleCamera->GetCameraComponent())
		{
			VehicleCamera->GetCameraComponent()->SetFieldOfView(86.0f);
			VehicleCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}
	if (VehicleCamera.IsValid())
	{
		PC->SetViewTargetWithBlend(VehicleCamera.Get(), 0.35f, VTBlend_Cubic);
	}

	// Trigger native motor start audio if it's a BP_StreetTransport
	if (UFunction* StartFn = VehicleActor->FindFunction(FName("TW Motor Start")))
	{
		if (StartFn->ParmsSize == 0)
		{
			VehicleActor->ProcessEvent(StartFn, nullptr);
		}
		else
		{
			void* Buf = FMemory::Malloc(StartFn->ParmsSize, FMath::Max<uint32>(16, StartFn->GetMinAlignment()));
			FMemory::Memzero(Buf, StartFn->ParmsSize);
			for (TFieldIterator<FProperty> It(StartFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
			VehicleActor->ProcessEvent(StartFn, Buf);
			for (TFieldIterator<FProperty> It(StartFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
			FMemory::Free(Buf);
		}
	}

	PushKillfeedMessage(TEXT("ENTERED VEHICLE  [WASD] DRIVE  [F] EXIT"), false);
}

void UTreeTacticalComponent::ExitVehicle()
{
	if (!bDrivingVehicle) return;

	ACharacter* Char = OwnerChar.Get();
	APlayerController* PC = CachedPC.Get();
	AActor* Veh = DrivenVehicle.Get();

	bDrivingVehicle = false;
	VehicleForwardSpeed = 0.0f;
	DrivenVehicle.Reset();

	if (Char)
	{
		if (Veh)
		{
			const FVector ExitLoc = Veh->GetActorLocation() - Veh->GetActorRightVector() * 220.0f + FVector(0.0f, 0.0f, 95.0f);
			Char->SetActorLocation(ExitLoc, false, nullptr, ETeleportType::TeleportPhysics);
		}
		Char->SetActorHiddenInGame(false);
		Char->SetActorEnableCollision(true);
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->SetMovementMode(MOVE_Walking);
		}
		if (PC)
		{
			PC->SetViewTargetWithBlend(Char, 0.3f, VTBlend_Cubic);
		}
	}
}

void UTreeTacticalComponent::UpdateVehicleDetectionAndDriving(float DeltaTime)
{
	UWorld* World = GetWorld();
	ACharacter* Char = OwnerChar.Get();
	APlayerController* PC = CachedPC.Get();
	if (!World || !Char || !PC) return;

	if (!bDrivingVehicle)
	{
		// Scan every 0.35s for nearest drivable vehicle within 440cm
		VehicleScanTimer -= DeltaTime;
		if (VehicleScanTimer <= 0.0f)
		{
			VehicleScanTimer = 0.35f;
			NearbyVehicle.Reset();
			float BestDistSq = FMath::Square(440.0f);
			const FVector PlayerLoc = Char->GetActorLocation();

			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Candidate = *It;
				if (!IsDrivableVehicleActor(Candidate)) continue;
				const float DistSq = FVector::DistSquared(PlayerLoc, Candidate->GetActorLocation());
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					NearbyVehicle = Candidate;
				}
			}
		}
		return;
	}

	// Currently driving!
	AActor* Veh = DrivenVehicle.Get();
	if (!Veh || IsOwnerDead())
	{
		ExitVehicle();
		return;
	}

	// Read WASD + Space directly from PlayerController
	float Throttle = 0.0f;
	if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up)) Throttle += 1.0f;
	if (PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down)) Throttle -= 1.0f;

	float Steer = 0.0f;
	if (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) Steer += 1.0f;
	if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left)) Steer -= 1.0f;

	const bool bHandbrake = PC->IsInputKeyDown(EKeys::SpaceBar);

	// Acceleration / braking / drag physics
	const float MaxFwdSpeed = 2200.0f;   // ~80 km/h
	const float MaxRevSpeed = -650.0f;
	if (bHandbrake)
	{
		VehicleForwardSpeed = FMath::FInterpTo(VehicleForwardSpeed, 0.0f, DeltaTime, 6.5f);
	}
	else if (!FMath::IsNearlyZero(Throttle))
	{
		const float Accel = (Throttle > 0.0f) ? 1150.0f : 950.0f;
		VehicleForwardSpeed = FMath::Clamp(VehicleForwardSpeed + Throttle * Accel * DeltaTime, MaxRevSpeed, MaxFwdSpeed);
	}
	else
	{
		VehicleForwardSpeed = FMath::FInterpTo(VehicleForwardSpeed, 0.0f, DeltaTime, 1.8f);
	}

	// Speed-sensitive steering
	FRotator VehRot = Veh->GetActorRotation();
	if (FMath::Abs(VehicleForwardSpeed) > 35.0f && !FMath::IsNearlyZero(Steer))
	{
		const float TurnDir = (VehicleForwardSpeed >= 0.0f) ? 1.0f : -1.0f;
		const float SpeedFactor = FMath::Clamp(FMath::Abs(VehicleForwardSpeed) / 500.0f, 0.25f, 1.0f);
		const float DriftBoost = bHandbrake ? 1.45f : 1.0f;
		VehRot.Yaw += Steer * TurnDir * 85.0f * SpeedFactor * DriftBoost * DeltaTime;
	}

	const FVector ForwardDir = FRotationMatrix(FRotator(0.0f, VehRot.Yaw, 0.0f)).GetScaledAxis(EAxis::X);
	const FVector CurLoc = Veh->GetActorLocation();
	FVector NextLoc = CurLoc + ForwardDir * VehicleForwardSpeed * DeltaTime;

	// Forward obstacle / ramming sweep (breach YardWalls, wreck DamageCars, roadkill AI, stop at solid buildings!)
	if (FMath::Abs(VehicleForwardSpeed) > 60.0f)
	{
		const FVector MoveDir = ForwardDir * FMath::Sign(VehicleForwardSpeed);
		FCollisionQueryParams SweepParams(SCENE_QUERY_STAT(TreeVehicleSweep), false, Veh);
		SweepParams.AddIgnoredActor(Char);

		FHitResult FrontHit;
		const bool bHitAhead = World->SweepSingleByChannel(
			FrontHit,
			CurLoc + FVector(0.0f, 0.0f, 80.0f),
			NextLoc + MoveDir * 140.0f + FVector(0.0f, 0.0f, 80.0f),
			FQuat::Identity,
			ECC_WorldStatic,
			FCollisionShape::MakeSphere(70.0f),
			SweepParams);

		if (bHitAhead && FrontHit.GetActor())
		{
			AActor* HitA = FrontHit.GetActor();
			const FString HitCls = HitA->GetClass()->GetName();
			if (HitCls.Contains(TEXT("YardWall")) && FMath::Abs(VehicleForwardSpeed) > 400.0f)
			{
				ATreeFragGrenade::TriggerTreeWorldDestructionOnActor(HitA, FrontHit.ImpactPoint, MoveDir, 200.0f, true, this);
				VehicleForwardSpeed *= 0.65f;
				AddCameraImpulse(2.2f);
			}
			else if (HitCls.Contains(TEXT("DamageCar")) || HitCls.Contains(TEXT("ExplosiveBarrel")))
			{
				ATreeFragGrenade::TriggerTreeWorldDestructionOnActor(HitA, FrontHit.ImpactPoint, MoveDir, FMath::Abs(VehicleForwardSpeed) * 0.12f, FMath::Abs(VehicleForwardSpeed) > 700.0f, this);
				VehicleForwardSpeed *= 0.45f;
				AddCameraImpulse(1.8f);
			}
			else if (HitA->IsA<APawn>() && FMath::Abs(VehicleForwardSpeed) > 300.0f)
			{
				// Roadkill enemy AI!
				FHitResult DummyHit = FrontHit;
				ApplyDamageToActor(HitA, DummyHit, MoveDir, 9999.0f, false);
				PushKillfeedMessage(TEXT("YOU  [ROADKILL]  HOSTILE"), true);
				HitmarkerAlpha = 1.0f;
				bLastHitCritical = true;
			}
			else if (FrontHit.Distance < 130.0f)
			{
				// Solid building wall — stop cleanly without clipping inside
				NextLoc = CurLoc;
				VehicleForwardSpeed = -VehicleForwardSpeed * 0.25f;
				AddCameraImpulse(1.2f);
			}
		}
	}

	// Ground-hugging height trace so the vehicle rides smoothly over curbs & streets
	FHitResult GroundHit;
	FCollisionQueryParams GParams(SCENE_QUERY_STAT(TreeVehicleGround), false, Veh);
	GParams.AddIgnoredActor(Char);
	if (World->LineTraceSingleByChannel(GroundHit, NextLoc + FVector(0, 0, 140.0f), NextLoc - FVector(0, 0, 260.0f), ECC_WorldStatic, GParams))
	{
		NextLoc.Z = FMath::FInterpTo(CurLoc.Z, GroundHit.ImpactPoint.Z + 4.0f, DeltaTime, 14.0f);
	}

	Veh->SetActorLocationAndRotation(NextLoc, VehRot, false, nullptr, ETeleportType::TeleportPhysics);
	Char->SetActorLocation(NextLoc + FVector(0, 0, 80.0f), false, nullptr, ETeleportType::TeleportPhysics);

	// Update smooth chase or Bodycam cockpit camera
	if (ACameraActor* Cam = VehicleCamera.Get())
	{
		FVector DesiredCamLoc;
		FRotator DesiredCamRot;
		if (bVehicleCockpitCam)
		{
			// Bodycam dash / hood perspective
			DesiredCamLoc = NextLoc + ForwardDir * 35.0f + FVector(0.0f, 0.0f, 145.0f);
			DesiredCamRot = VehRot;
		}
		else
		{
			// Battlefield 3rd-person chase camera
			DesiredCamLoc = NextLoc - ForwardDir * 520.0f + FVector(0.0f, 0.0f, 225.0f);
			DesiredCamRot = ((NextLoc + ForwardDir * 250.0f + FVector(0.0f, 0.0f, 95.0f)) - DesiredCamLoc).Rotation();
		}
		const FVector SmoothLoc = FMath::VInterpTo(Cam->GetActorLocation(), DesiredCamLoc, DeltaTime, 12.0f);
		const FRotator SmoothRot = FMath::RInterpTo(Cam->GetActorRotation(), DesiredCamRot, DeltaTime, 10.0f);
		Cam->SetActorLocationAndRotation(SmoothLoc, SmoothRot);
	}
}

void UTreeTacticalComponent::UpdatePlayerDamageFlash(float DeltaTime)
{
	DamageFlashAlpha = FMath::Max(0.0f, DamageFlashAlpha - DeltaTime * 2.2f);
	AActor* Owner = GetOwner();
	if (!Owner) return;

	float CurHP = LastKnownHealth;
	if (FDoubleProperty* DHP = FindFProperty<FDoubleProperty>(Owner->GetClass(), FName("Health")))
	{
		CurHP = (float)DHP->GetPropertyValue_InContainer(Owner);
	}
	else if (FFloatProperty* FHP = FindFProperty<FFloatProperty>(Owner->GetClass(), FName("Health")))
	{
		CurHP = FHP->GetPropertyValue_InContainer(Owner);
	}

	if (CurHP + 1.0f < LastKnownHealth)
	{
		DamageFlashAlpha = 0.85f;
		AddCameraImpulse(0.9f);
	}
	LastKnownHealth = CurHP;
}

void UTreeTacticalComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!OwnerChar.IsValid())
	{
		OwnerChar = Cast<ACharacter>(GetOwner());
		if (!OwnerChar.IsValid()) return;
	}

	if (!bCachedBaseTransforms) CacheOwnerComponents();
	if (!bInputsBound)
	{
		TryBindInputs();
		CreateTacticalHUD();
	}

	CheckRespawnAmmoReset();
	UpdatePlayerDamageFlash(DeltaTime);

	// Decay killfeed timers
	for (int32 i = Killfeed.Num() - 1; i >= 0; --i)
	{
		Killfeed[i].TimeRemaining -= DeltaTime;
		if (Killfeed[i].TimeRemaining <= 0.0f)
		{
			Killfeed.RemoveAt(i);
		}
	}

	TimeSinceLastShot += DeltaTime;
	HitmarkerAlpha = FMath::Max(0.0f, HitmarkerAlpha - DeltaTime * 4.5f);
	HitFeedbackAlpha = FMath::Max(0.0f, HitFeedbackAlpha - DeltaTime * 1.15f);
	RecoilBloom = FMath::FInterpTo(RecoilBloom, 0.0f, DeltaTime, 8.0f);
	if (StatusBannerTimer > 0.0f)
	{
		StatusBannerTimer -= DeltaTime;
		if (StatusBannerTimer <= 0.0f) StatusBanner.Empty();
	}

	// Vehicle detection & driving
	if (!UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld()))
	{
		UpdateVehicleDetectionAndDriving(DeltaTime);
	}
	if (bDrivingVehicle)
	{
		return;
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
		if (ReloadElapsed >= ReloadDuration) FinishReload();
	}

	// Dynamic spread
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
	CurrentSpreadDegrees = FMath::FInterpTo(CurrentSpreadDegrees, BaseSpread + MoveSpread + RecoilBloom, DeltaTime, 12.0f);

	// Fire loop (respects Auto vs Semi mode)
	if (bFireHeld && !bIsReloading && !IsOwnerDead())
	{
		if ((bFullAutoMode || !bSemiTriggerConsumed) && TimeSinceLastShot >= FireInterval)
		{
			if (CurrentAmmo > 0)
			{
				bSemiTriggerConsumed = true;
				ExecuteShot();
			}
			else if (ReserveAmmo > 0)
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

	UpdateStanceAndMovement(DeltaTime);
	UpdateCameraADSAndLean(DeltaTime);
	UpdateViewModelADS(DeltaTime);
}

void UTreeTacticalComponent::StartFire()
{
	if (bDrivingVehicle || IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	bFireHeld = true;
	bSemiTriggerConsumed = false;
	if (!bIsReloading && TimeSinceLastShot >= FireInterval)
	{
		if (CurrentAmmo > 0)
		{
			bSemiTriggerConsumed = true;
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
	bSemiTriggerConsumed = false;
}

void UTreeTacticalComponent::StartReload()
{
	if (bDrivingVehicle || bIsReloading || IsOwnerDead()) return;
	if (CurrentAmmo >= MagazineSize || ReserveAmmo <= 0) return;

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
	FragGrenades = MaxFragGrenades;
	bIsReloading = false;
	ReloadElapsed = 0.0f;
}

void UTreeTacticalComponent::StartADS()
{
	if (bDrivingVehicle || IsOwnerDead() || UTreeTitleIntroSubsystem::IsWorldInTitleMode(GetWorld())) return;
	bIsADS = true;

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
	if (bDrivingVehicle) return;
	SetStance(CurrentStance == ETreeStance::Crouching ? ETreeStance::Standing : ETreeStance::Crouching);
}

void UTreeTacticalComponent::StartCrouchHold()
{
	if (!bDrivingVehicle && CurrentStance == ETreeStance::Standing) SetStance(ETreeStance::Crouching);
}

void UTreeTacticalComponent::StopCrouchHold()
{
	if (!bDrivingVehicle && CurrentStance == ETreeStance::Crouching) SetStance(ETreeStance::Standing);
}

void UTreeTacticalComponent::ToggleProne()
{
	if (bDrivingVehicle) return;
	SetStance(CurrentStance == ETreeStance::Prone ? ETreeStance::Standing : ETreeStance::Prone);
}

void UTreeTacticalComponent::SetStance(ETreeStance NewStance)
{
	if (NewStance == CurrentStance) return;

	float TargetHalf = StandingHalfHeight;
	if (NewStance == ETreeStance::Crouching) TargetHalf = CrouchHalfHeight;
	else if (NewStance == ETreeStance::Prone) TargetHalf = ProneHalfHeight;

	if (TargetHalf > CurrentHalfHeight && !HasStandUpClearance(TargetHalf))
	{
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
	if (bDrivingVehicle) return;
	if (CurrentStance == ETreeStance::Prone) SetStance(ETreeStance::Crouching);
	else if (CurrentStance == ETreeStance::Crouching) SetStance(ETreeStance::Standing);
}

float UTreeTacticalComponent::GetReloadProgress() const
{
	if (!bIsReloading || ReloadDuration <= KINDA_SMALL_NUMBER) return 0.0f;
	return FMath::Clamp(ReloadElapsed / ReloadDuration, 0.0f, 1.0f);
}

bool UTreeTacticalComponent::TraceBallisticRay(const FVector& Start, const FVector& End, FHitResult& OutHit) const
{
	UWorld* World = GetWorld();
	ACharacter* Char = OwnerChar.Get();
	if (!World || !Char) return false;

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
		if (!HitActor || HitActor == Char) continue;
		if (HitComp && HitComp->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		if (HitActor->IsA<APawn>() && IsActorAlreadyDead(HitActor)) continue;
		OutHit = H;
		return true;
	}
	return false;
}

void UTreeTacticalComponent::DrawCleanTracer(const FVector& Start, const FVector& End) const
{
	UWorld* World = GetWorld();
	ULineBatchComponent* LineBatch = World ? World->GetLineBatcher(UWorld::ELineBatcherType::World) : nullptr;
	if (!LineBatch) return;

	const FVector Dir = (End - Start).GetSafeNormal();
	const FVector VisualStart = Start + Dir * 22.0f;
	LineBatch->DrawLine(VisualStart, End, FLinearColor(1.0f, 0.88f, 0.52f, 0.85f), SDPG_World, 1.15f, 0.045f);
}

void UTreeTacticalComponent::SpawnCleanImpactFX(const FHitResult& Hit, bool bHitCombatant) const
{
	UWorld* World = GetWorld();
	if (!World || bHitCombatant) return;

	const FVector Loc = Hit.ImpactPoint + Hit.ImpactNormal * 0.8f;
	const FRotator NormalRot = Hit.ImpactNormal.Rotation();

	UNiagaraSystem* ChosenFX = ImpactWallFX;
	UMaterialInterface* ChosenDecal = DecalHoleWall;

	if (Hit.PhysMaterial.IsValid())
	{
		switch (Hit.PhysMaterial->SurfaceType)
		{
		case SurfaceType3:
			ChosenFX = ImpactMetalFX ? ImpactMetalFX : ImpactWallFX;
			ChosenDecal = DecalHoleMetal ? DecalHoleMetal : DecalHoleWall;
			break;
		case SurfaceType4:
			ChosenFX = ImpactWoodFX ? ImpactWoodFX : ImpactWallFX;
			ChosenDecal = DecalHoleWood ? DecalHoleWood : DecalHoleWall;
			break;
		default: break;
		}
	}
	else if (Hit.GetActor() && Hit.GetActor()->GetName().ToLower().Contains(TEXT("glass")))
	{
		ChosenFX = ImpactGlassFX ? ImpactGlassFX : ImpactWallFX;
		ChosenDecal = DecalHoleGlass ? DecalHoleGlass : DecalHoleWall;
	}

	if (ChosenFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ChosenFX, Loc, NormalRot, FVector(0.14f), true, true, ENCPoolMethod::None);
	}
	if (ChosenDecal)
	{
		UGameplayStatics::SpawnDecalAtLocation(World, ChosenDecal, FVector(2.0f, 1.4f, 1.4f), Hit.ImpactPoint, (-Hit.ImpactNormal).Rotation(), 15.0f);
	}
}

void UTreeTacticalComponent::ExecuteShot()
{
	ACharacter* Char = OwnerChar.Get();
	UWorld* World = GetWorld();
	APlayerController* PC = CachedPC.Get();
	if (!Char || !World || !PC) return;

	TimeSinceLastShot = 0.0f;
	CurrentAmmo = FMath::Max(0, CurrentAmmo - 1);

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	const float HalfAngleRad = FMath::DegreesToRadians(CurrentSpreadDegrees * 0.5f);
	const FVector AimDir = (HalfAngleRad > 0.0001f) ? FMath::VRandCone(CamRot.Vector(), HalfAngleRad) : CamRot.Vector();
	const FVector TraceEnd = CamLoc + AimDir * MaxTraceRange;

	FHitResult CamHit;
	const bool bCamHit = TraceBallisticRay(CamLoc, TraceEnd, CamHit);
	const FVector TargetPoint = bCamHit ? CamHit.ImpactPoint : TraceEnd;

	FVector MuzzleLoc = CamLoc + CamRot.Vector() * 45.0f;
	if (GunMesh.IsValid() && GunMesh->IsVisible())
	{
		MuzzleLoc = GunMesh->DoesSocketExist(FName("Muzzle")) ? GunMesh->GetSocketLocation(FName("Muzzle")) : GunMesh->GetComponentLocation();
	}

	FHitResult FinalHit = CamHit;
	bool bHasHit = bCamHit;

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

	DrawCleanTracer(MuzzleLoc, FinalImpact);

	if (bHasHit && FinalHit.GetActor())
	{
		AActor* HitActor = FinalHit.GetActor();
		const bool bIsCombatTarget = HitActor->IsA<APawn>() || (HitActor->FindFunction(FName("TakeDamage")) != nullptr);

		SpawnCleanImpactFX(FinalHit, bIsCombatTarget);

		// Trigger Battlefield destruction on walls, cars, glass, barrels!
		ATreeFragGrenade::TriggerTreeWorldDestructionOnActor(HitActor, FinalHit.ImpactPoint, AimDir, BaseDamage, false, this);

		// Check if we hit a flying aircraft (Ka-52 / F-15E)!
		if (UTreeAirTrafficSubsystem* AirSub = World->GetSubsystem<UTreeAirTrafficSubsystem>())
		{
			bool bAirDestroyed = false;
			FString AirName;
			if (AirSub->DamageAircraft(HitActor, BaseDamage, bAirDestroyed, AirName))
			{
				HitmarkerAlpha = 1.0f;
				bLastHitCritical = bAirDestroyed;
				HitFeedbackAlpha = 1.0f;
				HitFeedbackText = bAirDestroyed ? TEXT("AIRCRAFT DOWN!") : TEXT("AIR HIT");
				if (bAirDestroyed)
				{
					PushKillfeedMessage(FString::Printf(TEXT("YOU  [SHOT DOWN]  %s"), *AirName), true);
				}
				NotifyPlayerControllerHitmarker(bAirDestroyed);
			}
		}

		// Headshot detection (guaranteed 1-hit kill no matter what gun!)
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
				if (FinalHit.ImpactPoint.Z >= HeadZ) bHeadshot = true;
			}
		}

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
				PushKillfeedMessage(TEXT("YOU  [HEADSHOT]  HOSTILE"), true);
			}
			else if (bKilled)
			{
				HitFeedbackText = TEXT("ELIMINATED");
				PushKillfeedMessage(FString::Printf(TEXT("YOU  [%s]  HOSTILE"), *GetActiveWeaponName()), false);
			}
			else
			{
				HitFeedbackText = TEXT("HIT");
			}
			NotifyPlayerControllerHitmarker(bLastHitCritical);
		}
	}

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
	if (!IsValid(Actor)) return false;
	if (UFunction* DeadFn = Actor->FindFunction(FName("CheckIfIsDead")))
	{
		if (DeadFn->ParmsSize > 0)
		{
			bool bDeadResult = false;
			void* Buf = FMemory::Malloc(DeadFn->ParmsSize, FMath::Max<uint32>(16, DeadFn->GetMinAlignment()));
			FMemory::Memzero(Buf, DeadFn->ParmsSize);
			for (TFieldIterator<FProperty> It(DeadFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
			Actor->ProcessEvent(DeadFn, Buf);
			for (TFieldIterator<FBoolProperty> It(DeadFn); It && (It->PropertyFlags & CPF_Parm); ++It)
			{
				if (It->GetPropertyValue_InContainer(Buf)) { bDeadResult = true; break; }
			}
			for (TFieldIterator<FProperty> It(DeadFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
			FMemory::Free(Buf);
			if (bDeadResult) return true;
		}
	}
	if (FBoolProperty* DeadProp = FindFProperty<FBoolProperty>(Actor->GetClass(), FName("IsDead?")))
	{
		if (DeadProp->GetPropertyValue_InContainer(Actor)) return true;
	}
	return false;
}

bool UTreeTacticalComponent::ApplyDamageToActor(AActor* HitActor, const FHitResult& Hit, const FVector& ShotDir, float DamageAmount, bool bHeadshot)
{
	if (!IsValid(HitActor)) return false;

	const bool bWasDeadBefore = IsActorAlreadyDead(HitActor);
	ACharacter* Char = OwnerChar.Get();
	AController* InstigatorCtrl = Char ? Char->GetController() : nullptr;
	const FName EffectiveBone = bHeadshot ? FName(TEXT("head")) : Hit.BoneName;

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
			for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
			for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It)
			{
				FProperty* Prop = *It;
				if (!Prop || (Prop->PropertyFlags & CPF_ReturnParm)) continue;
				const FString PName = Prop->GetName().ToLower();
				if (PName.Contains(TEXT("damage")))
				{
					if (FDoubleProperty* DProp = CastField<FDoubleProperty>(Prop))
						DProp->SetPropertyValue_InContainer(Buf, (double)DamageAmount);
					else if (FFloatProperty* FProp = CastField<FFloatProperty>(Prop))
						FProp->SetPropertyValue_InContainer(Buf, DamageAmount);
				}
				else if (PName.Contains(TEXT("bone")))
				{
					if (FNameProperty* NProp = CastField<FNameProperty>(Prop))
						NProp->SetPropertyValue_InContainer(Buf, EffectiveBone);
				}
			}
			HitActor->ProcessEvent(TakeDmgFn, Buf);
			for (TFieldIterator<FProperty> It(TakeDmgFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
			FMemory::Free(Buf);
		}
	}

	UGameplayStatics::ApplyPointDamage(HitActor, DamageAmount, ShotDir, Hit, InstigatorCtrl, Char, nullptr);

	const bool bIsDeadNow = IsActorAlreadyDead(HitActor);
	if (!bWasDeadBefore && bIsDeadNow)
	{
		if (IsValid(Char))
		{
			if (UFunction* CreditFn = Char->FindFunction(FName("TW Credit")))
			{
				if (CreditFn->ParmsSize == 0)
				{
					Char->ProcessEvent(CreditFn, nullptr);
				}
				else
				{
					void* Buf = FMemory::Malloc(CreditFn->ParmsSize, FMath::Max<uint32>(16, CreditFn->GetMinAlignment()));
					FMemory::Memzero(Buf, CreditFn->ParmsSize);
					for (TFieldIterator<FProperty> It(CreditFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
					Char->ProcessEvent(CreditFn, Buf);
					for (TFieldIterator<FProperty> It(CreditFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
					FMemory::Free(Buf);
				}
			}
		}
		return true;
	}
	return bHeadshot && bIsDeadNow;
}

void UTreeTacticalComponent::NotifyPlayerControllerHitmarker(bool bCritical)
{
	APlayerController* PC = CachedPC.Get();
	if (!IsValid(PC)) return;
	if (UFunction* FlashFn = PC->FindFunction(FName("FlashHitmarker")))
	{
		if (FlashFn->ParmsSize == 0)
		{
			PC->ProcessEvent(FlashFn, nullptr);
		}
		else
		{
			void* Buf = FMemory::Malloc(FlashFn->ParmsSize, FMath::Max<uint32>(16, FlashFn->GetMinAlignment()));
			FMemory::Memzero(Buf, FlashFn->ParmsSize);
			for (TFieldIterator<FProperty> It(FlashFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->InitializeValue_InContainer(Buf);
			for (TFieldIterator<FBoolProperty> It(FlashFn); It && (It->PropertyFlags & CPF_Parm); ++It)
			{
				It->SetPropertyValue_InContainer(Buf, bCritical);
			}
			PC->ProcessEvent(FlashFn, Buf);
			for (TFieldIterator<FProperty> It(FlashFn); It && (It->PropertyFlags & CPF_Parm); ++It) It->DestroyValue_InContainer(Buf);
			FMemory::Free(Buf);
		}
	}
}

void UTreeTacticalComponent::UpdateStanceAndMovement(float DeltaTime)
{
	ACharacter* Char = OwnerChar.Get();
	if (!Char) return;

	if (IsOwnerSprinting() && CurrentStance != ETreeStance::Standing)
	{
		if (HasStandUpClearance(StandingHalfHeight)) CurrentStance = ETreeStance::Standing;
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

	if (bIsADS) TargetSpeed *= 0.68f;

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
	if (!Char || !FPSCamera.IsValid()) return;

	FPSCamera->bUsePawnControlRotation = true;

	const float TargetADS = (bIsADS && !bIsReloading) ? 1.0f : 0.0f;
	const float PrevADS = ADSAlpha;
	ADSAlpha = FMath::FInterpTo(ADSAlpha, TargetADS, DeltaTime, ADSInterpSpeed);
	if (ADSAlpha > 0.001f || PrevADS > 0.001f)
	{
		if (PrevADS <= 0.001f && TargetADS > 0.5f)
		{
			HipFOV = FMath::Clamp(FPSCamera->FieldOfView, 75.0f, 115.0f);
		}
		const float DesiredFOV = FMath::Lerp(HipFOV, FMath::Max(54.0f, HipFOV * 0.68f), ADSAlpha);
		FPSCamera->SetFieldOfView(DesiredFOV);
		if (PC && PC->PlayerCameraManager)
		{
			if (ADSAlpha > 0.01f)
			{
				PC->PlayerCameraManager->SetFOV(DesiredFOV);
			}
			else if (PrevADS > 0.01f)
			{
				PC->PlayerCameraManager->UnlockFOV();
			}
		}
	}

	float DesiredLean = 0.0f;
	if (!IsOwnerSprinting())
	{
		if (bLeanLeftHeld && !bLeanRightHeld) DesiredLean = -1.0f;
		else if (bLeanRightHeld && !bLeanLeftHeld) DesiredLean = 1.0f;
	}

	float AllowedLeanScale = 1.0f;
	if (!FMath::IsNearlyZero(DesiredLean) && GetWorld())
	{
		const FVector EyeBase = Char->GetActorLocation() + FVector(0.0f, 0.0f, CurrentCameraZ);
		const FVector RightDir = Char->GetActorRightVector() * DesiredLean;
		FHitResult WallHit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TreeLeanCheck), false, Char);
		const bool bBlocked = GetWorld()->SweepSingleByChannel(
			WallHit, EyeBase, EyeBase + RightDir * (LeanOffsetDistance + 12.0f),
			FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.0f), Params);
		if (bBlocked)
		{
			AllowedLeanScale = FMath::Clamp((WallHit.Distance - 6.0f) / FMath::Max(1.0f, LeanOffsetDistance), 0.0f, 1.0f);
		}
	}

	CurrentLeanAlpha = FMath::FInterpTo(CurrentLeanAlpha, DesiredLean * AllowedLeanScale, DeltaTime, LeanInterpSpeed);

	const float StanceDeltaZ = CurrentCameraZ - StandingCameraZ;
	if (FMath::Abs(StanceDeltaZ) > 0.2f || FMath::Abs(CurrentLeanAlpha) > 0.005f)
	{
		FVector CamRelLoc = FPSCamera->GetRelativeLocation();
		CamRelLoc.Z = StandingCameraZ + StanceDeltaZ - FMath::Abs(CurrentLeanAlpha) * 4.5f;
		CamRelLoc.Y = BaseFPSCameraRelLoc.Y + CurrentLeanAlpha * LeanOffsetDistance;
		FPSCamera->SetRelativeLocation(CamRelLoc);
	}

	if (SpringArm.IsValid())
	{
		FVector ArmLoc = SpringArm->GetRelativeLocation();
		ArmLoc.Z = FMath::FInterpTo(ArmLoc.Z, CurrentCameraZ - 4.0f, DeltaTime, 10.0f);
		SpringArm->SetRelativeLocation(ArmLoc);
		FVector SockOff = SpringArm->SocketOffset;
		SockOff.Y = FMath::FInterpTo(SockOff.Y, CurrentLeanAlpha * LeanOffsetDistance * 1.15f, DeltaTime, LeanInterpSpeed);
		SpringArm->SocketOffset = SockOff;
	}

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
	if (!FPSCamera.IsValid() || !ArmsMesh.IsValid()) return;

	const float TargetReloadTilt = bIsReloading ? 1.0f : 0.0f;
	const float PrevReloadTilt = ReloadTiltAlpha;
	ReloadTiltAlpha = FMath::FInterpTo(ReloadTiltAlpha, TargetReloadTilt, DeltaTime, 9.0f);

	if (ADSAlpha <= 0.001f && ReloadTiltAlpha <= 0.001f && PrevReloadTilt <= 0.001f)
	{
		return;
	}

	// Push arms slightly FORWARD (+X) so the camo shoulder moves AWAY from the lens (zero clipping)
	// while gently raising the sights into the zoomed FOV eye-line.
	const FVector ADSArmsOffset(4.0f, -0.5f, 2.8f);
	const FRotator ADSArmsRot(0.0f, 0.0f, 0.0f);
	const FVector ReloadOffset(-3.0f, 1.5f, -9.0f);
	const FRotator ReloadRot(-16.0f, 6.0f, -18.0f);

	ArmsMesh->SetRelativeLocation(BaseArmsRelLoc + ADSArmsOffset * ADSAlpha + ReloadOffset * ReloadTiltAlpha);
	ArmsMesh->SetRelativeRotation(BaseArmsRelRot + ADSArmsRot * ADSAlpha + ReloadRot * ReloadTiltAlpha);
}

bool UTreeTacticalComponent::HasStandUpClearance(float TargetHalfHeight) const
{
	ACharacter* Char = OwnerChar.Get();
	UWorld* World = GetWorld();
	if (!Char || !World) return true;
	UCapsuleComponent* Cap = Char->GetCapsuleComponent();
	if (!Cap) return true;

	const float Radius = FMath::Max(10.0f, Cap->GetUnscaledCapsuleRadius() - 4.0f);
	const float ExtraHeight = (TargetHalfHeight - CurrentHalfHeight) * 2.0f;
	if (ExtraHeight <= 1.0f) return true;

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
