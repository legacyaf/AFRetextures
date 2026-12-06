#include "Game/BRPlayerController.h"
#include "Game/BRInput.h"
#include "Game/BRGameMode.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"

ABRPlayerController::ABRPlayerController()
{
}

void ABRPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		AddMappingContext();
	}
}

UBRInputActions* ABRPlayerController::GetInputActions()
{
	if (!InputActions)
	{
		InputActions = NewObject<UBRInputActions>(this);
		InputActions->Build();
	}
	AddMappingContext();
	return InputActions;
}

void ABRPlayerController::AddMappingContext()
{
	if (!InputActions)
	{
		InputActions = NewObject<UBRInputActions>(this);
		InputActions->Build();
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (Subsystem && !Subsystem->HasMappingContext(InputActions->Context))
	{
		Subsystem->AddMappingContext(InputActions->Context, 0);
	}
}

void ABRPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UBRInputActions* Actions = GetInputActions();
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		// Only does anything while there is no pawn (dead or spectating).
		EIC->BindAction(Actions->Fire, ETriggerEvent::Started, this, &ABRPlayerController::OnSpectateNextPressed);
		EIC->BindAction(Actions->Jump, ETriggerEvent::Started, this, &ABRPlayerController::OnSpectateNextPressed);
	}
}

void ABRPlayerController::OnSpectateNextPressed()
{
	if (GetPawn() == nullptr)
	{
		ServerSpectateNext();
	}
}

void ABRPlayerController::ServerSpectateNext_Implementation()
{
	if (GetPawn() != nullptr)
	{
		return;
	}
	if (ABRGameMode* GameMode = GetWorld()->GetAuthGameMode<ABRGameMode>())
	{
		GameMode->SpectateNext(this);
	}
}

void ABRPlayerController::SetSpectateTarget(AActor* NewTarget)
{
	SpectateTarget = NewTarget;
	if (NewTarget)
	{
		SetViewTargetWithBlend(NewTarget, 0.4f);
	}
}
