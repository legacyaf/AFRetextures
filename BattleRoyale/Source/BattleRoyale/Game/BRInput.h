#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "BRInput.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Enhanced Input actions and their key mappings, built in code at runtime so the project needs no
 * input assets. Owned by the local ABRPlayerController.
 *
 * Keyboard/mouse: WASD move, mouse look, Space jump, LMB fire, RMB aim, R reload, E pick up,
 * Shift sprint, Ctrl/C crouch, 1/2 weapon slots, mouse wheel / Q cycle weapons.
 * Gamepad: sticks, A jump, RT fire, LT aim, X reload, B pick up, L3 sprint, R3 crouch, Y cycle.
 */
UCLASS()
class BATTLEROYALE_API UBRInputActions : public UObject
{
	GENERATED_BODY()

public:
	void Build();

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;

	UPROPERTY() TObjectPtr<UInputAction> Move;
	UPROPERTY() TObjectPtr<UInputAction> Look;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputAction> Fire;
	UPROPERTY() TObjectPtr<UInputAction> Aim;
	UPROPERTY() TObjectPtr<UInputAction> Reload;
	UPROPERTY() TObjectPtr<UInputAction> Interact;
	UPROPERTY() TObjectPtr<UInputAction> Sprint;
	UPROPERTY() TObjectPtr<UInputAction> Crouch;
	UPROPERTY() TObjectPtr<UInputAction> Weapon1;
	UPROPERTY() TObjectPtr<UInputAction> Weapon2;
	UPROPERTY() TObjectPtr<UInputAction> CycleWeapon;
};
