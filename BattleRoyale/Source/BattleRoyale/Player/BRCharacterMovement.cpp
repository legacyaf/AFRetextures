#include "Player/BRCharacterMovement.h"
#include "GameFramework/Character.h"

UBRCharacterMovement::UBRCharacterMovement()
{
	MaxWalkSpeed = 600.f;
	MaxWalkSpeedCrouched = 300.f;
	JumpZVelocity = 650.f;
	AirControl = 0.35f;
	BrakingDecelerationWalking = 2000.f;
	GravityScale = 1.6f;
	NavAgentProps.bCanCrouch = true;
	bCanWalkOffLedgesWhenCrouching = true;
	SetCrouchedHalfHeight(60.f);
}

bool UBRCharacterMovement::IsSprinting() const
{
	return bWantsToSprint && MovementMode == MOVE_Walking && !IsCrouching();
}

float UBRCharacterMovement::GetMaxSpeed() const
{
	if (bIsSkydiving && IsFalling())
	{
		return SkydiveLateralSpeed;
	}
	if (IsSprinting())
	{
		return SprintSpeed;
	}
	return Super::GetMaxSpeed();
}

float UBRCharacterMovement::GetMaxAcceleration() const
{
	if (bIsSkydiving && IsFalling())
	{
		return 2400.f;
	}
	return Super::GetMaxAcceleration();
}

FVector UBRCharacterMovement::NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const
{
	FVector Result = Super::NewFallVelocity(InitialVelocity, Gravity, DeltaTime);
	if (bIsSkydiving)
	{
		Result.Z = FMath::Max(Result.Z, static_cast<FVector::FReal>(-SkydiveFallSpeed));
	}
	return Result;
}

FVector UBRCharacterMovement::GetAirControl(float DeltaTime, float TickAirControl, const FVector& FallAcceleration)
{
	// Full steering while gliding down.
	return Super::GetAirControl(DeltaTime, bIsSkydiving ? 1.f : TickAirControl, FallAcceleration);
}

void UBRCharacterMovement::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
}

FNetworkPredictionData_Client* UBRCharacterMovement::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UBRCharacterMovement* MutableThis = const_cast<UBRCharacterMovement*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_BR(*this);
	}
	return ClientPredictionData;
}

// ---------------------------------------------------------------------------------------------

void FSavedMove_BR::Clear()
{
	Super::Clear();
	bSavedWantsToSprint = false;
}

uint8 FSavedMove_BR::GetCompressedFlags() const
{
	uint8 Result = Super::GetCompressedFlags();
	if (bSavedWantsToSprint)
	{
		Result |= FLAG_Custom_0;
	}
	return Result;
}

bool FSavedMove_BR::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_BR* Other = static_cast<const FSavedMove_BR*>(NewMove.Get());
	if (Other && bSavedWantsToSprint != Other->bSavedWantsToSprint)
	{
		return false;
	}
	return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
}

void FSavedMove_BR::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
	if (const UBRCharacterMovement* Move = Cast<UBRCharacterMovement>(C->GetCharacterMovement()))
	{
		bSavedWantsToSprint = Move->bWantsToSprint;
	}
}

void FSavedMove_BR::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);
	if (UBRCharacterMovement* Move = Cast<UBRCharacterMovement>(C->GetCharacterMovement()))
	{
		Move->bWantsToSprint = bSavedWantsToSprint;
	}
}

FSavedMovePtr FNetworkPredictionData_Client_BR::AllocateNewMove()
{
	return FSavedMovePtr(new FSavedMove_BR());
}
