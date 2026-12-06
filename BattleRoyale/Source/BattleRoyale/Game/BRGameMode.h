#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/BRTypes.h"
#include "BRGameMode.generated.h"

class ABRCharacter;
class ABRGameState;
class ABRPlayerController;
class ABRArenaGenerator;
class ABRZone;

/**
 * Runs the match: Warmup -> InProgress -> Ended -> back to Warmup.
 *
 *  - Warmup: humans spawn on the ground with a pistol and damage is off. When the countdown ends
 *    (and at least MinHumanPlayersToStart are connected), empty seats fill with bots, loot is
 *    spawned and everyone is dropped from the sky at a random spot.
 *  - InProgress: the zone runs through ZonePhases. No respawns; the dead spectate.
 *  - Ended: last one standing wins. After PostMatchDuration the match resets in place.
 *
 * All the values marked Config can be changed in Config/DefaultGame.ini.
 */
UCLASS(Config = Game)
class BATTLEROYALE_API ABRGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABRGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Called by ABRCharacter::Die on the server. Killer is null for zone deaths. */
	void OnCharacterKilled(ABRCharacter* Victim, AController* Killer, bool bHeadshot, const FString& WeaponLabel);

	bool IsDamageEnabled() const;

	/** Point a dead or late-joining player's camera at the next living player. */
	void SpectateNext(ABRPlayerController* PC);

	/** Total players per match; empty seats are filled with bots. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Match")
	int32 MinPlayers = 16;

	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Match")
	bool bFillWithBots = true;

	/** The warmup countdown holds until this many humans are connected. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Match")
	int32 MinHumanPlayersToStart = 1;

	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Match")
	float WarmupDuration = 15.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Match")
	float PostMatchDuration = 12.f;

	/** Half the width of the square play area, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Map")
	float MapHalfExtent = 20000.f;

	/** Height players are dropped from at match start. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Map")
	float DropHeight = 12000.f;

	/** Spawn an ABRArenaGenerator if the level has none. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Map")
	bool bAutoGenerateArena = true;

	/** Map seed. 0 = a new random map each time the level loads. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Map")
	int32 ArenaSeed = 0;

	/** Chance each generated loot spot gets an item. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Loot")
	float LootSpawnChance = 0.85f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "BR|Zone")
	TArray<FBRZonePhase> ZonePhases;

protected:
	void StartMatch();
	void EndMatch(APlayerState* Winner);
	void ResetToWarmup();
	void SpawnBots(int32 Count);
	void SpawnLoot();
	void LaunchIntoSky(AController* Controller);
	void CheckForWinner();
	void SpectateBest(ABRPlayerController* PC, AActor* Preferred);
	void RetargetSpectators(AActor* DeadTarget, AActor* Preferred);
	void GiveWarmupLoadout(ABRCharacter* Character) const;
	FTransform FindGroundSpawn();
	FVector RandomPointInMap(float Fraction);
	EBRWeaponType RollWeapon();
	float GetServerTime() const;
	ABRGameState* GetBRGameState() const;

	UPROPERTY(Transient)
	TObjectPtr<ABRArenaGenerator> Arena;

	UPROPERTY(Transient)
	TObjectPtr<ABRZone> Zone;

private:
	int32 BotCounter = 0;
	FRandomStream Rng;
	FTimerHandle ResetTimerHandle;
};
