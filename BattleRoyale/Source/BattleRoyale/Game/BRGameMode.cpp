#include "Game/BRGameMode.h"
#include "Game/BRGameState.h"
#include "Game/BRPlayerState.h"
#include "Game/BRPlayerController.h"
#include "Player/BRCharacter.h"
#include "Weapons/BRWeaponComponent.h"
#include "World/BRArenaGenerator.h"
#include "World/BRLootSpot.h"
#include "World/BRPickup.h"
#include "World/BRZone.h"
#include "AI/BRAIController.h"
#include "UI/BRHUD.h"
#include "BattleRoyale.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
	const TCHAR* BotNames[] = {
		TEXT("Ash"), TEXT("Blaze"), TEXT("Cobalt"), TEXT("Dusk"), TEXT("Ember"), TEXT("Flint"), TEXT("Gale"),
		TEXT("Haze"), TEXT("Iris"), TEXT("Jinx"), TEXT("Koda"), TEXT("Lynx"), TEXT("Mako"), TEXT("Nova"),
		TEXT("Onyx"), TEXT("Pike"), TEXT("Quill"), TEXT("Rook"), TEXT("Sable"), TEXT("Talon"), TEXT("Umber"),
		TEXT("Vex"), TEXT("Wren"), TEXT("Xeno"), TEXT("Yuma"), TEXT("Zest")
	};
}

ABRGameMode::ABRGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	DefaultPawnClass = ABRCharacter::StaticClass();
	PlayerControllerClass = ABRPlayerController::StaticClass();
	PlayerStateClass = ABRPlayerState::StaticClass();
	GameStateClass = ABRGameState::StaticClass();
	HUDClass = ABRHUD::StaticClass();
	bStartPlayersAsSpectators = false;

	// About nine minutes from drop to final circle. Radius is a fraction of MapHalfExtent.
	ZonePhases = {
		FBRZonePhase(75.f, 50.f, 0.60f, 1.f),
		FBRZonePhase(50.f, 40.f, 0.35f, 2.f),
		FBRZonePhase(40.f, 35.f, 0.20f, 4.f),
		FBRZonePhase(35.f, 30.f, 0.10f, 7.f),
		FBRZonePhase(25.f, 25.f, 0.04f, 10.f),
		FBRZonePhase(20.f, 20.f, 0.00f, 15.f),
	};
}

ABRGameState* ABRGameMode::GetBRGameState() const
{
	return GetGameState<ABRGameState>();
}

float ABRGameMode::GetServerTime() const
{
	return GetWorld()->GetTimeSeconds();
}

bool ABRGameMode::IsDamageEnabled() const
{
	const ABRGameState* GS = GetBRGameState();
	return GS && GS->MatchPhase == EBRMatchPhase::InProgress;
}

// --- Setup ---------------------------------------------------------------------------------------

void ABRGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	Rng.Initialize(ArenaSeed != 0 ? ArenaSeed : FMath::Rand());

	for (TActorIterator<ABRArenaGenerator> It(GetWorld()); It; ++It)
	{
		Arena = *It;
		break;
	}

	if (!Arena && bAutoGenerateArena)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Arena = GetWorld()->SpawnActor<ABRArenaGenerator>(ABRArenaGenerator::StaticClass(), FTransform::Identity, Params);
	}

	// Build now, before anyone spawns, so there is ground to stand on.
	if (Arena)
	{
		Arena->InitArena(Rng.RandRange(1, 1000000000), MapHalfExtent);
	}
}

void ABRGameMode::StartPlay()
{
	Super::StartPlay();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Zone = GetWorld()->SpawnActor<ABRZone>(ABRZone::StaticClass(), FTransform::Identity, Params);

	if (ABRGameState* GS = GetBRGameState())
	{
		GS->Zone = Zone;
		GS->MapHalfExtent = Arena ? Arena->GetHalfExtent() : MapHalfExtent;
		GS->MatchPhase = EBRMatchPhase::Warmup;
		GS->PhaseEndTime = GetServerTime() + WarmupDuration;
	}
}

// --- Match flow ----------------------------------------------------------------------------------

void ABRGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ABRGameState* GS = GetBRGameState();
	if (!GS || GS->MatchPhase != EBRMatchPhase::Warmup)
	{
		return;
	}

	if (GetNumPlayers() < MinHumanPlayersToStart)
	{
		// Hold the countdown until enough people are here.
		GS->PhaseEndTime = GetServerTime() + WarmupDuration;
	}
	else if (GetServerTime() >= GS->PhaseEndTime)
	{
		StartMatch();
	}
}

void ABRGameMode::StartMatch()
{
	ABRGameState* GS = GetBRGameState();
	GS->MatchPhase = EBRMatchPhase::InProgress;
	GS->WinnerName.Empty();

	// Fresh loot.
	TArray<ABRPickup*> OldPickups;
	for (TActorIterator<ABRPickup> It(GetWorld()); It; ++It)
	{
		OldPickups.Add(*It);
	}
	for (ABRPickup* Pickup : OldPickups)
	{
		Pickup->Destroy();
	}
	SpawnLoot();

	if (bFillWithBots)
	{
		SpawnBots(FMath::Max(0, MinPlayers - GetNumPlayers()));
	}

	TArray<AController*> Participants;
	for (TActorIterator<AController> It(GetWorld()); It; ++It)
	{
		AController* Controller = *It;
		const APlayerState* PS = Controller->PlayerState;
		if (PS && !PS->IsOnlyASpectator() && (Controller->IsA<APlayerController>() || Controller->IsA<ABRAIController>()))
		{
			Participants.Add(Controller);
		}
	}
	for (AController* Controller : Participants)
	{
		LaunchIntoSky(Controller);
	}

	GS->TotalPlayers = Participants.Num();
	GS->AliveCount = Participants.Num();

	if (Zone)
	{
		Zone->StartZone(FVector::ZeroVector, GS->MapHalfExtent * 1.45f, ZonePhases, GS->MapHalfExtent, Rng.RandRange(1, 1000000000));
	}

	UE_LOG(LogBR, Log, TEXT("Match started with %d players."), Participants.Num());
	CheckForWinner();
}

void ABRGameMode::LaunchIntoSky(AController* Controller)
{
	if (APawn* OldPawn = Controller->GetPawn())
	{
		Controller->UnPossess();
		OldPawn->Destroy();
	}

	FVector Location = RandomPointInMap(0.85f);
	Location.Z = DropHeight + Rng.FRandRange(0.f, 1500.f);
	const FRotator Rotation(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
	RestartPlayerAtTransform(Controller, FTransform(Rotation, Location));

	if (ABRCharacter* Character = Cast<ABRCharacter>(Controller->GetPawn()))
	{
		Character->SetSkydiving(true);
	}
	if (ABRPlayerState* PS = Controller->GetPlayerState<ABRPlayerState>())
	{
		PS->ResetForMatch();
	}
}

void ABRGameMode::OnCharacterKilled(ABRCharacter* Victim, AController* Killer, bool bHeadshot, const FString& WeaponLabel)
{
	ABRGameState* GS = GetBRGameState();
	if (!GS || !Victim)
	{
		return;
	}

	ABRPlayerState* VictimPS = Victim->GetPlayerState<ABRPlayerState>();
	ABRPlayerState* KillerPS = Killer ? Killer->GetPlayerState<ABRPlayerState>() : nullptr;
	if (KillerPS == VictimPS)
	{
		KillerPS = nullptr;
	}

	if (VictimPS && VictimPS->IsAlive())
	{
		VictimPS->SetPlacement(GS->AliveCount);
		VictimPS->SetAlive(false);
		GS->AliveCount = FMath::Max(0, GS->AliveCount - 1);
	}
	if (KillerPS)
	{
		KillerPS->AddKill();
	}

	GS->MulticastKillFeed(KillerPS ? KillerPS->GetPlayerName() : FString(),
		VictimPS ? VictimPS->GetPlayerName() : FString(TEXT("Someone")), WeaponLabel, bHeadshot);

	APawn* KillerPawn = Killer ? Killer->GetPawn() : nullptr;
	if (AController* VictimController = Victim->GetController())
	{
		VictimController->UnPossess();
		if (ABRPlayerController* PC = Cast<ABRPlayerController>(VictimController))
		{
			SpectateBest(PC, KillerPawn);
		}
	}
	RetargetSpectators(Victim, KillerPawn);

	CheckForWinner();
}

void ABRGameMode::CheckForWinner()
{
	ABRGameState* GS = GetBRGameState();
	// A solo match (no bots, one human) runs until that player dies, for practice.
	const int32 EndAt = GS ? (GS->TotalPlayers > 1 ? 1 : 0) : 1;
	if (!GS || GS->MatchPhase != EBRMatchPhase::InProgress || GS->AliveCount > EndAt)
	{
		return;
	}

	APlayerState* Winner = nullptr;
	for (APlayerState* PS : GS->PlayerArray)
	{
		const ABRPlayerState* BRPS = Cast<ABRPlayerState>(PS);
		if (BRPS && BRPS->IsAlive())
		{
			Winner = PS;
			break;
		}
	}
	EndMatch(Winner);
}

void ABRGameMode::EndMatch(APlayerState* Winner)
{
	ABRGameState* GS = GetBRGameState();
	GS->MatchPhase = EBRMatchPhase::Ended;
	GS->WinnerName = Winner ? Winner->GetPlayerName() : FString();
	GS->PhaseEndTime = GetServerTime() + PostMatchDuration;

	if (ABRPlayerState* WinnerPS = Cast<ABRPlayerState>(Winner))
	{
		WinnerPS->SetPlacement(1);
	}
	if (Zone)
	{
		Zone->StopZone();
	}

	UE_LOG(LogBR, Log, TEXT("Match over. Winner: %s"), Winner ? *Winner->GetPlayerName() : TEXT("nobody"));
	GetWorldTimerManager().SetTimer(ResetTimerHandle, this, &ABRGameMode::ResetToWarmup, PostMatchDuration, false);
}

void ABRGameMode::ResetToWarmup()
{
	UWorld* World = GetWorld();

	// Clear the board: pawns, loot, bots.
	TArray<AActor*> ToDestroy;
	for (TActorIterator<ABRCharacter> It(World); It; ++It)
	{
		ToDestroy.Add(*It);
	}
	for (TActorIterator<ABRPickup> It(World); It; ++It)
	{
		ToDestroy.Add(*It);
	}
	for (TActorIterator<ABRAIController> It(World); It; ++It)
	{
		ToDestroy.Add(*It);
	}
	for (AActor* Actor : ToDestroy)
	{
		if (AController* Controller = Cast<AController>(Actor))
		{
			Controller->UnPossess();
		}
		Actor->Destroy();
	}

	if (Zone)
	{
		Zone->Destroy();
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Zone = World->SpawnActor<ABRZone>(ABRZone::StaticClass(), FTransform::Identity, Params);

	ABRGameState* GS = GetBRGameState();
	GS->Zone = Zone;
	GS->MatchPhase = EBRMatchPhase::Warmup;
	GS->PhaseEndTime = GetServerTime() + WarmupDuration;
	GS->AliveCount = 0;
	GS->TotalPlayers = 0;
	GS->WinnerName.Empty();

	for (TActorIterator<ABRPlayerController> It(World); It; ++It)
	{
		ABRPlayerController* PC = *It;
		if (ABRPlayerState* PS = PC->GetPlayerState<ABRPlayerState>())
		{
			PS->ResetForMatch();
			PS->SetAlive(false);
		}
		PC->SetSpectateTarget(nullptr);
		RestartPlayer(PC);
	}
}

// --- Players -------------------------------------------------------------------------------------

void ABRGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (ABRPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ABRPlayerState>() : nullptr)
	{
		PS->SetAlive(false);
	}
	// Calls RestartPlayer, which spawns in warmup or starts spectating.
	Super::PostLogin(NewPlayer);
}

void ABRGameMode::Logout(AController* Exiting)
{
	ABRGameState* GS = GetBRGameState();
	ABRPlayerState* PS = Exiting ? Exiting->GetPlayerState<ABRPlayerState>() : nullptr;
	if (GS && PS && PS->IsAlive() && GS->MatchPhase == EBRMatchPhase::InProgress)
	{
		PS->SetAlive(false);
		PS->SetPlacement(GS->AliveCount);
		GS->AliveCount = FMath::Max(0, GS->AliveCount - 1);
		GS->MulticastKillFeed(FString(), PS->GetPlayerName(), TEXT("left"), false);
		RetargetSpectators(Exiting->GetPawn(), nullptr);
		Super::Logout(Exiting);
		CheckForWinner();
		return;
	}
	Super::Logout(Exiting);
}

void ABRGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!IsValid(NewPlayer))
	{
		return;
	}

	const ABRGameState* GS = GetBRGameState();
	if (!GS || GS->MatchPhase == EBRMatchPhase::Warmup)
	{
		if (APawn* OldPawn = NewPlayer->GetPawn())
		{
			NewPlayer->UnPossess();
			OldPawn->Destroy();
		}
		RestartPlayerAtTransform(NewPlayer, FindGroundSpawn());
		GiveWarmupLoadout(Cast<ABRCharacter>(NewPlayer->GetPawn()));
		return;
	}

	// No respawns once the match is running.
	if (ABRPlayerController* PC = Cast<ABRPlayerController>(NewPlayer))
	{
		SpectateBest(PC, nullptr);
	}
}

void ABRGameMode::GiveWarmupLoadout(ABRCharacter* Character) const
{
	if (!Character)
	{
		return;
	}
	FBRWeaponSlot Replaced;
	Character->GetWeapons()->GiveWeapon(EBRWeaponType::Pistol, BRGameData::GetWeaponStats(EBRWeaponType::Pistol).MagSize, Replaced);
	Character->GetWeapons()->AddAmmo(EBRAmmoType::Light, 120);
}

void ABRGameMode::SpawnBots(int32 Count)
{
	const int32 NumNames = UE_ARRAY_COUNT(BotNames);
	for (int32 i = 0; i < Count; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABRAIController* Bot = GetWorld()->SpawnActor<ABRAIController>(ABRAIController::StaticClass(), FTransform::Identity, Params);
		if (!Bot)
		{
			continue;
		}
		if (ABRPlayerState* PS = Bot->GetPlayerState<ABRPlayerState>())
		{
			const FString Name = BotCounter < NumNames
				? FString(BotNames[BotCounter])
				: FString::Printf(TEXT("%s %d"), BotNames[BotCounter % NumNames], BotCounter / NumNames + 1);
			PS->SetPlayerName(Name + TEXT(" [bot]"));
			PS->SetBot(true);
		}
		++BotCounter;
	}
}

// --- Spectating ----------------------------------------------------------------------------------

void ABRGameMode::SpectateBest(ABRPlayerController* PC, AActor* Preferred)
{
	if (!PC)
	{
		return;
	}

	const ABRCharacter* PreferredCharacter = Cast<ABRCharacter>(Preferred);
	if (PreferredCharacter && !PreferredCharacter->IsDead())
	{
		PC->SetSpectateTarget(Preferred);
		return;
	}

	TArray<ABRCharacter*> Alive;
	for (TActorIterator<ABRCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			Alive.Add(*It);
		}
	}
	if (Alive.Num() > 0)
	{
		PC->SetSpectateTarget(Alive[Rng.RandRange(0, Alive.Num() - 1)]);
	}
}

void ABRGameMode::SpectateNext(ABRPlayerController* PC)
{
	if (!PC)
	{
		return;
	}

	TArray<ABRCharacter*> Alive;
	for (TActorIterator<ABRCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			Alive.Add(*It);
		}
	}
	if (Alive.Num() == 0)
	{
		return;
	}

	const int32 Current = Alive.IndexOfByKey(Cast<ABRCharacter>(PC->GetSpectateTarget()));
	PC->SetSpectateTarget(Alive[(Current + 1) % Alive.Num()]);
}

void ABRGameMode::RetargetSpectators(AActor* DeadTarget, AActor* Preferred)
{
	TWeakObjectPtr<AActor> WeakPreferred = Preferred;
	for (TActorIterator<ABRPlayerController> It(GetWorld()); It; ++It)
	{
		ABRPlayerController* PC = *It;
		if (PC->GetPawn() || PC->GetSpectateTarget() != DeadTarget)
		{
			continue;
		}

		// Give viewers a moment to see the kill before moving on.
		TWeakObjectPtr<ABRPlayerController> WeakPC = PC;
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakPC, WeakPreferred]()
		{
			if (ABRPlayerController* Viewer = WeakPC.Get())
			{
				if (!Viewer->GetPawn())
				{
					SpectateBest(Viewer, WeakPreferred.Get());
				}
			}
		}), 2.f, false);
	}
}

// --- Spawning helpers ----------------------------------------------------------------------------

FVector ABRGameMode::RandomPointInMap(float Fraction)
{
	const ABRGameState* GS = GetBRGameState();
	const float Half = (GS ? GS->MapHalfExtent : MapHalfExtent) * Fraction;
	return FVector(Rng.FRandRange(-Half, Half), Rng.FRandRange(-Half, Half), 0.f);
}

FTransform ABRGameMode::FindGroundSpawn()
{
	const FRotator Rotation(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
	FVector Point = FVector::ZeroVector;

	for (int32 Attempt = 0; Attempt < 16; ++Attempt)
	{
		Point = RandomPointInMap(0.7f);
		FHitResult Hit;
		const FVector Start(Point.X, Point.Y, 20000.f);
		const FVector End(Point.X, Point.Y, -2000.f);
		// Accept open ground only (not roofs, rocks or crates).
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility) && Hit.ImpactPoint.Z < 30.0)
		{
			return FTransform(Rotation, FVector(Hit.ImpactPoint) + FVector(0.f, 0.f, 110.f));
		}
	}
	return FTransform(Rotation, FVector(Point.X, Point.Y, 200.f));
}

EBRWeaponType ABRGameMode::RollWeapon()
{
	struct FWeight { EBRWeaponType Type; float Weight; };
	static const FWeight Table[] = {
		{ EBRWeaponType::Pistol, 30.f },
		{ EBRWeaponType::SMG, 25.f },
		{ EBRWeaponType::AssaultRifle, 22.f },
		{ EBRWeaponType::Shotgun, 15.f },
		{ EBRWeaponType::Sniper, 8.f },
	};

	float Total = 0.f;
	for (const FWeight& Entry : Table)
	{
		Total += Entry.Weight;
	}
	float Roll = Rng.FRandRange(0.f, Total);
	for (const FWeight& Entry : Table)
	{
		if (Roll < Entry.Weight)
		{
			return Entry.Type;
		}
		Roll -= Entry.Weight;
	}
	return EBRWeaponType::Pistol;
}

void ABRGameMode::SpawnLoot()
{
	UWorld* World = GetWorld();
	TArray<FVector> Spots;
	TArray<float> Chances;

	if (Arena)
	{
		for (const FVector& Spot : Arena->GetLootSpots())
		{
			Spots.Add(Spot);
			Chances.Add(LootSpawnChance);
		}
	}
	for (TActorIterator<ABRLootSpot> It(World); It; ++It)
	{
		Spots.Add(It->GetActorLocation());
		Chances.Add(It->SpawnChance);
	}

	int32 Spawned = 0;
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		if (Rng.FRand() > Chances[i])
		{
			continue;
		}

		const FVector& Spot = Spots[i];
		const float Roll = Rng.FRand();
		if (Roll < 0.4f)
		{
			const EBRWeaponType Weapon = RollWeapon();
			const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Weapon);
			ABRPickup::SpawnPickup(World, Spot, FBRPickupData::MakeWeapon(Weapon, Stats.MagSize));
			ABRPickup::SpawnPickup(World, Spot + FVector(55.f, 40.f, 0.f), FBRPickupData::MakeAmmo(Stats.AmmoType, BRGameData::GetAmmoBoxSize(Stats.AmmoType)));
			Spawned += 2;
		}
		else if (Roll < 0.7f)
		{
			const EBRAmmoType Ammo = static_cast<EBRAmmoType>(Rng.RandRange(0, static_cast<int32>(EBRAmmoType::Count) - 1));
			ABRPickup::SpawnPickup(World, Spot, FBRPickupData::MakeAmmo(Ammo, BRGameData::GetAmmoBoxSize(Ammo)));
			++Spawned;
		}
		else if (Roll < 0.85f)
		{
			ABRPickup::SpawnPickup(World, Spot, FBRPickupData::MakeHealth(50));
			++Spawned;
		}
		else
		{
			ABRPickup::SpawnPickup(World, Spot, FBRPickupData::MakeArmor(50));
			++Spawned;
		}
	}

	UE_LOG(LogBR, Log, TEXT("Spawned %d pickups at %d spots."), Spawned, Spots.Num());
}
