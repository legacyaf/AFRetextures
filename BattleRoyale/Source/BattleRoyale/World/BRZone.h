#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "Game/BRTypes.h"
#include "BRZone.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;

/** Damage type for the zone. ABRCharacter lets it bypass armor. */
UCLASS()
class BATTLEROYALE_API UBRZoneDamageType : public UDamageType
{
	GENERATED_BODY()
};

/**
 * The shrinking safe circle.
 *
 * Only the start/end of the current stage and its server-time window are replicated; every machine
 * interpolates the current circle itself, so it moves smoothly without per-frame network traffic.
 * Each phase waits, then shrinks toward a new circle placed at random inside the current one.
 */
UCLASS()
class BATTLEROYALE_API ABRZone : public AActor
{
	GENERATED_BODY()

public:
	ABRZone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. */
	void StartZone(const FVector& InCenter, float InInitialRadius, const TArray<FBRZonePhase>& InPhases, float InMapHalfExtent, int32 Seed);
	/** Server only. Freezes the circle and stops damage. */
	void StopZone();

	bool IsActive() const { return bActive; }
	bool IsShrinking() const { return bShrinking; }
	/** 1-based for display; 0 before the match. */
	int32 GetPhaseNumber() const { return bActive ? PhaseIndex + 1 : 0; }
	int32 GetNumPhases() const { return NumPhases; }

	FVector GetCurrentCenter() const;
	float GetCurrentRadius() const;
	FVector GetTargetCenter() const { return TargetCenter; }
	float GetTargetRadius() const { return TargetRadius; }
	float GetStageTimeRemaining() const;
	float GetDamagePerSecond() const { return DamagePerSecond; }
	bool IsInsideCurrent(const FVector& Location) const;

	/**
	 * Optional translucent material for a visible zone wall (a cylinder scaled to the circle).
	 * Without one, the wall is drawn with debug lines in editor and development builds, and the
	 * HUD minimap and screen tint always show it.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Zone")
	TObjectPtr<UMaterialInterface> WallMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Zone")
	float WallHeight = 6000.f;

protected:
	void BeginStage(bool bStartShrinking);
	float GetServerTime() const;
	float GetStageAlpha() const;
	void ApplyZoneDamage();
	void UpdateWallVisual();

	UPROPERTY(VisibleAnywhere, Category = "Zone")
	TObjectPtr<UStaticMeshComponent> Wall;

	UPROPERTY(Replicated) bool bActive = false;
	UPROPERTY(Replicated) bool bShrinking = false;
	UPROPERTY(Replicated) int32 PhaseIndex = 0;
	UPROPERTY(Replicated) int32 NumPhases = 0;
	UPROPERTY(Replicated) FVector StartCenter = FVector::ZeroVector;
	UPROPERTY(Replicated) float StartRadius = 0.f;
	UPROPERTY(Replicated) FVector TargetCenter = FVector::ZeroVector;
	UPROPERTY(Replicated) float TargetRadius = 0.f;
	UPROPERTY(Replicated) float StageStartTime = 0.f;
	UPROPERTY(Replicated) float StageEndTime = 0.f;
	UPROPERTY(Replicated) float DamagePerSecond = 0.f;

private:
	TArray<FBRZonePhase> Phases;
	float MapHalfExtent = 20000.f;
	float DamageTimer = 0.f;
	FRandomStream Rng;
};
