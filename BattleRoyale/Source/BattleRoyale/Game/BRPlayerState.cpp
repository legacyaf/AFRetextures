#include "Game/BRPlayerState.h"
#include "Net/UnrealNetwork.h"

void ABRPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRPlayerState, Kills);
	DOREPLIFETIME(ABRPlayerState, bAlive);
	DOREPLIFETIME(ABRPlayerState, Placement);
	DOREPLIFETIME(ABRPlayerState, bBot);
}

void ABRPlayerState::ResetForMatch()
{
	Kills = 0;
	bAlive = true;
	Placement = 0;
}
