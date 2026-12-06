#include "Weapons/BRWeaponComponent.h"
#include "Weapons/BRTracer.h"
#include "Player/BRCharacter.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

UBRWeaponComponent::UBRWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);

	Slots.SetNum(NumSlots);
	ReserveAmmo.Init(0, static_cast<int32>(EBRAmmoType::Count));
}

void UBRWeaponComponent::BeginPlay()
{
	Super::BeginPlay();

	if (Slots.Num() != NumSlots)
	{
		Slots.SetNum(NumSlots);
	}
	if (ReserveAmmo.Num() != static_cast<int32>(EBRAmmoType::Count))
	{
		ReserveAmmo.Init(0, static_cast<int32>(EBRAmmoType::Count));
	}
}

void UBRWeaponComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBRWeaponComponent, Slots);
	DOREPLIFETIME(UBRWeaponComponent, ActiveSlot);
	DOREPLIFETIME(UBRWeaponComponent, ReserveAmmo);
	DOREPLIFETIME(UBRWeaponComponent, bReloading);
}

ABRCharacter* UBRWeaponComponent::GetCharacter() const
{
	return Cast<ABRCharacter>(GetOwner());
}

bool UBRWeaponComponent::IsLocallyControlled() const
{
	const ABRCharacter* Character = GetCharacter();
	return Character && Character->IsLocallyControlled();
}

void UBRWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const FBRWeaponStats& Stats = GetActiveStats();
	SpreadBloom = FMath::Max(0.f, SpreadBloom - DeltaTime * FMath::Max(Stats.HipSpread, 1.f) * 3.f);

	if (!IsLocallyControlled())
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (bPendingSemiShot && Now - PendingSemiShotTime > 0.3f)
	{
		bPendingSemiShot = false;
	}

	const bool bTriggerActive = (bWantsToFire && Stats.bAutomatic) || bPendingSemiShot;
	if (!bTriggerActive || Now < NextFireTime)
	{
		return;
	}

	if (CanFire())
	{
		FireOnce();
		bPendingSemiShot = false;
	}
	else if (!bReloading && GetActiveWeaponType() != EBRWeaponType::None && GetActiveAmmoInMag() <= 0)
	{
		// Dry fire: reload automatically if there is anything to reload with.
		bPendingSemiShot = false;
		RequestReload();
	}
}

// --- Input ---------------------------------------------------------------------------------------

void UBRWeaponComponent::StartFire()
{
	bWantsToFire = true;
	bPendingSemiShot = true;
	PendingSemiShotTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void UBRWeaponComponent::StopFire()
{
	bWantsToFire = false;
}

void UBRWeaponComponent::SetAiming(bool bNewAiming)
{
	bAiming = bNewAiming;
}

void UBRWeaponComponent::RequestReload()
{
	if (bReloading)
	{
		return;
	}
	const FBRWeaponSlot& Slot = GetSlot(ActiveSlot);
	if (Slot.IsEmpty())
	{
		return;
	}
	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
	if (Slot.AmmoInMag >= Stats.MagSize || GetReserveAmmo(Stats.AmmoType) <= 0)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastReloadRequestTime < 0.5f)
	{
		return;
	}
	LastReloadRequestTime = Now;
	ServerReload();
}

void UBRWeaponComponent::SelectSlot(int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || SlotIndex == ActiveSlot || Slots[SlotIndex].IsEmpty())
	{
		return;
	}

	// Predict the switch locally; the server confirms it.
	ActiveSlot = SlotIndex;
	bPendingSemiShot = false;
	NextFireTime = GetWorld()->GetTimeSeconds() + 0.25f;
	ServerSelectSlot(SlotIndex);
}

void UBRWeaponComponent::CycleSlot()
{
	for (int32 Offset = 1; Offset < NumSlots; ++Offset)
	{
		const int32 Candidate = (ActiveSlot + Offset) % NumSlots;
		if (!Slots[Candidate].IsEmpty())
		{
			SelectSlot(Candidate);
			return;
		}
	}
}

// --- Firing --------------------------------------------------------------------------------------

bool UBRWeaponComponent::CanFire() const
{
	const ABRCharacter* Character = GetCharacter();
	if (!Character || Character->IsDead() || Character->IsSkydiving() || bReloading)
	{
		return false;
	}
	const FBRWeaponSlot& Slot = GetSlot(ActiveSlot);
	return !Slot.IsEmpty() && Slot.AmmoInMag > 0;
}

void UBRWeaponComponent::FireOnce()
{
	ABRCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	if (!Character || !World)
	{
		return;
	}

	const FBRWeaponStats& Stats = GetActiveStats();
	NextFireTime = World->GetTimeSeconds() + Stats.FireInterval;

	const FVector Origin = Character->GetAimOrigin();
	const FVector Forward = Character->GetAimRotation().Vector();
	const float HalfAngleRad = FMath::DegreesToRadians(GetCurrentSpreadDegrees());

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BRWeaponLocal), false, Character);

	TArray<FVector_NetQuantizeNormal> NetDirections;
	TArray<FVector> LocalEnds;
	const int32 Pellets = FMath::Max(1, Stats.Pellets);
	for (int32 i = 0; i < Pellets; ++i)
	{
		const FVector Dir = HalfAngleRad > KINDA_SMALL_NUMBER ? FMath::VRandCone(Forward, HalfAngleRad) : Forward;
		NetDirections.Add(Dir);

		const FVector End = Origin + Dir * Stats.Range;
		FHitResult Hit;
		LocalEnds.Add(World->LineTraceSingleByChannel(Hit, Origin, End, ECC_Weapon, Params) ? FVector(Hit.ImpactPoint) : End);
	}

	SpreadBloom = FMath::Min(SpreadBloom + Stats.HipSpread * 0.35f, Stats.HipSpread * 1.5f);

	// Predict the ammo use on remote clients; on the server ServerFire does it for real.
	if (!Character->HasAuthority() && Slots.IsValidIndex(ActiveSlot))
	{
		Slots[ActiveSlot].AmmoInMag = FMath::Max(0, Slots[ActiveSlot].AmmoInMag - 1);
	}

	PlayShotFX(LocalEnds);
	Character->PlayMuzzleFlash();
	Character->ApplyRecoil(Stats.Recoil * (bAiming ? 0.6f : 1.f));

	// On the server (host or bots) this runs immediately.
	ServerFire(Origin, NetDirections);
}

void UBRWeaponComponent::ServerFire_Implementation(FVector_NetQuantize Origin, const TArray<FVector_NetQuantizeNormal>& Directions)
{
	ABRCharacter* Character = GetCharacter();
	if (!Character || Character->IsDead() || Character->IsSkydiving() || !Slots.IsValidIndex(ActiveSlot))
	{
		return;
	}

	FBRWeaponSlot& Slot = Slots[ActiveSlot];
	if (Slot.IsEmpty())
	{
		return;
	}

	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
	const float Now = GetWorld()->GetTimeSeconds();
	const float Slack = Stats.FireInterval * 2.f;
	if (bReloading || Slot.AmmoInMag <= 0 || Now < ServerNextFireTime - Slack)
	{
		ClientSyncAmmo(ActiveSlot, Slot.AmmoInMag);
		return;
	}
	ServerNextFireTime = FMath::Max(ServerNextFireTime, Now) + Stats.FireInterval * 0.9f;
	Slot.AmmoInMag--;

	// Trust the client's eye position only if it is close to where the server thinks it is.
	FVector ShotOrigin = Origin;
	const FVector Expected = Character->GetAimOrigin();
	if (FVector::DistSquared(ShotOrigin, Expected) > FMath::Square(300.0))
	{
		ShotOrigin = Expected;
	}

	TArray<FVector> Dirs;
	const int32 Count = FMath::Min(Directions.Num(), FMath::Max(1, Stats.Pellets));
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector Dir = FVector(Directions[i]).GetSafeNormal();
		if (!Dir.IsNearlyZero())
		{
			Dirs.Add(Dir);
		}
	}

	if (Dirs.Num() > 0)
	{
		ProcessShotsOnServer(ShotOrigin, Dirs, Stats);
	}
}

void UBRWeaponComponent::ProcessShotsOnServer(const FVector& Origin, const TArray<FVector>& Directions, const FBRWeaponStats& Stats)
{
	ABRCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	AController* InstigatorController = Character->GetController();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BRWeaponServer), false, Character);

	TArray<FVector_NetQuantize> ImpactPoints;
	bool bAnyHit = false;
	bool bAnyHeadshot = false;
	bool bKilled = false;

	for (const FVector& Dir : Directions)
	{
		const FVector End = Origin + Dir * Stats.Range;
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, End, ECC_Weapon, Params);
		ImpactPoints.Add(bHit ? FVector(Hit.ImpactPoint) : End);

		ABRCharacter* Victim = bHit ? Cast<ABRCharacter>(Hit.GetActor()) : nullptr;
		if (!Victim || Victim == Character || Victim->IsDead())
		{
			continue;
		}

		const bool bHeadshot = Hit.GetComponent() == Victim->GetHeadComponent();
		const float HalfRange = Stats.Range * 0.5f;
		const float Distance = Hit.Distance;
		const float Falloff = Distance > HalfRange ? FMath::Lerp(1.f, 0.6f, FMath::Clamp((Distance - HalfRange) / HalfRange, 0.f, 1.f)) : 1.f;
		const float Damage = Stats.Damage * Falloff * (bHeadshot ? Stats.HeadshotMultiplier : 1.f);

		UGameplayStatics::ApplyPointDamage(Victim, Damage, Dir, Hit, InstigatorController, Character, UDamageType::StaticClass());

		bAnyHit = true;
		bAnyHeadshot |= bHeadshot;
		bKilled |= Victim->IsDead();
	}

	if (bAnyHit)
	{
		Character->ClientConfirmHit(bAnyHeadshot, bKilled);
	}

	MulticastShotFX(Origin, ImpactPoints);
}

void UBRWeaponComponent::MulticastShotFX_Implementation(FVector_NetQuantize Origin, const TArray<FVector_NetQuantize>& ImpactPoints)
{
	ABRCharacter* Character = GetCharacter();
	if (!Character || Character->IsLocallyControlled())
	{
		// The shooter already played these effects when it fired.
		return;
	}

	TArray<FVector> Ends;
	Ends.Reserve(ImpactPoints.Num());
	for (const FVector_NetQuantize& Point : ImpactPoints)
	{
		Ends.Add(Point);
	}
	PlayShotFX(Ends);
	Character->PlayMuzzleFlash();
}

void UBRWeaponComponent::PlayShotFX(const TArray<FVector>& EndPoints) const
{
	const ABRCharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}
	const FVector Start = Character->GetMuzzleLocation();
	for (const FVector& End : EndPoints)
	{
		ABRTracer::SpawnTracer(GetWorld(), Start, End, true);
	}
}

void UBRWeaponComponent::ClientSyncAmmo_Implementation(int32 SlotIndex, int32 AmmoInMag)
{
	if (Slots.IsValidIndex(SlotIndex))
	{
		Slots[SlotIndex].AmmoInMag = AmmoInMag;
	}
}

// --- Reload & switching --------------------------------------------------------------------------

void UBRWeaponComponent::ServerReload_Implementation()
{
	BeginReloadOnServer();
}

void UBRWeaponComponent::BeginReloadOnServer()
{
	const ABRCharacter* Character = GetCharacter();
	if (bReloading || !Character || Character->IsDead() || !Slots.IsValidIndex(ActiveSlot))
	{
		return;
	}
	const FBRWeaponSlot& Slot = Slots[ActiveSlot];
	if (Slot.IsEmpty())
	{
		return;
	}
	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
	if (Slot.AmmoInMag >= Stats.MagSize || GetReserveAmmo(Stats.AmmoType) <= 0)
	{
		return;
	}

	bReloading = true;
	GetWorld()->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UBRWeaponComponent::FinishReload, Stats.ReloadTime, false);
}

void UBRWeaponComponent::FinishReload()
{
	bReloading = false;
	if (!Slots.IsValidIndex(ActiveSlot) || Slots[ActiveSlot].IsEmpty())
	{
		return;
	}

	FBRWeaponSlot& Slot = Slots[ActiveSlot];
	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
	const int32 AmmoIndex = static_cast<int32>(Stats.AmmoType);
	const int32 Needed = Stats.MagSize - Slot.AmmoInMag;
	const int32 Taken = FMath::Min(Needed, ReserveAmmo[AmmoIndex]);
	Slot.AmmoInMag += Taken;
	ReserveAmmo[AmmoIndex] -= Taken;
}

void UBRWeaponComponent::CancelReload()
{
	bReloading = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimerHandle);
	}
}

void UBRWeaponComponent::ServerSelectSlot_Implementation(int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return;
	}
	if (SlotIndex != ActiveSlot || bReloading)
	{
		CancelReload();
	}
	ActiveSlot = SlotIndex;
}

// --- Inventory -----------------------------------------------------------------------------------

void UBRWeaponComponent::GiveWeapon(EBRWeaponType Type, int32 AmmoInMag, FBRWeaponSlot& OutReplaced)
{
	OutReplaced = FBRWeaponSlot();
	if (Type == EBRWeaponType::None)
	{
		return;
	}

	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Type);
	if (HasWeapon(Type))
	{
		AddAmmo(Stats.AmmoType, FMath::Max(AmmoInMag, Stats.MagSize));
		return;
	}

	int32 Target = INDEX_NONE;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty())
		{
			Target = i;
			break;
		}
	}

	if (Target == INDEX_NONE)
	{
		Target = ActiveSlot;
		OutReplaced = Slots[Target];
		CancelReload();
	}

	Slots[Target].Type = Type;
	Slots[Target].AmmoInMag = FMath::Clamp(AmmoInMag, 0, Stats.MagSize);

	if (Slots[ActiveSlot].IsEmpty() || Target == ActiveSlot)
	{
		ActiveSlot = Target;
	}
}

int32 UBRWeaponComponent::AddAmmo(EBRAmmoType Type, int32 Amount)
{
	const int32 Index = static_cast<int32>(Type);
	if (!ReserveAmmo.IsValidIndex(Index) || Amount <= 0)
	{
		return 0;
	}
	const int32 Space = BRGameData::GetMaxReserve(Type) - ReserveAmmo[Index];
	const int32 Added = FMath::Clamp(Amount, 0, Space);
	ReserveAmmo[Index] += Added;
	return Added;
}

void UBRWeaponComponent::ClearInventory()
{
	CancelReload();
	for (FBRWeaponSlot& Slot : Slots)
	{
		Slot = FBRWeaponSlot();
	}
	for (int32& Count : ReserveAmmo)
	{
		Count = 0;
	}
	ActiveSlot = 0;
	bWantsToFire = false;
	bPendingSemiShot = false;
}

// --- Queries -------------------------------------------------------------------------------------

const FBRWeaponSlot& UBRWeaponComponent::GetSlot(int32 Index) const
{
	static const FBRWeaponSlot EmptySlot;
	return Slots.IsValidIndex(Index) ? Slots[Index] : EmptySlot;
}

EBRWeaponType UBRWeaponComponent::GetActiveWeaponType() const
{
	return GetSlot(ActiveSlot).Type;
}

const FBRWeaponStats& UBRWeaponComponent::GetActiveStats() const
{
	return BRGameData::GetWeaponStats(GetActiveWeaponType());
}

int32 UBRWeaponComponent::GetActiveAmmoInMag() const
{
	return GetSlot(ActiveSlot).AmmoInMag;
}

int32 UBRWeaponComponent::GetReserveAmmo(EBRAmmoType Type) const
{
	const int32 Index = static_cast<int32>(Type);
	return ReserveAmmo.IsValidIndex(Index) ? ReserveAmmo[Index] : 0;
}

bool UBRWeaponComponent::HasWeapon(EBRWeaponType Type) const
{
	for (const FBRWeaponSlot& Slot : Slots)
	{
		if (Slot.Type == Type)
		{
			return true;
		}
	}
	return false;
}

bool UBRWeaponComponent::HasAnyWeapon() const
{
	for (const FBRWeaponSlot& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			return true;
		}
	}
	return false;
}

bool UBRWeaponComponent::HasUsableWeapon() const
{
	for (const FBRWeaponSlot& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
			if (Slot.AmmoInMag > 0 || GetReserveAmmo(Stats.AmmoType) > 0)
			{
				return true;
			}
		}
	}
	return false;
}

float UBRWeaponComponent::GetCurrentSpreadDegrees() const
{
	const FBRWeaponStats& Stats = GetActiveStats();
	float Spread = bAiming ? Stats.AdsSpread : Stats.HipSpread;

	if (const ABRCharacter* Character = GetCharacter())
	{
		const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
		if (Move && Move->IsFalling())
		{
			Spread *= 2.f;
		}
		else if (Character->GetVelocity().Size2D() > 50.0)
		{
			Spread *= bAiming ? 1.5f : 1.35f;
		}
		if (Move && Move->IsCrouching())
		{
			Spread *= 0.8f;
		}
	}

	return Spread + (bAiming ? SpreadBloom * 0.4f : SpreadBloom);
}
