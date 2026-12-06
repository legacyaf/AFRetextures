#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Game/BRTypes.h"
#include "BRWeaponComponent.generated.h"

class ABRCharacter;

USTRUCT(BlueprintType)
struct FBRWeaponSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	EBRWeaponType Type = EBRWeaponType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	int32 AmmoInMag = 0;

	bool IsEmpty() const { return Type == EBRWeaponType::None; }
};

/**
 * Two weapon slots plus reserve ammo, and all hitscan firing.
 *
 * Firing model: the shooting machine (owning client, or the server for bots and the host) rolls spread,
 * plays tracers right away and sends the shot directions to the server. The server checks fire rate,
 * ammo and origin, then runs the traces and applies damage. Ammo is decremented on both sides so the
 * HUD responds instantly; the server corrects the client if it rejects a shot.
 */
UCLASS(ClassGroup = (BR), meta = (BlueprintSpawnableComponent))
class BATTLEROYALE_API UBRWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 2;

	UBRWeaponComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Called by the controlling side (player input or bot brain) -----------------------------

	void StartFire();
	void StopFire();
	void RequestReload();
	void SelectSlot(int32 SlotIndex);
	void CycleSlot();
	void SetAiming(bool bNewAiming);
	bool IsAiming() const { return bAiming; }
	bool WantsToFire() const { return bWantsToFire; }

	// --- Server inventory ------------------------------------------------------------------------

	/**
	 * Adds a weapon. Uses an empty slot if there is one, otherwise swaps out the active weapon,
	 * which is returned in OutReplaced so the caller can drop it. Picking up a weapon you already
	 * hold just adds a magazine's worth of reserve ammo.
	 */
	void GiveWeapon(EBRWeaponType Type, int32 AmmoInMag, FBRWeaponSlot& OutReplaced);

	/** Returns the number of rounds actually added (capped by GetMaxReserve). */
	int32 AddAmmo(EBRAmmoType Type, int32 Amount);

	void ClearInventory();

	// --- Queries ---------------------------------------------------------------------------------

	int32 GetActiveSlotIndex() const { return ActiveSlot; }
	const FBRWeaponSlot& GetSlot(int32 Index) const;
	EBRWeaponType GetActiveWeaponType() const;
	const FBRWeaponStats& GetActiveStats() const;
	int32 GetActiveAmmoInMag() const;
	int32 GetReserveAmmo(EBRAmmoType Type) const;
	bool IsReloading() const { return bReloading; }
	bool HasWeapon(EBRWeaponType Type) const;
	bool HasAnyWeapon() const;
	/** True if any held weapon has rounds in the mag or in reserve. */
	bool HasUsableWeapon() const;
	bool CanFire() const;
	/** Current cone half-angle in degrees, including movement and bloom. Used by the HUD crosshair. */
	float GetCurrentSpreadDegrees() const;

protected:
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize Origin, const TArray<FVector_NetQuantizeNormal>& Directions);

	UFUNCTION(Server, Reliable)
	void ServerReload();

	UFUNCTION(Server, Reliable)
	void ServerSelectSlot(int32 SlotIndex);

	/** Sent when the server rejects a predicted shot, so the client's magazine count is corrected. */
	UFUNCTION(Client, Reliable)
	void ClientSyncAmmo(int32 SlotIndex, int32 AmmoInMag);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShotFX(FVector_NetQuantize Origin, const TArray<FVector_NetQuantize>& ImpactPoints);

	void FireOnce();
	void ProcessShotsOnServer(const FVector& Origin, const TArray<FVector>& Directions, const FBRWeaponStats& Stats);
	void PlayShotFX(const TArray<FVector>& EndPoints) const;
	void BeginReloadOnServer();
	void FinishReload();
	void CancelReload();
	ABRCharacter* GetCharacter() const;
	bool IsLocallyControlled() const;

	UPROPERTY(Replicated)
	TArray<FBRWeaponSlot> Slots;

	UPROPERTY(Replicated)
	int32 ActiveSlot = 0;

	UPROPERTY(Replicated)
	TArray<int32> ReserveAmmo;

	UPROPERTY(Replicated)
	bool bReloading = false;

private:
	bool bWantsToFire = false;
	bool bPendingSemiShot = false;
	bool bAiming = false;
	float PendingSemiShotTime = 0.f;
	/** When this client last asked to reload, so held triggers don't send one RPC per frame. */
	float LastReloadRequestTime = -100.f;
	float NextFireTime = 0.f;
	/** Server-side rate limiter. Allows a couple of shots to arrive bunched in one packet. */
	float ServerNextFireTime = -100.f;
	float SpreadBloom = 0.f;
	FTimerHandle ReloadTimerHandle;
};
