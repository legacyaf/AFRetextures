#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BRCharacterMovement.generated.h"

/**
 * Adds a client-predicted sprint (sent with each saved move, so the server never fights it)
 * and a skydive mode used when players drop into the match.
 */
UCLASS()
class BATTLEROYALE_API UBRCharacterMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

	friend class FSavedMove_BR;

public:
	UBRCharacterMovement();

	UPROPERTY(EditDefaultsOnly, Category = "BR|Movement")
	float SprintSpeed = 900.f;

	/** Terminal fall speed while skydiving. */
	UPROPERTY(EditDefaultsOnly, Category = "BR|Movement")
	float SkydiveFallSpeed = 1400.f;

	/** Horizontal glide speed while skydiving. */
	UPROPERTY(EditDefaultsOnly, Category = "BR|Movement")
	float SkydiveLateralSpeed = 2000.f;

	/** Set on the owning client (or on the server for bots). Replicated through saved moves. */
	void SetSprinting(bool bSprint) { bWantsToSprint = bSprint; }
	bool WantsToSprint() const { return bWantsToSprint; }
	bool IsSprinting() const;

	/** Set on server and client together (see ABRCharacter::SetSkydiving). */
	void SetSkydiving(bool bSkydive) { bIsSkydiving = bSkydive; }
	bool IsSkydiving() const { return bIsSkydiving; }

	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;

protected:
	virtual FVector GetAirControl(float DeltaTime, float TickAirControl, const FVector& FallAcceleration) override;

private:
	bool bWantsToSprint = false;
	bool bIsSkydiving = false;
};

class FSavedMove_BR : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	FSavedMove_BR() : bSavedWantsToSprint(0) {}

	virtual void Clear() override;
	virtual uint8 GetCompressedFlags() const override;
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override;
	virtual void PrepMoveFor(ACharacter* C) override;

	uint8 bSavedWantsToSprint : 1;
};

class FNetworkPredictionData_Client_BR : public FNetworkPredictionData_Client_Character
{
public:
	typedef FNetworkPredictionData_Client_Character Super;

	explicit FNetworkPredictionData_Client_BR(const UCharacterMovementComponent& ClientMovement)
		: Super(ClientMovement)
	{
	}

	virtual FSavedMovePtr AllocateNewMove() override;
};
