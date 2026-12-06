#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BRLootSpot.generated.h"

/**
 * Drop these into a hand-made level to mark where loot can appear. The game mode uses them
 * along with any spots from ABRArenaGenerator.
 */
UCLASS()
class BATTLEROYALE_API ABRLootSpot : public AActor
{
	GENERATED_BODY()

public:
	ABRLootSpot();

	/** 0..1 chance that this spot gets an item each match. */
	UPROPERTY(EditAnywhere, Category = "Loot", meta = (ClampMin = "0", ClampMax = "1"))
	float SpawnChance = 1.f;
};
