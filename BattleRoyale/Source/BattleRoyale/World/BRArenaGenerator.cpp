#include "World/BRArenaGenerator.h"
#include "Game/BRTypes.h"
#include "BattleRoyale.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float WallThickness = 30.f;
	constexpr float WallHeight = 420.f;
	constexpr float DoorWidth = 220.f;
	constexpr float DoorHeight = 270.f;
	constexpr float WindowWidth = 180.f;
	constexpr float WindowBottom = 110.f;
	constexpr float WindowTop = 220.f;
	constexpr float LootHeight = 45.f;

	FBox2D MakeBox(const FVector2D& Center, float HalfX, float HalfY)
	{
		return FBox2D(FVector2D(Center.X - HalfX, Center.Y - HalfY), FVector2D(Center.X + HalfX, Center.Y + HalfY));
	}
}

ABRArenaGenerator::ABRArenaGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetCanBeDamaged(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(BRAssets::CubePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(BRAssets::SpherePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(BRAssets::CylinderPath);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(BRAssets::BaseMaterialPath);
	CubeMesh = CubeFinder.Object;
	SphereMesh = SphereFinder.Object;
	CylinderMesh = CylinderFinder.Object;
	BaseMaterial = MaterialFinder.Object;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	GroundISM = CreateInstancedComponent(TEXT("Ground"), CubeMesh, false);
	WallISM = CreateInstancedComponent(TEXT("Walls"), CubeMesh, true);
	RoofISM = CreateInstancedComponent(TEXT("Roofs"), CubeMesh, true);
	RockISM = CreateInstancedComponent(TEXT("Rocks"), CubeMesh, true);
	CrateISM = CreateInstancedComponent(TEXT("Crates"), CubeMesh, true);
	TrunkISM = CreateInstancedComponent(TEXT("Trunks"), CylinderMesh, true);
	CanopyISM = CreateInstancedComponent(TEXT("Canopies"), SphereMesh, true);
	BorderISM = CreateInstancedComponent(TEXT("Border"), CubeMesh, false);
}

UInstancedStaticMeshComponent* ABRArenaGenerator::CreateInstancedComponent(const TCHAR* Name, UStaticMesh* Mesh, bool bCastShadow)
{
	UInstancedStaticMeshComponent* Component = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
	Component->SetupAttachment(GetRootComponent());
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Component->SetCastShadow(bCastShadow);
	Component->SetCanEverAffectNavigation(false);
	return Component;
}

void ABRArenaGenerator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRArenaGenerator, Config);
}

void ABRArenaGenerator::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		// Placed by hand in a level without the BR game mode: build with a random seed.
		if (!bBuilt)
		{
			InitArena(FMath::RandRange(1, 1000000000), Config.HalfExtent);
		}
	}
	else if (Config.Seed != 0)
	{
		Build();
	}
}

void ABRArenaGenerator::InitArena(int32 InSeed, float InHalfExtent)
{
	if (!HasAuthority() || bBuilt)
	{
		return;
	}
	Config.Seed = InSeed != 0 ? InSeed : 1;
	Config.HalfExtent = FMath::Max(4000.f, InHalfExtent);
	Build();
	ForceNetUpdate();
}

void ABRArenaGenerator::OnRep_Config()
{
	if (HasActorBegunPlay())
	{
		Build();
	}
}

bool ABRArenaGenerator::IsAreaFree(const FBox2D& Box) const
{
	for (const FBox2D& Other : Occupied)
	{
		if (Box.Intersect(Other))
		{
			return false;
		}
	}
	return true;
}

void ABRArenaGenerator::AddBox(TArray<FTransform>& Out, const FVector& Center, const FVector& Size, const FRotator& Rotation) const
{
	// Engine cube is 100 units on each side, centred on its origin.
	Out.Add(FTransform(Rotation, Center, Size / 100.f));
}

void ABRArenaGenerator::FinishInstances(UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Transforms, const FLinearColor& Color)
{
	if (!Component)
	{
		return;
	}
	if (Transforms.Num() > 0)
	{
		Component->AddInstances(Transforms, false);
	}
	if (BaseMaterial)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		Mid->SetVectorParameterValue(BRAssets::ColorParam, Color);
		Component->SetMaterial(0, Mid);
	}
}

void ABRArenaGenerator::Build()
{
	if (bBuilt || Config.Seed == 0)
	{
		return;
	}
	bBuilt = true;

	// Everything below must draw from Rng in the same order on every machine.
	FRandomStream Rng(Config.Seed);
	const float HalfExtent = Config.HalfExtent;

	LootSpots.Reset();
	Occupied.Reset();
	WallTransforms.Reset();
	RoofTransforms.Reset();

	TArray<FTransform> GroundT;
	TArray<FTransform> BorderT;
	TArray<FTransform> RockT;
	TArray<FTransform> CrateT;
	TArray<FTransform> TrunkT;
	TArray<FTransform> CanopyT;

	// Ground (top surface at Z = 0), extending past the border walls.
	AddBox(GroundT, FVector(0.f, 0.f, -50.f), FVector(HalfExtent * 2.f + 6000.f, HalfExtent * 2.f + 6000.f, 100.f));

	// Border walls.
	{
		// Taller than the drop height so nobody can glide off the map.
		const float H = 20000.f;
		const float T = 200.f;
		const float Len = HalfExtent * 2.f + T * 2.f;
		AddBox(BorderT, FVector(HalfExtent + T * 0.5f, 0.f, H * 0.5f), FVector(T, Len, H));
		AddBox(BorderT, FVector(-HalfExtent - T * 0.5f, 0.f, H * 0.5f), FVector(T, Len, H));
		AddBox(BorderT, FVector(0.f, HalfExtent + T * 0.5f, H * 0.5f), FVector(Len, T, H));
		AddBox(BorderT, FVector(0.f, -HalfExtent - T * 0.5f, H * 0.5f), FVector(Len, T, H));
	}

	const float PlaceLimit = HalfExtent - 1200.f;

	// Buildings.
	{
		int32 Placed = 0;
		for (int32 Attempt = 0; Attempt < NumBuildings * 8 && Placed < NumBuildings; ++Attempt)
		{
			const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
			const float SizeX = Rng.FRandRange(700.f, 1500.f);
			const float SizeY = Rng.FRandRange(700.f, 1500.f);
			const FBox2D Footprint = MakeBox(Center, SizeX * 0.5f + 400.f, SizeY * 0.5f + 400.f);
			if (!IsAreaFree(Footprint))
			{
				continue;
			}
			Occupied.Add(Footprint);
			BuildBuilding(Rng, Center, SizeX, SizeY);
			++Placed;
		}
	}

	// Ramps: big tilted slabs to climb for height.
	for (int32 i = 0; i < NumRamps; ++i)
	{
		const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
		const float Yaw = Rng.FRandRange(0.f, 360.f);
		const FBox2D Footprint = MakeBox(Center, 800.f, 800.f);
		if (!IsAreaFree(Footprint))
		{
			continue;
		}
		Occupied.Add(Footprint);
		AddBox(RockT, FVector(Center.X, Center.Y, 0.f), FVector(1400.f, 700.f, 300.f), FRotator(14.f, Yaw, 0.f));
	}

	// Rocks.
	for (int32 i = 0; i < NumRocks; ++i)
	{
		const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
		const FVector Size(Rng.FRandRange(150.f, 600.f), Rng.FRandRange(150.f, 600.f), Rng.FRandRange(120.f, 450.f));
		const FRotator Rotation(Rng.FRandRange(-8.f, 8.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-8.f, 8.f));
		const float Radius = static_cast<float>(FMath::Max(Size.X, Size.Y)) * 0.6f;
		const FBox2D Footprint = MakeBox(Center, Radius + 100.f, Radius + 100.f);
		if (!IsAreaFree(Footprint))
		{
			continue;
		}
		Occupied.Add(MakeBox(Center, Radius, Radius));
		AddBox(RockT, FVector(Center.X, Center.Y, Size.Z * 0.3f), Size, Rotation);
	}

	// Crate stacks, each with loot beside it.
	for (int32 i = 0; i < NumCrateStacks; ++i)
	{
		const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
		const FBox2D Footprint = MakeBox(Center, 250.f, 250.f);
		if (!IsAreaFree(Footprint))
		{
			continue;
		}
		Occupied.Add(Footprint);

		const float Crate = 120.f;
		const int32 Count = Rng.RandRange(1, 4);
		for (int32 c = 0; c < Count; ++c)
		{
			const float OffX = (c % 2) * Crate;
			const float OffY = (c / 2) * Crate;
			AddBox(CrateT, FVector(Center.X + OffX, Center.Y + OffY, Crate * 0.5f), FVector(Crate - 4.f), FRotator(0.f, Rng.FRandRange(-6.f, 6.f), 0.f));
		}
		if (Count >= 3 && Rng.FRand() < 0.5f)
		{
			AddBox(CrateT, FVector(Center.X + Crate * 0.5f, Center.Y + Crate * 0.5f, Crate * 1.5f), FVector(Crate - 4.f), FRotator(0.f, Rng.FRandRange(0.f, 90.f), 0.f));
		}
		LootSpots.Add(FVector(Center.X - 160.f, Center.Y + Crate * 0.5f, LootHeight));
	}

	// Trees.
	for (int32 i = 0; i < NumTrees; ++i)
	{
		const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
		const float CanopyScale = Rng.FRandRange(3.f, 4.5f);
		const FBox2D Footprint = MakeBox(Center, 120.f, 120.f);
		if (!IsAreaFree(Footprint))
		{
			continue;
		}
		Occupied.Add(Footprint);
		TrunkT.Add(FTransform(FRotator::ZeroRotator, FVector(Center.X, Center.Y, 250.f), FVector(0.45f, 0.45f, 5.f)));
		CanopyT.Add(FTransform(FRotator::ZeroRotator, FVector(Center.X, Center.Y, 450.f + CanopyScale * 45.f), FVector(CanopyScale)));
	}

	// Loot out in the open.
	for (int32 i = 0; i < NumOpenLootSpots; ++i)
	{
		const FVector2D Center(Rng.FRandRange(-PlaceLimit, PlaceLimit), Rng.FRandRange(-PlaceLimit, PlaceLimit));
		if (IsAreaFree(MakeBox(Center, 60.f, 60.f)))
		{
			LootSpots.Add(FVector(Center.X, Center.Y, LootHeight));
		}
	}

	FinishInstances(GroundISM, GroundT, FLinearColor(0.16f, 0.32f, 0.11f));
	FinishInstances(BorderISM, BorderT, FLinearColor(0.12f, 0.12f, 0.14f));
	FinishInstances(WallISM, WallTransforms, FLinearColor(0.72f, 0.66f, 0.55f));
	FinishInstances(RoofISM, RoofTransforms, FLinearColor(0.45f, 0.16f, 0.12f));
	FinishInstances(RockISM, RockT, FLinearColor(0.38f, 0.38f, 0.36f));
	FinishInstances(CrateISM, CrateT, FLinearColor(0.55f, 0.38f, 0.18f));
	FinishInstances(TrunkISM, TrunkT, FLinearColor(0.3f, 0.2f, 0.1f));
	FinishInstances(CanopyISM, CanopyT, FLinearColor(0.1f, 0.3f, 0.08f));

	WallTransforms.Empty();
	RoofTransforms.Empty();

	BuildLighting();

	UE_LOG(LogBR, Log, TEXT("Arena built: seed %d, %d loot spots."), Config.Seed, LootSpots.Num());
}

void ABRArenaGenerator::BuildBuilding(FRandomStream& Rng, const FVector2D& Center, float SizeX, float SizeY)
{
	const float T = WallThickness;
	const int32 DoorSide = Rng.RandRange(0, 3);
	const int32 SecondDoorSide = Rng.FRand() < 0.4f ? (DoorSide + 2) % 4 : -1;

	for (int32 Side = 0; Side < 4; ++Side)
	{
		// Sides 0/1 run along X (north/south), sides 2/3 run along Y and fit between them.
		const bool bAlongX = Side < 2;
		const float Length = bAlongX ? SizeX : SizeY - 2.f * T;
		FVector2D WallCenter;
		switch (Side)
		{
		case 0: WallCenter = FVector2D(Center.X, Center.Y + SizeY * 0.5f - T * 0.5f); break;
		case 1: WallCenter = FVector2D(Center.X, Center.Y - SizeY * 0.5f + T * 0.5f); break;
		case 2: WallCenter = FVector2D(Center.X + SizeX * 0.5f - T * 0.5f, Center.Y); break;
		default: WallCenter = FVector2D(Center.X - SizeX * 0.5f + T * 0.5f, Center.Y); break;
		}

		const float MaxOffset = FMath::Max(0.f, Length * 0.5f - 160.f);
		const float Offset = Rng.FRandRange(-MaxOffset, MaxOffset);
		const float WindowRoll = Rng.FRand();

		if (Side == DoorSide || Side == SecondDoorSide)
		{
			AddWallWithOpening(WallCenter, bAlongX, Length, T, WallHeight, true, Offset, DoorWidth, 0.f, DoorHeight);
		}
		else if (WindowRoll < 0.6f)
		{
			AddWallWithOpening(WallCenter, bAlongX, Length, T, WallHeight, true, Offset, WindowWidth, WindowBottom, WindowTop);
		}
		else
		{
			AddWallWithOpening(WallCenter, bAlongX, Length, T, WallHeight, false, 0.f, 0.f, 0.f, 0.f);
		}
	}

	// Roof.
	AddBox(RoofTransforms, FVector(Center.X, Center.Y, WallHeight + 15.f), FVector(SizeX + 40.f, SizeY + 40.f, 30.f));

	// Loot inside.
	const int32 LootCount = Rng.RandRange(2, 4);
	for (int32 i = 0; i < LootCount; ++i)
	{
		const float X = Center.X + Rng.FRandRange(-SizeX * 0.5f + 100.f, SizeX * 0.5f - 100.f);
		const float Y = Center.Y + Rng.FRandRange(-SizeY * 0.5f + 100.f, SizeY * 0.5f - 100.f);
		LootSpots.Add(FVector(X, Y, LootHeight));
	}
}

void ABRArenaGenerator::AddWallWithOpening(const FVector2D& WallCenter, bool bAlongX, float Length, float Thickness, float Height,
	bool bHasOpening, float OpeningOffset, float OpeningWidth, float OpeningBottom, float OpeningTop)
{
	auto Segment = [&](float A0, float A1, float Z0, float Z1)
	{
		if (A1 - A0 < 1.f || Z1 - Z0 < 1.f)
		{
			return;
		}
		const float Mid = (A0 + A1) * 0.5f;
		const float Len = A1 - A0;
		const float ZMid = (Z0 + Z1) * 0.5f;
		const FVector BoxCenter = bAlongX
			? FVector(WallCenter.X + Mid, WallCenter.Y, ZMid)
			: FVector(WallCenter.X, WallCenter.Y + Mid, ZMid);
		const FVector BoxSize = bAlongX ? FVector(Len, Thickness, Z1 - Z0) : FVector(Thickness, Len, Z1 - Z0);
		AddBox(WallTransforms, BoxCenter, BoxSize);
	};

	const float Half = Length * 0.5f;
	if (!bHasOpening)
	{
		Segment(-Half, Half, 0.f, Height);
		return;
	}

	const float O0 = OpeningOffset - OpeningWidth * 0.5f;
	const float O1 = OpeningOffset + OpeningWidth * 0.5f;
	Segment(-Half, O0, 0.f, Height);
	Segment(O1, Half, 0.f, Height);
	Segment(O0, O1, 0.f, OpeningBottom);
	Segment(O0, O1, OpeningTop, Height);
}

void ABRArenaGenerator::BuildLighting()
{
	if (!bSpawnLighting)
	{
		return;
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		// The level brings its own lighting.
		return;
	}

	USceneComponent* Root = GetRootComponent();

	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this, TEXT("Sun"));
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetupAttachment(Root);
	Sun->SetRelativeRotation(FRotator(-40.f, 35.f, 0.f));
	Sun->SetIntensity(10.f);
	Sun->SetAtmosphereSunLight(true);
	Sun->RegisterComponent();

	USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(this, TEXT("SkyAtmosphere"));
	Atmosphere->SetupAttachment(Root);
	Atmosphere->RegisterComponent();

	USkyLightComponent* SkyLight = NewObject<USkyLightComponent>(this, TEXT("SkyLight"));
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->SetupAttachment(Root);
	SkyLight->RegisterComponent();

	UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this, TEXT("HeightFog"));
	Fog->SetupAttachment(Root);
	Fog->SetFogDensity(0.008f);
	Fog->RegisterComponent();
}
