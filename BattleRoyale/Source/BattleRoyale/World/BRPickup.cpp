#include "World/BRPickup.h"
#include "Player/BRCharacter.h"
#include "Player/BRHealthComponent.h"
#include "Weapons/BRWeaponComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

FBRPickupData FBRPickupData::MakeWeapon(EBRWeaponType InWeapon, int32 InAmmoInMag)
{
	FBRPickupData D;
	D.Type = EBRPickupType::Weapon;
	D.Weapon = InWeapon;
	D.Ammo = BRGameData::GetWeaponStats(InWeapon).AmmoType;
	D.Amount = InAmmoInMag;
	return D;
}

FBRPickupData FBRPickupData::MakeAmmo(EBRAmmoType InAmmo, int32 InAmount)
{
	FBRPickupData D;
	D.Type = EBRPickupType::Ammo;
	D.Ammo = InAmmo;
	D.Amount = InAmount;
	return D;
}

FBRPickupData FBRPickupData::MakeHealth(int32 InAmount)
{
	FBRPickupData D;
	D.Type = EBRPickupType::Health;
	D.Amount = InAmount;
	return D;
}

FBRPickupData FBRPickupData::MakeArmor(int32 InAmount)
{
	FBRPickupData D;
	D.Type = EBRPickupType::Armor;
	D.Amount = InAmount;
	return D;
}

ABRPickup::ABRPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(false);
	SetCanBeDamaged(false);
	NetCullDistanceSquared = FMath::Square(30000.f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(BRAssets::CubePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(BRAssets::SpherePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(BRAssets::CylinderPath);
	CubeMesh = CubeFinder.Object;
	SphereMesh = SphereFinder.Object;
	CylinderMesh = CylinderFinder.Object;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Spinner = CreateDefaultSubobject<USceneComponent>(TEXT("Spinner"));
	Spinner->SetupAttachment(Root);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Spinner);
	Mesh->SetStaticMesh(CubeMesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Flat disc under the item so loot is easy to spot.
	Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Base"));
	Base->SetupAttachment(Root);
	Base->SetStaticMesh(CylinderMesh);
	Base->SetRelativeLocation(FVector(0.f, 0.f, -38.f));
	Base->SetRelativeScale3D(FVector(0.7f, 0.7f, 0.02f));
	Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Base->SetCastShadow(false);
}

ABRPickup* ABRPickup::SpawnPickup(UWorld* World, const FVector& Location, const FBRPickupData& InData)
{
	if (!World)
	{
		return nullptr;
	}

	const FTransform Transform(Location);
	ABRPickup* Pickup = World->SpawnActorDeferred<ABRPickup>(ABRPickup::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Pickup)
	{
		Pickup->Data = InData;
		Pickup->FinishSpawning(Transform);
	}
	return Pickup;
}

void ABRPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRPickup, Data);
}

void ABRPickup::BeginPlay()
{
	Super::BeginPlay();
	SpinPhase = FMath::FRandRange(0.f, 6.28f);
	RefreshVisuals();
}

void ABRPickup::OnRep_Data()
{
	RefreshVisuals();
}

void ABRPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	SpinPhase += DeltaSeconds;
	Spinner->SetRelativeRotation(FRotator(0.f, SpinPhase * 90.f, 0.f));
	Spinner->SetRelativeLocation(FVector(0.f, 0.f, FMath::Sin(SpinPhase * 2.f) * 6.f));
}

void ABRPickup::RefreshVisuals()
{
	FVector Scale(0.3f);
	UStaticMesh* Shape = CubeMesh;

	switch (Data.Type)
	{
	case EBRPickupType::Weapon:
		Shape = CubeMesh;
		Scale = BRGameData::GetWeaponStats(Data.Weapon).ModelScale * 1.6f;
		break;
	case EBRPickupType::Ammo:
		Shape = CubeMesh;
		Scale = FVector(0.3f, 0.2f, 0.18f);
		break;
	case EBRPickupType::Health:
		Shape = SphereMesh;
		Scale = FVector(0.32f);
		break;
	case EBRPickupType::Armor:
		Shape = CylinderMesh;
		Scale = FVector(0.35f, 0.35f, 0.4f);
		break;
	}

	Mesh->SetStaticMesh(Shape);
	Mesh->SetRelativeScale3D(Scale);

	const FLinearColor Color = GetDisplayColor();
	if (UMaterialInstanceDynamic* MeshMat = Mesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		MeshMat->SetVectorParameterValue(BRAssets::ColorParam, Color);
	}
	if (UMaterialInstanceDynamic* BaseMat = Base->CreateAndSetMaterialInstanceDynamic(0))
	{
		BaseMat->SetVectorParameterValue(BRAssets::ColorParam, Color * 0.6f);
	}
}

FLinearColor ABRPickup::GetDisplayColor() const
{
	switch (Data.Type)
	{
	case EBRPickupType::Weapon: return BRGameData::GetWeaponStats(Data.Weapon).Color;
	case EBRPickupType::Ammo: return BRGameData::GetAmmoColor(Data.Ammo);
	case EBRPickupType::Health: return FLinearColor(0.9f, 0.1f, 0.1f);
	case EBRPickupType::Armor: return FLinearColor(0.15f, 0.45f, 1.f);
	}
	return FLinearColor::White;
}

FString ABRPickup::GetDisplayText() const
{
	switch (Data.Type)
	{
	case EBRPickupType::Weapon: return BRGameData::GetWeaponStats(Data.Weapon).DisplayName;
	case EBRPickupType::Ammo: return FString::Printf(TEXT("%s x%d"), *BRGameData::GetAmmoName(Data.Ammo), Data.Amount);
	case EBRPickupType::Health: return FString::Printf(TEXT("Med Kit (+%d)"), Data.Amount);
	case EBRPickupType::Armor: return FString::Printf(TEXT("Armor (+%d)"), Data.Amount);
	}
	return TEXT("Item");
}

bool ABRPickup::IsUsefulTo(const ABRCharacter* Character) const
{
	if (!Character || Character->IsDead())
	{
		return false;
	}

	const UBRWeaponComponent* Weapons = Character->GetWeapons();
	const UBRHealthComponent* Health = Character->GetHealthComponent();

	switch (Data.Type)
	{
	case EBRPickupType::Weapon:
	{
		if (Weapons->HasWeapon(Data.Weapon))
		{
			return false;
		}
		bool bHasFreeSlot = false;
		for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
		{
			bHasFreeSlot |= Weapons->GetSlot(i).IsEmpty();
		}
		return bHasFreeSlot || !Weapons->HasUsableWeapon();
	}
	case EBRPickupType::Ammo:
	{
		// Only worth it for a gun we actually carry.
		bool bUsesAmmo = false;
		for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
		{
			const FBRWeaponSlot& Slot = Weapons->GetSlot(i);
			bUsesAmmo |= !Slot.IsEmpty() && BRGameData::GetWeaponStats(Slot.Type).AmmoType == Data.Ammo;
		}
		return bUsesAmmo && Weapons->GetReserveAmmo(Data.Ammo) < BRGameData::GetMaxReserve(Data.Ammo);
	}
	case EBRPickupType::Health:
		return Health->GetHealth() < Health->GetMaxHealth();
	case EBRPickupType::Armor:
		return Health->GetArmor() < Health->GetMaxArmor();
	}
	return false;
}

bool ABRPickup::GiveTo(ABRCharacter* Character)
{
	if (!HasAuthority() || !Character || Character->IsDead() || IsActorBeingDestroyed())
	{
		return false;
	}

	UBRWeaponComponent* Weapons = Character->GetWeapons();
	UBRHealthComponent* Health = Character->GetHealthComponent();

	switch (Data.Type)
	{
	case EBRPickupType::Weapon:
	{
		FBRWeaponSlot Replaced;
		Weapons->GiveWeapon(Data.Weapon, Data.Amount, Replaced);
		if (!Replaced.IsEmpty())
		{
			// Swap: this pickup becomes the weapon the player put down.
			Data = FBRPickupData::MakeWeapon(Replaced.Type, Replaced.AmmoInMag);
			RefreshVisuals();
			ForceNetUpdate();
		}
		else
		{
			Destroy();
		}
		return true;
	}
	case EBRPickupType::Ammo:
	{
		const int32 Added = Weapons->AddAmmo(Data.Ammo, Data.Amount);
		if (Added <= 0)
		{
			return false;
		}
		Data.Amount -= Added;
		if (Data.Amount <= 0)
		{
			Destroy();
		}
		else
		{
			ForceNetUpdate();
		}
		return true;
	}
	case EBRPickupType::Health:
		if (Health->Heal(static_cast<float>(Data.Amount)))
		{
			Destroy();
			return true;
		}
		return false;
	case EBRPickupType::Armor:
		if (Health->AddArmor(static_cast<float>(Data.Amount)))
		{
			Destroy();
			return true;
		}
		return false;
	}
	return false;
}
