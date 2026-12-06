#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BRPlayerController.generated.h"

class UBRInputActions;

UCLASS()
class BATTLEROYALE_API ABRPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABRPlayerController();

	/** Local controllers only. Builds the input actions on first use and registers the mapping context. */
	UBRInputActions* GetInputActions();

	/** Server: who this (dead or late-joining) player is watching. */
	void SetSpectateTarget(AActor* NewTarget);
	AActor* GetSpectateTarget() const { return SpectateTarget.Get(); }

	UFUNCTION(Server, Reliable)
	void ServerSpectateNext();

	/** Mouse/stick sensitivity multiplier. Can be set under [/Script/BattleRoyale.BRPlayerController] in DefaultGame.ini. */
	UPROPERTY(EditAnywhere, Config, Category = "BR|Input")
	float LookSensitivity = 1.f;

	/** Look sensitivity multiplier while aiming down sights. */
	UPROPERTY(EditAnywhere, Config, Category = "BR|Input")
	float AimSensitivityScale = 0.6f;

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	void OnSpectateNextPressed();
	void AddMappingContext();

	UPROPERTY(Transient)
	TObjectPtr<UBRInputActions> InputActions;

	TWeakObjectPtr<AActor> SpectateTarget;
};
