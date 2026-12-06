#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BRTracer.generated.h"

class UStaticMeshComponent;

/** Short-lived, client-local bullet tracer and impact puff. Never replicated. */
UCLASS(NotPlaceable)
class BATTLEROYALE_API ABRTracer : public AActor
{
	GENERATED_BODY()

public:
	ABRTracer();

	static void SpawnTracer(UWorld* World, const FVector& Start, const FVector& End, bool bImpact);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Tracer")
	TObjectPtr<UStaticMeshComponent> Beam;

	UPROPERTY(VisibleAnywhere, Category = "Tracer")
	TObjectPtr<UStaticMeshComponent> Impact;

	float Age = 0.f;
	float BeamLength = 0.f;
	static constexpr float Lifetime = 0.08f;
};
