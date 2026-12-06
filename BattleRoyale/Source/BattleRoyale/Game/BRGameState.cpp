#include "Game/BRGameState.h"
#include "World/BRZone.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

void ABRGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRGameState, MatchPhase);
	DOREPLIFETIME(ABRGameState, PhaseEndTime);
	DOREPLIFETIME(ABRGameState, AliveCount);
	DOREPLIFETIME(ABRGameState, TotalPlayers);
	DOREPLIFETIME(ABRGameState, WinnerName);
	DOREPLIFETIME(ABRGameState, Zone);
	DOREPLIFETIME(ABRGameState, MapHalfExtent);
}

float ABRGameState::GetPhaseTimeRemaining() const
{
	return FMath::Max(0.f, PhaseEndTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

void ABRGameState::MulticastKillFeed_Implementation(const FString& Killer, const FString& Victim, const FString& Weapon, bool bHeadshot)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FBRKillFeedEntry Entry;
	Entry.Killer = Killer;
	Entry.Victim = Victim;
	Entry.Weapon = Weapon;
	Entry.bHeadshot = bHeadshot;
	Entry.Time = GetWorld()->GetTimeSeconds();
	KillFeed.Add(Entry);

	constexpr int32 MaxEntries = 6;
	if (KillFeed.Num() > MaxEntries)
	{
		KillFeed.RemoveAt(0, KillFeed.Num() - MaxEntries);
	}
}
