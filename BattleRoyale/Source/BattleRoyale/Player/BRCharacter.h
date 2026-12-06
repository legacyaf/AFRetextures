#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/NetSerialization.h"
#include "Game/BRTypes.h"
#include "BRCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UBRHealthComponent;
class UBRWeaponComponent;
class UBRCharacterMovement;
class ABRPickup;
struct FInputActionValue;

/**
 * First-person player (and bot) body.
 *
 * The visible body is built from engine primitives: a cylinder torso and a sphere head under
 * VisualRoot, hidden from the owner. The owner sees only a view-model gun on the camera.
 * The capsule ignores the Weapon trace channel, so bullets hit the torso and head meshes,
 * which is how headshots are detected.
 */
UCLASS()
class BATTLEROYALE_API ABRCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABRCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnRep_PlayerState() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void FellOutOfWorld(const class UDamageType& DamageType) override;

	// --- Accessors -------------------------------------------------------------------------------

	UBRHealthComponent* GetHealthComponent() const { return Health; }
	UBRWeaponComponent* GetWeapons() const { return Weapons; }
	UBRCharacterMovement* GetBRMovement() const;
	UCameraComponent* GetCamera() const { return Camera; }
	const UPrimitiveComponent* GetHeadComponent() const { return HeadMesh.Get(); }

	bool IsDead() const { return bIsDead; }
	bool IsSkydiving() const { return bIsSkydiving; }

	/** World position bullets come from (the camera). */
	FVector GetAimOrigin() const;
	/** Direction the player/bot is aiming. */
	FRotator GetAimRotation() const;
	/** Where tracers start: the view-model muzzle for the local player, the world gun for everyone else. */
	FVector GetMuzzleLocation() const;

	/** Local player: the pickup the Interact key would take right now. */
	ABRPickup* GetFocusedPickup() const { return FocusedPickup.Get(); }

	// --- Server ----------------------------------------------------------------------------------

	void SetSkydiving(bool bNewSkydiving);
	bool TryPickup(ABRPickup* Pickup);
	void Die(AController* Killer, bool bHeadshot, const FString& WeaponLabel);

	// --- Cosmetic / local ------------------------------------------------------------------------

	void PlayMuzzleFlash();
	void ApplyRecoil(float PitchDegrees);

	UFUNCTION(Client, Unreliable)
	void ClientConfirmHit(bool bHeadshot, bool bKill);

	UFUNCTION(Client, Unreliable)
	void ClientNotifyDamaged(FVector_NetQuantize SourceLocation);

protected:
	// Input handlers
	void InputMove(const FInputActionValue& Value);
	void InputLook(const FInputActionValue& Value);
	void InputJumpStarted();
	void InputJumpCompleted();
	void InputFireStarted();
	void InputFireCompleted();
	void InputAimStarted();
	void InputAimCompleted();
	void InputReload();
	void InputInteract();
	void InputSprintStarted();
	void InputSprintCompleted();
	void InputCrouch();
	void InputWeapon1();
	void InputWeapon2();
	void InputCycleWeapon(const FInputActionValue& Value);

	UFUNCTION(Server, Reliable)
	void ServerInteract(ABRPickup* Pickup);

	UFUNCTION()
	void OnRep_IsDead();

	UFUNCTION()
	void OnRep_IsSkydiving();

	void ApplySkydivingState();
	void UpdateWeaponVisuals();
	void UpdateFocusedPickup();
	void UpdateLocalView(float DeltaSeconds);
	void UpdateBodyPose();
	void ApplyPlayerColor();
	void DropInventory();

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ViewModel;

	/** Parent of the third-person body, placed at the capsule's feet. */
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WorldGun;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> MuzzleLight;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBRHealthComponent> Health;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBRWeaponComponent> Weapons;

	UPROPERTY(EditDefaultsOnly, Category = "BR|View")
	float DefaultFov = 90.f;

	UPROPERTY(ReplicatedUsing = OnRep_IsDead)
	bool bIsDead = false;

	UPROPERTY(ReplicatedUsing = OnRep_IsSkydiving)
	bool bIsSkydiving = false;

private:
	TWeakObjectPtr<ABRPickup> FocusedPickup;
	EBRWeaponType ShownWeapon = EBRWeaponType::Count;
	bool bColorApplied = false;
	bool bSprintHeld = false;
	bool bCrouchedVisual = false;
	float LastForwardInput = 0.f;
	float LastMoveInputTime = -1.f;
	float MuzzleFlashUntil = 0.f;
	float FocusUpdateTimer = 0.f;
	float BobPhase = 0.f;
};
