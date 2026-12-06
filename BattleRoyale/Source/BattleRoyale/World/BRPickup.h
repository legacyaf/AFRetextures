#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/BRTypes.h"
#include "BRPickup.generated.h"

class ABRCharacter;
class UStaticMeshComponent;
class UStaticMesh;

USTRUCT(BlueprintType)
struct FBRPickupData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	EBRPickupType Type = EBRPickupType::Ammo;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	EBRWeaponType Weapon = EBRWeaponType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	EBRAmmoType Ammo = EBRAmmoType::Light;

	/** Rounds in the magazine for weapons, rounds for ammo, points for health/armor. */
	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	int32 Amount = 0;

	static FBRPickupData MakeWeapon(EBRWeaponType InWeapon, int32 InAmmoInMag);
	static FBRPickupData MakeAmmo(EBRAmmoType InAmmo, int32 InAmount);
	static FBRPickupData MakeHealth(int32 InAmount);
	static FBRPickupData MakeArmor(int32 InAmount);
};

/** Floating, spinning item on the ground. Press Interact near it to take it. */
UCLASS()
class BATTLEROYALE_API ABRPickup : public AActor
{
	GENERATED_BODY()

public:
	ABRPickup();

	/** Server only. */
	static ABRPickup* SpawnPickup(UWorld* World, const FVector& Location, const FBRPickupData& Data);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Returns true if anything was taken. May destroy the pickup or turn it into the weapon that was swapped out. */
	bool GiveTo(ABRCharacter* Character);

	/** True if taking this would help the character (used by bots and to dim the prompt). */
	bool IsUsefulTo(const ABRCharacter* Character) const;

	const FBRPickupData& GetData() const { return Data; }
	FString GetDisplayText() const;
	FLinearColor GetDisplayColor() const;

protected:
	UFUNCTION()
	void OnRep_Data();

	void RefreshVisuals();

	UPROPERTY(ReplicatedUsing = OnRep_Data)
	FBRPickupData Data;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USceneComponent> Spinner;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> Base;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;

	float SpinPhase = 0.f;
};
