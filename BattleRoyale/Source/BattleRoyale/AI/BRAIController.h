#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BRAIController.generated.h"

class ABRCharacter;
class ABRPickup;

/**
 * A simple bot brain with no navmesh or behavior tree, so it works on the generated map as is.
 * It steers with movement input, jumps over low obstacles, loots weapons and ammo, runs from the
 * zone and fights what it can see. Skill (0..1, random per bot) sets reaction time, aim error
 * and turn speed.
 */
UCLASS()
class BATTLEROYALE_API ABRAIController : public AAIController
{
	GENERATED_BODY()

public:
	ABRAIController();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	/** The engine version zeroes pitch unless focusing a pawn; we set the rotation ourselves. */
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	ABRCharacter* GetBRCharacter() const;

	void Think(ABRCharacter* Me);
	void UpdateWeaponChoice(ABRCharacter* Me);
	void UpdateCombat(ABRCharacter* Me, float DeltaSeconds);
	void UpdateMovement(ABRCharacter* Me, float DeltaSeconds);
	void MoveToward(ABRCharacter* Me, const FVector& Goal, float DeltaSeconds, bool bFaceMovement);
	void FaceDirection(const FVector& Direction, float DeltaSeconds, float TurnSpeed);

	ABRCharacter* FindVisibleEnemy(const ABRCharacter* Me) const;
	bool HasLineOfSight(const ABRCharacter* Me, const ABRCharacter* Target) const;
	ABRPickup* FindWantedPickup(const ABRCharacter* Me, float MaxDistance) const;
	FVector PickWanderGoal(const ABRCharacter* Me);
	bool ShouldRunFromZone(const ABRCharacter* Me) const;

private:
	TWeakObjectPtr<ABRCharacter> Enemy;
	TWeakObjectPtr<ABRPickup> PickupGoal;
	/** A pickup the bot got stuck trying to reach; skipped for a while. */
	TWeakObjectPtr<ABRPickup> IgnoredPickup;
	float IgnorePickupUntil = 0.f;
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
	bool bRunningFromZone = false;

	float Skill = 0.5f;
	float ThinkTimer = 0.f;
	float ReactionTimer = 0.f;
	float StrafeTimer = 0.f;
	float StrafeDirection = 1.f;
	float SemiAutoTimer = 0.f;
	float StuckTimer = 0.f;
	float AvoidTimer = 0.f;
	float AvoidYaw = 0.f;
	FVector LastLocation = FVector::ZeroVector;
	FRotator AimError = FRotator::ZeroRotator;
	FRandomStream Rng;
};
