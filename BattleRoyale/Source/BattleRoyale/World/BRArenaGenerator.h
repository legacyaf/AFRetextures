#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BRArenaGenerator.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

USTRUCT()
struct FBRArenaConfig
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Seed = 0;

	UPROPERTY()
	float HalfExtent = 20000.f;
};

/**
 * Builds a whole play space from engine cubes, spheres and cylinders: ground, enterable buildings,
 * rocks and ramps, trees, crate stacks, border walls, and (if the level has none) a sun, sky and fog.
 *
 * Only the seed and size replicate. Every machine builds the same map from them, so a map of
 * thousands of pieces costs one tiny packet. Uses instanced meshes, a few draw calls per piece type.
 *
 * The game mode spawns one if the level has none. To use your own level instead, set
 * bAutoGenerateArena=False in DefaultGame.ini and place ABRLootSpot actors for loot.
 */
UCLASS()
class BATTLEROYALE_API ABRArenaGenerator : public AActor
{
	GENERATED_BODY()

public:
	ABRArenaGenerator();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Sets the seed and size, then builds. */
	void InitArena(int32 InSeed, float InHalfExtent);

	float GetHalfExtent() const { return Config.HalfExtent; }
	/** Server only. Floor positions where loot can spawn. */
	const TArray<FVector>& GetLootSpots() const { return LootSpots; }

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumBuildings = 45;

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumRocks = 170;

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumRamps = 18;

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumTrees = 260;

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumCrateStacks = 70;

	UPROPERTY(EditAnywhere, Category = "Arena")
	int32 NumOpenLootSpots = 70;

	/** Add a sun, sky atmosphere, sky light and fog if the level has no directional light. */
	UPROPERTY(EditAnywhere, Category = "Arena")
	bool bSpawnLighting = true;

protected:
	UFUNCTION()
	void OnRep_Config();

	void Build();
	void BuildLighting();
	void BuildBuilding(FRandomStream& Rng, const FVector2D& Center, float SizeX, float SizeY);
	void AddWallWithOpening(const FVector2D& WallCenter, bool bAlongX, float Length, float Thickness, float Height,
		bool bHasOpening, float OpeningOffset, float OpeningWidth, float OpeningBottom, float OpeningTop);
	void AddBox(TArray<FTransform>& Out, const FVector& Center, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator) const;
	bool IsAreaFree(const FBox2D& Box) const;
	void FinishInstances(UInstancedStaticMeshComponent* Component, const TArray<FTransform>& Transforms, const FLinearColor& Color);
	UInstancedStaticMeshComponent* CreateInstancedComponent(const TCHAR* Name, UStaticMesh* Mesh, bool bCastShadow);

	UPROPERTY(ReplicatedUsing = OnRep_Config)
	FBRArenaConfig Config;

	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> GroundISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> WallISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> RoofISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> RockISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> CrateISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> TrunkISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> CanopyISM;
	UPROPERTY(VisibleAnywhere, Category = "Arena") TObjectPtr<UInstancedStaticMeshComponent> BorderISM;

	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;

private:
	bool bBuilt = false;
	TArray<FVector> LootSpots;
	TArray<FBox2D> Occupied;

	// Gathered during Build, then pushed into the instanced components in one go.
	TArray<FTransform> WallTransforms;
	TArray<FTransform> RoofTransforms;
};
