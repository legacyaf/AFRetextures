#include "Weapons/BRTracer.h"
#include "Game/BRTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ABRTracer::ABRTracer()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetCanBeDamaged(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(BRAssets::CylinderPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(BRAssets::SpherePath);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Root);
	Beam->SetStaticMesh(CylinderFinder.Object);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);

	Impact = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Impact"));
	Impact->SetupAttachment(Root);
	Impact->SetStaticMesh(SphereFinder.Object);
	Impact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Impact->SetCastShadow(false);
	Impact->SetRelativeScale3D(FVector(0.12f));
}

void ABRTracer::SpawnTracer(UWorld* World, const FVector& Start, const FVector& End, bool bImpact)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FVector Delta = End - Start;
	const float Length = static_cast<float>(Delta.Size());
	if (Length < 1.f)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABRTracer* Tracer = World->SpawnActor<ABRTracer>(ABRTracer::StaticClass(), FTransform(End), Params);
	if (!Tracer)
	{
		return;
	}

	// Cylinder mesh is 100 units tall along Z, centred on its origin.
	const FVector Mid = Start + Delta * 0.5f;
	Tracer->BeamLength = Length;
	Tracer->Beam->SetWorldLocationAndRotation(Mid, FRotationMatrix::MakeFromZ(Delta).Rotator());
	Tracer->Beam->SetWorldScale3D(FVector(0.015f, 0.015f, Length / 100.f));
	if (UMaterialInstanceDynamic* Mid1 = Tracer->Beam->CreateAndSetMaterialInstanceDynamic(0))
	{
		Mid1->SetVectorParameterValue(BRAssets::ColorParam, FLinearColor(1.f, 0.85f, 0.3f));
	}

	Tracer->Impact->SetVisibility(bImpact);
	Tracer->Impact->SetWorldLocation(End);
}

void ABRTracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Age += DeltaSeconds;
	if (Age >= Lifetime)
	{
		Destroy();
		return;
	}

	// Thin the beam out as it fades.
	const float Alpha = 1.f - Age / Lifetime;
	Beam->SetWorldScale3D(FVector(0.015f * Alpha + 0.002f, 0.015f * Alpha + 0.002f, BeamLength / 100.f));
	Impact->SetWorldScale3D(FVector(0.12f * Alpha + 0.02f));
}
