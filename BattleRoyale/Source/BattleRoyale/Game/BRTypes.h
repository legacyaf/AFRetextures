#pragma once

#include "CoreMinimal.h"
#include "BRTypes.generated.h"

/** Bullet trace channel, declared in Config/DefaultEngine.ini as "Weapon". */
#define ECC_Weapon ECC_GameTraceChannel1

/** Engine content used for every visual in the prototype, so no project assets are needed. */
namespace BRAssets
{
	inline const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	inline const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	inline const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	/** BasicShapeMaterial exposes a "Color" vector parameter. */
	inline const TCHAR* BaseMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	inline const FName ColorParam = TEXT("Color");
}

UENUM(BlueprintType)
enum class EBRWeaponType : uint8
{
	None,
	Pistol,
	SMG,
	AssaultRifle,
	Shotgun,
	Sniper,
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EBRAmmoType : uint8
{
	Light,
	Heavy,
	Shells,
	Sniper,
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EBRPickupType : uint8
{
	Weapon,
	Ammo,
	Health,
	Armor
};

UENUM(BlueprintType)
enum class EBRMatchPhase : uint8
{
	/** Players run around on the ground, damage off, waiting for the countdown. */
	Warmup,
	/** Everyone has dropped in; last one standing wins. */
	InProgress,
	/** Winner decided; the map restarts after PostMatchDuration. */
	Ended
};

USTRUCT(BlueprintType)
struct BATTLEROYALE_API FBRWeaponStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	EBRAmmoType AmmoType = EBRAmmoType::Light;

	/** Damage per pellet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Damage = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float HeadshotMultiplier = 2.f;

	/** Seconds between shots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float FireInterval = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	bool bAutomatic = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 MagSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float ReloadTime = 2.f;

	/** Half-angle of the bullet cone in degrees when firing from the hip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float HipSpread = 2.f;

	/** Half-angle of the bullet cone in degrees when aiming down sights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float AdsSpread = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 Pellets = 1;

	/** Max trace distance (cm). Damage falls off to 60% over the second half. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Range = 10000.f;

	/** Upward kick per shot, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Recoil = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float AdsFov = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FLinearColor Color = FLinearColor::Gray;

	/** Scale of the cube used as the gun model (X = length). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FVector ModelScale = FVector(0.5f, 0.08f, 0.1f);
};

USTRUCT(BlueprintType)
struct BATTLEROYALE_API FBRZonePhase
{
	GENERATED_BODY()

	/** Seconds the circle waits before it starts closing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float WaitTime = 60.f;

	/** Seconds the circle takes to close to TargetRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float ShrinkTime = 45.f;

	/** Radius at the end of this phase, as a fraction of the map half-extent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float TargetRadiusFraction = 0.5f;

	/** Damage per second to anyone outside the circle during this phase. Ignores armor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float DamagePerSecond = 1.f;

	FBRZonePhase() {}
	FBRZonePhase(float InWait, float InShrink, float InRadiusFraction, float InDps)
		: WaitTime(InWait), ShrinkTime(InShrink), TargetRadiusFraction(InRadiusFraction), DamagePerSecond(InDps)
	{
	}
};

namespace BRGameData
{
	/** Stats for a weapon. EBRWeaponType::None returns an unusable entry. */
	BATTLEROYALE_API const FBRWeaponStats& GetWeaponStats(EBRWeaponType Type);

	BATTLEROYALE_API FString GetAmmoName(EBRAmmoType Type);

	/** How many rounds an ammo box of this type holds. */
	BATTLEROYALE_API int32 GetAmmoBoxSize(EBRAmmoType Type);

	/** Most reserve rounds a player can carry of this type. */
	BATTLEROYALE_API int32 GetMaxReserve(EBRAmmoType Type);

	BATTLEROYALE_API FLinearColor GetAmmoColor(EBRAmmoType Type);
}
