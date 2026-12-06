#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "BRPlayerState.generated.h"

UCLASS()
class BATTLEROYALE_API ABRPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int32 GetKills() const { return Kills; }
	bool IsAlive() const { return bAlive; }
	/** Finishing position (1 = winner). 0 while still alive. */
	int32 GetPlacement() const { return Placement; }
	bool IsBot() const { return bBot; }

	// Server
	void AddKill() { ++Kills; }
	void SetAlive(bool bNewAlive) { bAlive = bNewAlive; }
	void SetPlacement(int32 NewPlacement) { Placement = NewPlacement; }
	void SetBot(bool bNewBot) { bBot = bNewBot; }
	void ResetForMatch();

protected:
	UPROPERTY(Replicated)
	int32 Kills = 0;

	UPROPERTY(Replicated)
	bool bAlive = false;

	UPROPERTY(Replicated)
	int32 Placement = 0;

	UPROPERTY(Replicated)
	bool bBot = false;
};
