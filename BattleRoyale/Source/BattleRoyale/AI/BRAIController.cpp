#include "AI/BRAIController.h"
#include "Player/BRCharacter.h"
#include "Player/BRCharacterMovement.h"
#include "Weapons/BRWeaponComponent.h"
#include "World/BRPickup.h"
#include "World/BRZone.h"
#include "Game/BRGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ABRAIController::ABRAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = true;
	// We steer the control rotation ourselves.
	bSetControlRotationFromPawnOrientation = false;
}

ABRCharacter* ABRAIController::GetBRCharacter() const
{
	return Cast<ABRCharacter>(GetPawn());
}

void ABRAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	Rng.GenerateNewSeed();
	Skill = Rng.FRandRange(0.25f, 0.9f);
	Enemy = nullptr;
	PickupGoal = nullptr;
	bHasMoveGoal = false;
	StuckTimer = 0.f;
	ThinkTimer = Rng.FRandRange(0.f, 0.25f);
	LastLocation = InPawn ? InPawn->GetActorLocation() : FVector::ZeroVector;
}

void ABRAIController::OnUnPossess()
{
	Super::OnUnPossess();
	Enemy = nullptr;
	PickupGoal = nullptr;
}

void ABRAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* const MyPawn = GetPawn();
	if (MyPawn && bUpdatePawn)
	{
		MyPawn->FaceRotation(GetControlRotation(), DeltaTime);
	}
}

void ABRAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ABRCharacter* Me = GetBRCharacter();
	if (!Me || Me->IsDead())
	{
		return;
	}

	const ABRGameState* GameState = GetWorld()->GetGameState<ABRGameState>();
	if (GameState && GameState->MatchPhase == EBRMatchPhase::Ended)
	{
		Me->GetWeapons()->StopFire();
		return;
	}

	ThinkTimer -= DeltaSeconds;
	if (ThinkTimer <= 0.f)
	{
		ThinkTimer = 0.25f;
		Think(Me);
	}

	UpdateCombat(Me, DeltaSeconds);
	UpdateMovement(Me, DeltaSeconds);
}

// --- Decisions (4 Hz) ----------------------------------------------------------------------------

void ABRAIController::Think(ABRCharacter* Me)
{
	if (Me->IsSkydiving())
	{
		if (!bHasMoveGoal)
		{
			MoveGoal = PickWanderGoal(Me);
			bHasMoveGoal = true;
		}
		return;
	}

	UBRWeaponComponent* Weapons = Me->GetWeapons();
	const float Now = GetWorld()->GetTimeSeconds();

	// Stuck detection.
	const bool bTryingToMove = PickupGoal.IsValid() || bHasMoveGoal || Enemy.IsValid();
	if (bTryingToMove && FVector::Dist2D(LastLocation, Me->GetActorLocation()) < 25.0)
	{
		StuckTimer += 0.25f;
		if (StuckTimer > 0.75f)
		{
			Me->Jump();
		}
		if (StuckTimer > 2.f)
		{
			if (PickupGoal.IsValid())
			{
				IgnoredPickup = PickupGoal;
				IgnorePickupUntil = Now + 15.f;
				PickupGoal = nullptr;
			}
			MoveGoal = PickWanderGoal(Me);
			bHasMoveGoal = true;
			AvoidYaw = Rng.FRand() < 0.5f ? 90.f : -90.f;
			AvoidTimer = 1.f;
			StuckTimer = 0.f;
		}
	}
	else
	{
		StuckTimer = 0.f;
	}
	LastLocation = Me->GetActorLocation();

	// Grab anything useful within reach.
	for (TActorIterator<ABRPickup> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) < 170.0 && It->IsUsefulTo(Me))
		{
			Me->TryPickup(*It);
			break;
		}
	}

	// Targets.
	ABRCharacter* Seen = Weapons->HasUsableWeapon() ? FindVisibleEnemy(Me) : nullptr;
	if (Seen != Enemy.Get())
	{
		Enemy = Seen;
		if (Seen)
		{
			ReactionTimer = FMath::Lerp(0.75f, 0.2f, Skill);
			AimError = FRotator(Rng.FRandRange(-5.f, 5.f), Rng.FRandRange(-8.f, 8.f), 0.f) * (1.2f - Skill);
		}
	}

	UpdateWeaponChoice(Me);

	if (!Weapons->IsReloading() && Weapons->GetActiveWeaponType() != EBRWeaponType::None)
	{
		const int32 Mag = Weapons->GetActiveAmmoInMag();
		if (Mag == 0 || (!Enemy.IsValid() && Mag < Weapons->GetActiveStats().MagSize / 2))
		{
			Weapons->RequestReload();
		}
	}

	// The zone beats everything except a fight already in progress.
	bRunningFromZone = ShouldRunFromZone(Me);
	if (bRunningFromZone)
	{
		const ABRGameState* GameState = GetWorld()->GetGameState<ABRGameState>();
		const ABRZone* Zone = GameState ? GameState->Zone.Get() : nullptr;
		if (Zone)
		{
			const FVector Center = Zone->GetTargetCenter();
			const float Radius = Zone->GetTargetRadius();
			if (!bHasMoveGoal || FVector::Dist2D(MoveGoal, Center) > Radius * 0.6f + 100.f)
			{
				const float Angle = Rng.FRandRange(0.f, 2.f * PI);
				const float Dist = Rng.FRandRange(0.f, Radius * 0.5f);
				MoveGoal = FVector(Center.X + FMath::Cos(Angle) * Dist, Center.Y + FMath::Sin(Angle) * Dist, 0.f);
				bHasMoveGoal = true;
			}
		}
		PickupGoal = nullptr;
		return;
	}

	if (!Enemy.IsValid())
	{
		ABRPickup* Wanted = PickupGoal.Get();
		if (!Wanted || !Wanted->IsUsefulTo(Me))
		{
			Wanted = FindWantedPickup(Me, Weapons->HasUsableWeapon() ? 2500.f : 9000.f);
		}
		PickupGoal = Wanted;
	}

	if (!PickupGoal.IsValid() && (!bHasMoveGoal || FVector::Dist2D(MoveGoal, Me->GetActorLocation()) < 250.0))
	{
		MoveGoal = PickWanderGoal(Me);
		bHasMoveGoal = true;
	}
}

void ABRAIController::UpdateWeaponChoice(ABRCharacter* Me)
{
	UBRWeaponComponent* Weapons = Me->GetWeapons();
	const float Distance = Enemy.IsValid() ? static_cast<float>(FVector::Dist(Enemy->GetActorLocation(), Me->GetActorLocation())) : 2000.f;

	auto Score = [&](int32 SlotIndex) -> float
	{
		const FBRWeaponSlot& Slot = Weapons->GetSlot(SlotIndex);
		if (Slot.IsEmpty())
		{
			return -100.f;
		}
		const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
		if (Slot.AmmoInMag <= 0 && Weapons->GetReserveAmmo(Stats.AmmoType) <= 0)
		{
			return -50.f;
		}

		float Value = 3.f;
		switch (Slot.Type)
		{
		case EBRWeaponType::Shotgun: Value = Distance < 900.f ? 10.f : 2.f; break;
		case EBRWeaponType::SMG: Value = Distance < 1500.f ? 8.f : 4.f; break;
		case EBRWeaponType::AssaultRifle: Value = 7.f; break;
		case EBRWeaponType::Sniper: Value = Distance > 3000.f ? 9.f : 1.5f; break;
		case EBRWeaponType::Pistol: Value = 3.f; break;
		default: break;
		}
		if (Slot.AmmoInMag <= 0)
		{
			Value -= 3.f;
		}
		return Value;
	};

	const int32 Active = Weapons->GetActiveSlotIndex();
	int32 Best = Active;
	float BestScore = Score(Active);
	for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
	{
		const float S = Score(i);
		if (S > BestScore + 1.5f)
		{
			Best = i;
			BestScore = S;
		}
	}
	if (Best != Active)
	{
		Weapons->SelectSlot(Best);
	}
}

bool ABRAIController::ShouldRunFromZone(const ABRCharacter* Me) const
{
	const ABRGameState* GameState = GetWorld()->GetGameState<ABRGameState>();
	const ABRZone* Zone = GameState ? GameState->Zone.Get() : nullptr;
	if (!Zone || !Zone->IsActive())
	{
		return false;
	}

	const float Distance = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), Zone->GetTargetCenter()));
	if (Distance <= Zone->GetTargetRadius() * 0.8f)
	{
		return false;
	}
	// Outside the next circle: move once it is closing, time is short, or we are already in the storm.
	return Zone->IsShrinking() || Zone->GetStageTimeRemaining() < 30.f || !Zone->IsInsideCurrent(Me->GetActorLocation());
}

FVector ABRAIController::PickWanderGoal(const ABRCharacter* Me)
{
	const ABRGameState* GameState = GetWorld()->GetGameState<ABRGameState>();
	const float HalfExtent = GameState ? GameState->MapHalfExtent : 20000.f;
	const ABRZone* Zone = GameState ? GameState->Zone.Get() : nullptr;

	FVector Center = FVector::ZeroVector;
	float Radius = HalfExtent * 0.85f;
	if (Zone && Zone->IsActive())
	{
		Center = Zone->GetTargetCenter();
		Radius = FMath::Max(300.f, Zone->GetTargetRadius() * 0.8f);
	}

	const float Angle = Rng.FRandRange(0.f, 2.f * PI);
	const float Dist = Radius * FMath::Sqrt(Rng.FRand());
	const double Limit = HalfExtent - 1000.0;
	return FVector(
		FMath::Clamp(Center.X + FMath::Cos(Angle) * Dist, -Limit, Limit),
		FMath::Clamp(Center.Y + FMath::Sin(Angle) * Dist, -Limit, Limit),
		0.0);
}

// --- Combat --------------------------------------------------------------------------------------

void ABRAIController::UpdateCombat(ABRCharacter* Me, float DeltaSeconds)
{
	UBRWeaponComponent* Weapons = Me->GetWeapons();
	ABRCharacter* Target = Enemy.Get();
	if (!Target || Target->IsDead() || Me->IsSkydiving())
	{
		Weapons->StopFire();
		Weapons->SetAiming(false);
		Enemy = nullptr;
		return;
	}

	ReactionTimer -= DeltaSeconds;

	const FVector Eye = Me->GetAimOrigin();
	const FVector AimPoint = Target->GetActorLocation() + FVector(0.f, 0.f, 30.f + 50.f * Skill) + Target->GetVelocity() * 0.06f;
	const FRotator Desired = (AimPoint - Eye).Rotation() + AimError;
	AimError = FMath::RInterpTo(AimError, FRotator::ZeroRotator, DeltaSeconds, 0.8f + Skill * 1.5f);

	const FRotator NewRotation = FMath::RInterpTo(GetControlRotation(), Desired, DeltaSeconds, 4.f + Skill * 8.f);
	SetControlRotation(NewRotation);

	const FBRWeaponStats& Stats = Weapons->GetActiveStats();
	const float Distance = static_cast<float>(FVector::Dist(Target->GetActorLocation(), Me->GetActorLocation()));
	const FRotator Delta = (Desired - NewRotation).GetNormalized();
	const bool bOnTarget = FMath::Abs(Delta.Yaw) < 6.0 && FMath::Abs(Delta.Pitch) < 6.0;
	const bool bInRange = Distance < Stats.Range * 0.9f;

	Weapons->SetAiming(Distance > 1500.f && Weapons->GetActiveWeaponType() != EBRWeaponType::Shotgun);

	if (ReactionTimer <= 0.f && bOnTarget && bInRange && Weapons->CanFire())
	{
		if (Stats.bAutomatic)
		{
			if (!Weapons->WantsToFire())
			{
				Weapons->StartFire();
			}
		}
		else
		{
			SemiAutoTimer -= DeltaSeconds;
			if (SemiAutoTimer <= 0.f)
			{
				// A tap: the weapon component fires the queued semi-auto shot on its next tick.
				Weapons->StartFire();
				Weapons->StopFire();
				SemiAutoTimer = Stats.FireInterval + FMath::Lerp(0.5f, 0.1f, Skill);
			}
		}
	}
	else
	{
		Weapons->StopFire();
	}
}

ABRCharacter* ABRAIController::FindVisibleEnemy(const ABRCharacter* Me) const
{
	const UBRWeaponComponent* Weapons = Me->GetWeapons();
	const float MaxRange = Weapons->HasWeapon(EBRWeaponType::Sniper) ? 15000.f : 8000.f;

	ABRCharacter* Best = nullptr;
	float BestDistance = MaxRange;
	const FVector Eye = Me->GetAimOrigin();
	const FVector Forward = Me->GetActorForwardVector();

	for (TActorIterator<ABRCharacter> It(GetWorld()); It; ++It)
	{
		ABRCharacter* Other = *It;
		if (Other == Me || Other->IsDead() || Other->IsSkydiving())
		{
			continue;
		}

		const FVector To = Other->GetActorLocation() - Eye;
		const float Distance = static_cast<float>(To.Size());
		if (Distance > BestDistance || Distance < 1.f)
		{
			continue;
		}

		// About a 140 degree field of view, plus "hearing" anyone very close.
		const bool bInView = Distance < 1200.f || FVector::DotProduct(Forward, To / Distance) > 0.35;
		if (bInView && HasLineOfSight(Me, Other))
		{
			Best = Other;
			BestDistance = Distance;
		}
	}
	return Best;
}

bool ABRAIController::HasLineOfSight(const ABRCharacter* Me, const ABRCharacter* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BRBotSight), false, Me);
	FHitResult Hit;
	const FVector Start = Me->GetAimOrigin();
	const FVector End = Target->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Weapon, Params))
	{
		return true;
	}
	return Hit.GetActor() == Target;
}

ABRPickup* ABRAIController::FindWantedPickup(const ABRCharacter* Me, float MaxDistance) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	ABRPickup* Best = nullptr;
	float BestDistance = MaxDistance;

	for (TActorIterator<ABRPickup> It(GetWorld()); It; ++It)
	{
		ABRPickup* Pickup = *It;
		if (Pickup == IgnoredPickup.Get() && Now < IgnorePickupUntil)
		{
			continue;
		}
		const float Distance = static_cast<float>(FVector::Dist2D(Pickup->GetActorLocation(), Me->GetActorLocation()));
		if (Distance < BestDistance && Pickup->IsUsefulTo(Me))
		{
			Best = Pickup;
			BestDistance = Distance;
		}
	}
	return Best;
}

// --- Movement ------------------------------------------------------------------------------------

void ABRAIController::UpdateMovement(ABRCharacter* Me, float DeltaSeconds)
{
	UBRCharacterMovement* Movement = Me->GetBRMovement();

	if (Me->IsSkydiving())
	{
		if (bHasMoveGoal)
		{
			MoveToward(Me, MoveGoal, DeltaSeconds, true);
		}
		return;
	}

	ABRCharacter* Target = Enemy.Get();
	if (Target && !bRunningFromZone)
	{
		// Fight: strafe, and close or open the distance to suit the weapon.
		StrafeTimer -= DeltaSeconds;
		if (StrafeTimer <= 0.f)
		{
			StrafeTimer = Rng.FRandRange(0.6f, 1.6f);
			StrafeDirection = Rng.FRand() < 0.5f ? -1.f : 1.f;
		}

		const FVector ToTarget = (Target->GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, ToTarget);
		const float Distance = static_cast<float>(FVector::Dist2D(Target->GetActorLocation(), Me->GetActorLocation()));

		float Preferred = 1500.f;
		switch (Me->GetWeapons()->GetActiveWeaponType())
		{
		case EBRWeaponType::Shotgun: Preferred = 500.f; break;
		case EBRWeaponType::SMG: Preferred = 900.f; break;
		case EBRWeaponType::Sniper: Preferred = 4000.f; break;
		default: break;
		}
		const float Approach = Distance > Preferred * 1.3f ? 1.f : (Distance < Preferred * 0.6f ? -0.7f : 0.f);

		Movement->SetSprinting(false);
		Me->AddMovementInput((Right * StrafeDirection + ToTarget * Approach).GetSafeNormal(), 0.8f);
		return;
	}

	ABRPickup* Pickup = PickupGoal.Get();
	if (Pickup)
	{
		if (FVector::Dist2D(Pickup->GetActorLocation(), Me->GetActorLocation()) < 150.0)
		{
			Me->TryPickup(Pickup);
			PickupGoal = nullptr;
			ThinkTimer = 0.f;
			return;
		}
	}
	else if (!bHasMoveGoal)
	{
		Movement->SetSprinting(false);
		return;
	}

	const FVector Goal = Pickup ? Pickup->GetActorLocation() : MoveGoal;
	Movement->SetSprinting(FVector::Dist2D(Goal, Me->GetActorLocation()) > 1200.0);
	MoveToward(Me, Goal, DeltaSeconds, true);
}

void ABRAIController::MoveToward(ABRCharacter* Me, const FVector& Goal, float DeltaSeconds, bool bFaceMovement)
{
	FVector To = Goal - Me->GetActorLocation();
	To.Z = 0.0;
	if (To.SizeSquared() < FMath::Square(100.0))
	{
		if (!Me->IsSkydiving())
		{
			bHasMoveGoal = false;
		}
		return;
	}

	FVector Direction = To.GetSafeNormal();

	if (AvoidTimer > 0.f)
	{
		AvoidTimer -= DeltaSeconds;
		Direction = Direction.RotateAngleAxis(AvoidYaw, FVector::UpVector);
	}
	else if (!Me->IsSkydiving())
	{
		UWorld* World = GetWorld();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BRBotAvoid), false, Me);
		FHitResult Hit;
		const FVector Center = Me->GetActorLocation();
		const FVector Knee = Center - FVector(0.f, 0.f, 50.f);
		if (World->LineTraceSingleByChannel(Hit, Knee, Knee + Direction * 120.f, ECC_Visibility, Params))
		{
			const FVector Head = Center + FVector(0.f, 0.f, 60.f);
			if (!World->LineTraceSingleByChannel(Hit, Head, Head + Direction * 120.f, ECC_Visibility, Params))
			{
				// Something low: hop over it.
				Me->Jump();
			}
			else
			{
				// A wall: slide along it for a moment.
				AvoidYaw = Rng.FRand() < 0.5f ? 70.f : -70.f;
				AvoidTimer = 0.6f;
				Direction = Direction.RotateAngleAxis(AvoidYaw, FVector::UpVector);
			}
		}
	}

	Me->AddMovementInput(Direction, 1.f);

	if (bFaceMovement && !Enemy.IsValid())
	{
		FaceDirection(Direction, DeltaSeconds, 6.f);
	}
}

void ABRAIController::FaceDirection(const FVector& Direction, float DeltaSeconds, float TurnSpeed)
{
	FRotator Desired = Direction.Rotation();
	Desired.Pitch = 0.0;
	Desired.Roll = 0.0;
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), Desired, DeltaSeconds, TurnSpeed));
}
