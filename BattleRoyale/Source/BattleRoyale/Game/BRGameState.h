#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Game/BRTypes.h"
#include "BRGameState.generated.h"

class ABRZone;

struct FBRKillFeedEntry
{
	FString Killer;
	FString Victim;
	FString Weapon;
	bool bHeadshot = false;
	float Time = 0.f;
};

UCLASS()
class BATTLEROYALE_API ABRGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	EBRMatchPhase MatchPhase = EBRMatchPhase::Warmup;

	/** Server time when the warmup or post-match countdown ends. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	float PhaseEndTime = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	int32 AliveCount = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	int32 TotalPlayers = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	FString WinnerName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	TObjectPtr<ABRZone> Zone;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "BR")
	float MapHalfExtent = 20000.f;

	/** Seconds left in the warmup or post-match countdown. */
	float GetPhaseTimeRemaining() const;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastKillFeed(const FString& Killer, const FString& Victim, const FString& Weapon, bool bHeadshot);

	const TArray<FBRKillFeedEntry>& GetKillFeed() const { return KillFeed; }

private:
	TArray<FBRKillFeedEntry> KillFeed;
};
