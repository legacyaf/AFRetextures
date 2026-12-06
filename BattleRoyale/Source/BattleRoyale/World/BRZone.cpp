#include "World/BRZone.h"
#include "Player/BRCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ABRZone::ABRZone()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetCanBeDamaged(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(BRAssets::CylinderPath);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall"));
	Wall->SetupAttachment(Root);
	Wall->SetStaticMesh(CylinderFinder.Object);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wall->SetCastShadow(false);
	Wall->SetVisibility(false);
}

void ABRZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRZone, bActive);
	DOREPLIFETIME(ABRZone, bShrinking);
	DOREPLIFETIME(ABRZone, PhaseIndex);
	DOREPLIFETIME(ABRZone, NumPhases);
	DOREPLIFETIME(ABRZone, StartCenter);
	DOREPLIFETIME(ABRZone, StartRadius);
	DOREPLIFETIME(ABRZone, TargetCenter);
	DOREPLIFETIME(ABRZone, TargetRadius);
	DOREPLIFETIME(ABRZone, StageStartTime);
	DOREPLIFETIME(ABRZone, StageEndTime);
	DOREPLIFETIME(ABRZone, DamagePerSecond);
}

void ABRZone::BeginPlay()
{
	Super::BeginPlay();
	if (WallMaterial)
	{
		Wall->SetMaterial(0, WallMaterial);
	}
}

float ABRZone::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : World->GetTimeSeconds();
}

float ABRZone::GetStageAlpha() const
{
	if (!bShrinking)
	{
		return 0.f;
	}
	const float Duration = FMath::Max(0.01f, StageEndTime - StageStartTime);
	return FMath::Clamp((GetServerTime() - StageStartTime) / Duration, 0.f, 1.f);
}

FVector ABRZone::GetCurrentCenter() const
{
	return FMath::Lerp(StartCenter, TargetCenter, static_cast<double>(GetStageAlpha()));
}

float ABRZone::GetCurrentRadius() const
{
	return FMath::Lerp(StartRadius, TargetRadius, GetStageAlpha());
}

float ABRZone::GetStageTimeRemaining() const
{
	return bActive ? FMath::Max(0.f, StageEndTime - GetServerTime()) : 0.f;
}

bool ABRZone::IsInsideCurrent(const FVector& Location) const
{
	return !bActive || FVector::Dist2D(Location, GetCurrentCenter()) <= GetCurrentRadius();
}

void ABRZone::StartZone(const FVector& InCenter, float InInitialRadius, const TArray<FBRZonePhase>& InPhases, float InMapHalfExtent, int32 Seed)
{
	if (!HasAuthority() || InPhases.Num() == 0)
	{
		return;
	}

	Phases = InPhases;
	NumPhases = Phases.Num();
	MapHalfExtent = InMapHalfExtent;
	Rng.Initialize(Seed);

	bActive = true;
	PhaseIndex = 0;
	StartCenter = FVector(InCenter.X, InCenter.Y, 0.0);
	StartRadius = InInitialRadius;
	BeginStage(false);
}

void ABRZone::StopZone()
{
	if (!HasAuthority())
	{
		return;
	}
	// Freeze the circle where it is.
	StartCenter = GetCurrentCenter();
	StartRadius = GetCurrentRadius();
	TargetCenter = StartCenter;
	TargetRadius = StartRadius;
	bShrinking = false;
	bActive = false;
	DamagePerSecond = 0.f;
}

void ABRZone::BeginStage(bool bStartShrinking)
{
	const FBRZonePhase& Phase = Phases[PhaseIndex];
	const float Now = GetServerTime();
	DamagePerSecond = Phase.DamagePerSecond;

	if (bStartShrinking)
	{
		bShrinking = true;
		StageStartTime = Now;
		StageEndTime = Now + FMath::Max(1.f, Phase.ShrinkTime);
		return;
	}

	// Waiting stage: choose where the circle will close to.
	bShrinking = false;
	TargetRadius = FMath::Max(0.f, Phase.TargetRadiusFraction * MapHalfExtent);

	const float MaxOffset = FMath::Max(0.f, StartRadius - TargetRadius);
	const float Angle = Rng.FRandRange(0.f, 2.f * PI);
	const float Dist = MaxOffset * FMath::Sqrt(Rng.FRand());
	FVector NewCenter = StartCenter + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.f);

	// Keep the next circle on the map.
	const double Limit = FMath::Max(0.0, static_cast<double>(MapHalfExtent - TargetRadius * 0.5f));
	NewCenter.X = FMath::Clamp(NewCenter.X, -Limit, Limit);
	NewCenter.Y = FMath::Clamp(NewCenter.Y, -Limit, Limit);
	TargetCenter = NewCenter;

	StageStartTime = Now;
	StageEndTime = Now + FMath::Max(1.f, Phase.WaitTime);
}

void ABRZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority() && bActive)
	{
		if (GetServerTime() >= StageEndTime)
		{
			if (!bShrinking)
			{
				BeginStage(true);
			}
			else if (PhaseIndex + 1 < Phases.Num())
			{
				StartCenter = TargetCenter;
				StartRadius = TargetRadius;
				++PhaseIndex;
				BeginStage(false);
			}
			else
			{
				// Final circle reached: hold it and keep hurting anyone outside.
				StartCenter = TargetCenter;
				StartRadius = TargetRadius;
				bShrinking = false;
				StageEndTime = GetServerTime() + 3600.f;
			}
		}

		DamageTimer += DeltaSeconds;
		if (DamageTimer >= 1.f)
		{
			DamageTimer -= 1.f;
			ApplyZoneDamage();
		}
	}

	UpdateWallVisual();
}

void ABRZone::ApplyZoneDamage()
{
	if (DamagePerSecond <= 0.f)
	{
		return;
	}

	TArray<ABRCharacter*> Victims;
	for (TActorIterator<ABRCharacter> It(GetWorld()); It; ++It)
	{
		ABRCharacter* Character = *It;
		if (!Character->IsDead() && !Character->IsSkydiving() && !IsInsideCurrent(Character->GetActorLocation()))
		{
			Victims.Add(Character);
		}
	}

	// Damage after iterating: a death can spawn and destroy actors.
	for (ABRCharacter* Character : Victims)
	{
		UGameplayStatics::ApplyDamage(Character, DamagePerSecond, nullptr, this, UBRZoneDamageType::StaticClass());
	}
}

void ABRZone::UpdateWallVisual()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const bool bShow = bActive || StartRadius > 0.f;
	const FVector Center = GetCurrentCenter();
	const float Radius = GetCurrentRadius();

	if (WallMaterial)
	{
		Wall->SetVisibility(bShow);
		if (bShow)
		{
			// The cylinder mesh is 100 units wide and tall.
			Wall->SetWorldLocation(FVector(Center.X, Center.Y, WallHeight * 0.5f - 500.f));
			Wall->SetWorldScale3D(FVector(Radius / 50.f, Radius / 50.f, WallHeight / 100.f));
		}
		return;
	}

#if ENABLE_DRAW_DEBUG
	if (!bShow || Radius < 1.f)
	{
		return;
	}

	UWorld* World = GetWorld();
	const FColor WallColor(60, 140, 255);
	const int32 Segments = 128;
	const float Heights[] = { 20.f, 400.f, 1200.f, 2500.f, 4500.f };
	for (const float Z : Heights)
	{
		DrawDebugCircle(World, FVector(Center.X, Center.Y, Z), Radius, Segments, WallColor, false, -1.f, 0, 12.f,
			FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), false);
	}
	for (int32 i = 0; i < 48; ++i)
	{
		const float Angle = (2.f * PI * i) / 48.f;
		const FVector Base(Center.X + FMath::Cos(Angle) * Radius, Center.Y + FMath::Sin(Angle) * Radius, 0.f);
		DrawDebugLine(World, Base, Base + FVector(0.f, 0.f, 4500.f), WallColor, false, -1.f, 0, 8.f);
	}

	// Where the next circle will be.
	if (bActive && TargetRadius > 1.f)
	{
		DrawDebugCircle(World, FVector(TargetCenter.X, TargetCenter.Y, 30.f), TargetRadius, Segments, FColor::White, false, -1.f, 0, 8.f,
			FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), false);
	}
#endif
}
