#include "World/BRLootSpot.h"
#include "Components/SceneComponent.h"

ABRLootSpot::ABRLootSpot()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetHidden(true);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}
