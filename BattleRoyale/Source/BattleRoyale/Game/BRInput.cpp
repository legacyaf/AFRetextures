#include "Game/BRInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType ValueType)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name));
		Action->ValueType = ValueType;
		return Action;
	}

	UInputModifierNegate* NegateAxes(UObject* Outer, bool bX, bool bY, bool bZ)
	{
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(Outer);
		Negate->bX = bX;
		Negate->bY = bY;
		Negate->bZ = bZ;
		return Negate;
	}
}

void UBRInputActions::Build()
{
	Context = NewObject<UInputMappingContext>(this, TEXT("IMC_BattleRoyale"));

	Move = MakeAction(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	Look = MakeAction(this, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	Jump = MakeAction(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	Fire = MakeAction(this, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	Aim = MakeAction(this, TEXT("IA_Aim"), EInputActionValueType::Boolean);
	Reload = MakeAction(this, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	Interact = MakeAction(this, TEXT("IA_Interact"), EInputActionValueType::Boolean);
	Sprint = MakeAction(this, TEXT("IA_Sprint"), EInputActionValueType::Boolean);
	Crouch = MakeAction(this, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	Weapon1 = MakeAction(this, TEXT("IA_Weapon1"), EInputActionValueType::Boolean);
	Weapon2 = MakeAction(this, TEXT("IA_Weapon2"), EInputActionValueType::Boolean);
	CycleWeapon = MakeAction(this, TEXT("IA_CycleWeapon"), EInputActionValueType::Axis1D);

	// Move: the same mapping as Epic's first-person template (W/S swizzled onto Y).
	{
		FEnhancedActionKeyMapping& W = Context->MapKey(Move, EKeys::W);
		W.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));

		FEnhancedActionKeyMapping& S = Context->MapKey(Move, EKeys::S);
		S.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
		S.Modifiers.Add(NegateAxes(Context, true, true, true));

		FEnhancedActionKeyMapping& A = Context->MapKey(Move, EKeys::A);
		A.Modifiers.Add(NegateAxes(Context, true, true, true));

		Context->MapKey(Move, EKeys::D);

		FEnhancedActionKeyMapping& Stick = Context->MapKey(Move, EKeys::Gamepad_Left2D);
		Stick.Modifiers.Add(NewObject<UInputModifierDeadZone>(Context));
	}

	// Look
	{
		FEnhancedActionKeyMapping& Mouse = Context->MapKey(Look, EKeys::Mouse2D);
		Mouse.Modifiers.Add(NegateAxes(Context, false, true, false));

		FEnhancedActionKeyMapping& Stick = Context->MapKey(Look, EKeys::Gamepad_Right2D);
		Stick.Modifiers.Add(NewObject<UInputModifierDeadZone>(Context));
		Stick.Modifiers.Add(NegateAxes(Context, false, true, false));
		Stick.Modifiers.Add(NewObject<UInputModifierScaleByDeltaTime>(Context));
		UInputModifierScalar* StickSpeed = NewObject<UInputModifierScalar>(Context);
		StickSpeed->Scalar = FVector(70.0, 50.0, 1.0);
		Stick.Modifiers.Add(StickSpeed);
	}

	Context->MapKey(Jump, EKeys::SpaceBar);
	Context->MapKey(Jump, EKeys::Gamepad_FaceButton_Bottom);

	Context->MapKey(Fire, EKeys::LeftMouseButton);
	Context->MapKey(Fire, EKeys::Gamepad_RightTrigger);

	Context->MapKey(Aim, EKeys::RightMouseButton);
	Context->MapKey(Aim, EKeys::Gamepad_LeftTrigger);

	Context->MapKey(Reload, EKeys::R);
	Context->MapKey(Reload, EKeys::Gamepad_FaceButton_Left);

	Context->MapKey(Interact, EKeys::E);
	Context->MapKey(Interact, EKeys::F);
	Context->MapKey(Interact, EKeys::Gamepad_FaceButton_Right);

	Context->MapKey(Sprint, EKeys::LeftShift);
	Context->MapKey(Sprint, EKeys::Gamepad_LeftThumbstick);

	Context->MapKey(Crouch, EKeys::LeftControl);
	Context->MapKey(Crouch, EKeys::C);
	Context->MapKey(Crouch, EKeys::Gamepad_RightThumbstick);

	Context->MapKey(Weapon1, EKeys::One);
	Context->MapKey(Weapon2, EKeys::Two);

	Context->MapKey(CycleWeapon, EKeys::MouseWheelAxis);
	Context->MapKey(CycleWeapon, EKeys::Q);
	Context->MapKey(CycleWeapon, EKeys::Gamepad_FaceButton_Top);
}
