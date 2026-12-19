#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TreeTacticalComponent.generated.h"

class ACharacter;
class APlayerController;
class UCameraComponent;
class USkeletalMeshComponent;
class USpringArmComponent;
class USoundBase;
class UAnimMontage;
class UNiagaraSystem;
class UMaterialInterface;
class STreeTacticalHUDWidget;
class SWidget;

UENUM(BlueprintType)
enum class ETreeStance : uint8
{
	Standing UMETA(DisplayName = "Standing"),
	Crouching UMETA(DisplayName = "Crouching"),
	Prone UMETA(DisplayName = "Prone")
};

/**
 * Tactical FPS combat, ammo/reload, true ADS iron-sight alignment,
 * accurate camera-to-muzzle ballistics, crouch/prone/lean, and tactical HUD.
 */
UCLASS(ClassGroup = (TreeCombat), meta = (BlueprintSpawnableComponent))
class TREECOMBAT_API UTreeTacticalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTreeTacticalComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Weapon & Ammo Settings ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	int32 MagazineSize = 30;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TreeCombat|Weapon")
	int32 CurrentAmmo = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	int32 ReserveAmmo = 150;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	int32 MaxReserveAmmo = 240;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	float FireInterval = 0.13f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	float ReloadDuration = 1.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	float BaseDamage = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	float HeadshotInstantKillDamage = 9999.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Weapon")
	float MaxTraceRange = 25000.0f;

	// --- ADS Settings ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|ADS")
	float HipFOV = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|ADS")
	float ADSFOV = 58.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|ADS")
	float ADSInterpSpeed = 14.0f;

	// --- Stance & Lean Settings ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float StandingHalfHeight = 88.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float CrouchHalfHeight = 52.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float ProneHalfHeight = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float StandingCameraZ = 64.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float CrouchCameraZ = 28.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float ProneCameraZ = -2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float StandWalkSpeed = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float CrouchWalkSpeed = 280.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float ProneWalkSpeed = 135.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float LeanOffsetDistance = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float LeanRollDegrees = 11.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TreeCombat|Movement")
	float LeanInterpSpeed = 11.0f;

	// --- Public Blueprint API ---
	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void StartFire();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void StopFire();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void StartReload();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void CancelReload();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void AddReserveAmmo(int32 Amount);

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void RefillAllAmmo();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void StartADS();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void StopADS();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void ToggleCrouch();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void ToggleProne();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat")
	void SetStance(ETreeStance NewStance);

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	ETreeStance GetCurrentStance() const { return CurrentStance; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	bool IsReloading() const { return bIsReloading; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	bool IsAimingDownSights() const { return bIsADS; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetReloadProgress() const;

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetADSAlpha() const { return ADSAlpha; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetCurrentSpreadDegrees() const { return CurrentSpreadDegrees; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetLeanAlpha() const { return CurrentLeanAlpha; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetHitmarkerAlpha() const { return HitmarkerAlpha; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	bool IsLastHitHeadshotOrKill() const { return bLastHitCritical; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	FString GetStatusBanner() const { return StatusBanner; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	FString GetHitFeedbackText() const { return HitFeedbackText; }

	UFUNCTION(BlueprintPure, Category = "TreeCombat")
	float GetHitFeedbackAlpha() const { return HitFeedbackAlpha; }

private:
	void CacheOwnerComponents();
	void TryBindInputs();
	void CreateTacticalHUD();
	void RemoveTacticalHUD();
	bool TraceBallisticRay(const FVector& Start, const FVector& End, FHitResult& OutHit) const;
	void SpawnCleanImpactFX(const FHitResult& Hit, bool bHitCombatant) const;
	void DrawCleanTracer(const FVector& Start, const FVector& End) const;

	void StartCrouchHold();
	void StopCrouchHold();
	void OnLeanLeftPressed();
	void OnLeanLeftReleased();
	void OnLeanRightPressed();
	void OnLeanRightReleased();
	void OnJumpPressed();

	void ExecuteShot();
	void FinishReload();
	void UpdateStanceAndMovement(float DeltaTime);
	void UpdateCameraADSAndLean(float DeltaTime);
	void UpdateViewModelADS(float DeltaTime);
	bool ApplyDamageToActor(AActor* HitActor, const FHitResult& Hit, const FVector& ShotDir, float DamageAmount, bool bHeadshot);
	void NotifyPlayerControllerHitmarker(bool bCritical);
	void CheckRespawnAmmoReset();
	bool HasStandUpClearance(float TargetHalfHeight) const;
	bool IsOwnerSprinting() const;
	bool IsOwnerDead() const;
	bool IsActorAlreadyDead(AActor* Actor) const;

	TWeakObjectPtr<ACharacter> OwnerChar;
	TWeakObjectPtr<APlayerController> CachedPC;
	TWeakObjectPtr<UCameraComponent> FPSCamera;
	TWeakObjectPtr<UCameraComponent> TPCamera;
	TWeakObjectPtr<USpringArmComponent> SpringArm;
	TWeakObjectPtr<USkeletalMeshComponent> ArmsMesh;
	TWeakObjectPtr<USkeletalMeshComponent> GunMesh;
	TWeakObjectPtr<USkeletalMeshComponent> ViewModelMesh;
	TWeakObjectPtr<USkeletalMeshComponent> BodyMesh;

	UPROPERTY()
	TObjectPtr<USoundBase> FireSound;

	UPROPERTY()
	TObjectPtr<UAnimMontage> FireMontage;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> ImpactWallFX;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> ImpactMetalFX;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> ImpactWoodFX;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> ImpactGlassFX;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DecalHoleWall;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DecalHoleMetal;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DecalHoleWood;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DecalHoleGlass;

	// Cached base transforms
	bool bCachedBaseTransforms = false;
	FVector BaseFPSCameraRelLoc = FVector(0.5f, 1.8f, 64.2f);
	FVector BaseArmsRelLoc = FVector(3.3f, -5.0f, -161.3f);
	FRotator BaseArmsRelRot = FRotator(1.9f, -19.9f, 5.3f);
	FVector BaseGunRelLoc = FVector(4.8f, 3.5f, 84.0f);
	FRotator BaseGunRelRot = FRotator(0.0f, 10.0f, 0.0f);
	FVector BaseBodyRelLoc = FVector(0.0f, 0.0f, -95.0f);
	FRotator BaseBodyRelRot = FRotator(0.0f, -90.0f, 0.0f);
	bool bArmsAttachedToFPSCam = false;
	bool bGunAttachedToArms = false;
	bool bGunAttachedToFPSCam = false;
	bool bComputedADSCalibration = false;
	FVector CalibratedADSArmsOffset = FVector::ZeroVector;

	// Input state
	bool bInputsBound = false;
	bool bFireHeld = false;
	bool bIsADS = false;
	bool bWasThirdPersonBeforeADS = false;
	bool bLeanLeftHeld = false;
	bool bLeanRightHeld = false;

	// Combat state
	bool bIsReloading = false;
	float ReloadElapsed = 0.0f;
	float TimeSinceLastShot = 10.0f;
	float CurrentSpreadDegrees = 1.4f;
	float RecoilBloom = 0.0f;
	float RecoilPitchRecover = 0.0f;
	float HitmarkerAlpha = 0.0f;
	bool bLastHitCritical = false;
	FString HitFeedbackText;
	float HitFeedbackAlpha = 0.0f;
	bool bWasDeadLastFrame = false;
	FString StatusBanner;
	float StatusBannerTimer = 0.0f;

	// Stance & camera interpolation
	ETreeStance CurrentStance = ETreeStance::Standing;
	float CurrentHalfHeight = 88.0f;
	float CurrentCameraZ = 64.2f;
	float ADSAlpha = 0.0f;
	float CurrentLeanAlpha = 0.0f;
	float ReloadTiltAlpha = 0.0f;
	float LastAppliedRoll = 0.0f;

	// Slate HUD
	TSharedPtr<STreeTacticalHUDWidget> HUDWidget;
	TSharedPtr<SWidget> HUDViewportContainer;
};
