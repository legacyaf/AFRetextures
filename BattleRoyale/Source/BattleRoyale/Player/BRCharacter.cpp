#include "Player/BRCharacter.h"
#include "Player/BRCharacterMovement.h"
#include "Player/BRHealthComponent.h"
#include "Weapons/BRWeaponComponent.h"
#include "World/BRPickup.h"
#include "World/BRZone.h"
#include "Game/BRGameMode.h"
#include "Game/BRInput.h"
#include "Game/BRPlayerController.h"
#include "UI/BRHUD.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FVector ViewModelHipOffset(40.f, 16.f, -16.f);
	const FVector ViewModelAdsOffset(30.f, 0.f, -9.f);
	constexpr float StandingEyeHeight = 70.f;
	constexpr float CrouchingEyeHeight = 42.f;
	constexpr float PickupReach = 260.f;

	void SetMeshColor(UStaticMeshComponent* Mesh, const FLinearColor& Color)
	{
		if (Mesh)
		{
			if (UMaterialInstanceDynamic* Mid = Mesh->CreateAndSetMaterialInstanceDynamic(0))
			{
				Mid->SetVectorParameterValue(BRAssets::ColorParam, Color);
			}
		}
	}

	/** Bullets hit only these: query-only, blocking just the Weapon channel. */
	void MakeHitbox(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionObjectType(ECC_Pawn);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Weapon, ECR_Block);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
	}
}

ABRCharacter::ABRCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBRCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	// Visible (and snipeable) across the whole map, not just the engine default 150 m.
	NetCullDistanceSquared = FMath::Square(60000.f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(BRAssets::CubePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(BRAssets::SpherePath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(BRAssets::CylinderPath);

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Weapon, ECR_Ignore);

	// No skeletal mesh in this prototype.
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BaseEyeHeight = StandingEyeHeight;
	CrouchedEyeHeight = CrouchingEyeHeight;
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, StandingEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(DefaultFov);

	ViewModel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewModel"));
	ViewModel->SetupAttachment(Camera);
	ViewModel->SetStaticMesh(CubeFinder.Object);
	ViewModel->SetRelativeLocation(ViewModelHipOffset);
	ViewModel->SetOnlyOwnerSee(true);
	ViewModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ViewModel->SetCastShadow(false);

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, -92.f));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(VisualRoot);
	BodyMesh->SetStaticMesh(CylinderFinder.Object);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 65.f));
	BodyMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.3f));
	BodyMesh->SetOwnerNoSee(true);
	MakeHitbox(BodyMesh);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(VisualRoot);
	HeadMesh->SetStaticMesh(SphereFinder.Object);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
	HeadMesh->SetRelativeScale3D(FVector(0.38f));
	HeadMesh->SetOwnerNoSee(true);
	MakeHitbox(HeadMesh);

	WorldGun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldGun"));
	WorldGun->SetupAttachment(VisualRoot);
	WorldGun->SetStaticMesh(CubeFinder.Object);
	WorldGun->SetRelativeLocation(FVector(38.f, 20.f, 118.f));
	WorldGun->SetOwnerNoSee(true);
	WorldGun->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(VisualRoot);
	MuzzleLight->SetRelativeLocation(FVector(80.f, 20.f, 120.f));
	MuzzleLight->SetIntensity(8000.f);
	MuzzleLight->SetAttenuationRadius(450.f);
	MuzzleLight->SetLightColor(FLinearColor(1.f, 0.75f, 0.4f));
	MuzzleLight->SetCastShadows(false);
	MuzzleLight->SetVisibility(false);

	Health = CreateDefaultSubobject<UBRHealthComponent>(TEXT("Health"));
	Weapons = CreateDefaultSubobject<UBRWeaponComponent>(TEXT("Weapons"));
}

void ABRCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABRCharacter, bIsDead);
	DOREPLIFETIME(ABRCharacter, bIsSkydiving);
}

UBRCharacterMovement* ABRCharacter::GetBRMovement() const
{
	return Cast<UBRCharacterMovement>(GetCharacterMovement());
}

void ABRCharacter::BeginPlay()
{
	Super::BeginPlay();
	Camera->SetFieldOfView(DefaultFov);
	ApplyPlayerColor();
	UpdateWeaponVisuals();
	UpdateBodyPose();
}

void ABRCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	bColorApplied = false;
	ApplyPlayerColor();
}

void ABRCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	bColorApplied = false;
	ApplyPlayerColor();
}

void ABRCharacter::ApplyPlayerColor()
{
	const APlayerState* PS = GetPlayerState();
	if (bColorApplied || !PS)
	{
		return;
	}

	// Golden-ratio hue spacing gives every player a distinct colour.
	const float Hue = FMath::Fmod(static_cast<float>(PS->GetPlayerId()) * 0.61803398f, 1.f);
	const FLinearColor BodyColor = FLinearColor::MakeFromHSV8(static_cast<uint8>(Hue * 255.f), 170, 220);
	SetMeshColor(BodyMesh, BodyColor);
	SetMeshColor(HeadMesh, BodyColor * 0.55f);
	bColorApplied = true;
}

// --- Tick ----------------------------------------------------------------------------------------

void ABRCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bColorApplied)
	{
		ApplyPlayerColor();
	}
	UpdateWeaponVisuals();

	const float Now = GetWorld()->GetTimeSeconds();
	const bool bFlash = Now < MuzzleFlashUntil && !bIsDead;
	if (MuzzleLight->IsVisible() != bFlash)
	{
		MuzzleLight->SetVisibility(bFlash);
	}

	const bool bLocalPlayer = IsLocallyControlled() && Controller && Controller->IsPlayerController();
	if (!bLocalPlayer)
	{
		return;
	}

	UpdateLocalView(DeltaSeconds);

	FocusUpdateTimer -= DeltaSeconds;
	if (FocusUpdateTimer <= 0.f)
	{
		FocusUpdateTimer = 0.1f;
		UpdateFocusedPickup();
	}

	// Sprint only while pushing forward and not shooting or aiming.
	const bool bMovingForward = (Now - LastMoveInputTime) < 0.15f && LastForwardInput > 0.3f;
	const bool bSprint = bSprintHeld && bMovingForward && !Weapons->IsAiming() && !Weapons->WantsToFire() && !bIsDead;
	GetBRMovement()->SetSprinting(bSprint);
}

void ABRCharacter::UpdateLocalView(float DeltaSeconds)
{
	const FBRWeaponStats& Stats = Weapons->GetActiveStats();
	const bool bAiming = Weapons->IsAiming() && Weapons->GetActiveWeaponType() != EBRWeaponType::None && !bIsSkydiving;

	const float TargetFov = bAiming ? Stats.AdsFov : (GetBRMovement()->IsSprinting() ? DefaultFov + 5.f : DefaultFov);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, TargetFov, DeltaSeconds, 14.f));

	// Smooth eye height when crouching.
	const float TargetEye = bIsCrouched ? CrouchingEyeHeight : StandingEyeHeight;
	FVector CamLoc = Camera->GetRelativeLocation();
	CamLoc.Z = FMath::FInterpTo(static_cast<float>(CamLoc.Z), TargetEye, DeltaSeconds, 12.f);
	Camera->SetRelativeLocation(CamLoc);

	// Gun bob while walking, centred while aiming.
	const float Speed = static_cast<float>(GetVelocity().Size2D());
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	BobPhase += DeltaSeconds * (bGrounded ? Speed / 60.f : 0.f);
	const float BobAmount = bAiming ? 0.1f : FMath::Clamp(Speed / 600.f, 0.f, 1.5f);
	const FVector Bob(0.f, FMath::Sin(BobPhase) * 0.8f * BobAmount, FMath::Abs(FMath::Cos(BobPhase)) * -0.8f * BobAmount);

	const FVector Target = (bAiming ? ViewModelAdsOffset : ViewModelHipOffset) + Bob;
	ViewModel->SetRelativeLocation(FMath::VInterpTo(ViewModel->GetRelativeLocation(), Target, DeltaSeconds, 18.f));

	// The sniper scope is drawn by the HUD, so hide the gun once zoomed in.
	const bool bScoped = bAiming && Weapons->GetActiveWeaponType() == EBRWeaponType::Sniper && Camera->FieldOfView < Stats.AdsFov + 10.f;
	const bool bShowGun = Weapons->GetActiveWeaponType() != EBRWeaponType::None && !bIsDead && !bScoped && !bIsSkydiving;
	if (ViewModel->IsVisible() != bShowGun)
	{
		ViewModel->SetVisibility(bShowGun);
	}
}

void ABRCharacter::UpdateWeaponVisuals()
{
	const EBRWeaponType Type = bIsDead ? EBRWeaponType::None : Weapons->GetActiveWeaponType();
	if (Type == ShownWeapon)
	{
		return;
	}
	ShownWeapon = Type;

	const bool bHasGun = Type != EBRWeaponType::None;
	WorldGun->SetVisibility(bHasGun);
	ViewModel->SetVisibility(bHasGun);
	if (!bHasGun)
	{
		return;
	}

	const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Type);
	ViewModel->SetRelativeScale3D(Stats.ModelScale);
	WorldGun->SetRelativeScale3D(Stats.ModelScale * 1.3f);
	SetMeshColor(ViewModel, Stats.Color);
	SetMeshColor(WorldGun, Stats.Color);
}

void ABRCharacter::UpdateBodyPose()
{
	const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	FVector Location(0.f, 0.f, -HalfHeight);
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Scale(1.f);

	if (bIsDead)
	{
		// Lie face-down.
		Rotation = FRotator(-90.f, 0.f, 0.f);
		Location.Z = -HalfHeight + 30.f;
	}
	else if (bIsSkydiving)
	{
		Rotation = FRotator(-70.f, 0.f, 0.f);
		Location = FVector(-60.f, 0.f, -20.f);
	}
	else if (bIsCrouched)
	{
		Scale = FVector(1.f, 1.f, 0.72f);
	}

	VisualRoot->SetRelativeLocationAndRotation(Location, Rotation);
	VisualRoot->SetRelativeScale3D(Scale);
}

void ABRCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdateBodyPose();
}

void ABRCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdateBodyPose();
}

// --- Aim helpers ---------------------------------------------------------------------------------

FVector ABRCharacter::GetAimOrigin() const
{
	return Camera->GetComponentLocation();
}

FRotator ABRCharacter::GetAimRotation() const
{
	return Controller ? Controller->GetControlRotation() : GetBaseAimRotation();
}

FVector ABRCharacter::GetMuzzleLocation() const
{
	const bool bFirstPerson = IsLocallyControlled() && Controller && Controller->IsPlayerController() && ViewModel->IsVisible();
	const UStaticMeshComponent* Gun = bFirstPerson ? ViewModel.Get() : WorldGun.Get();
	// The cube is 100 units long, so local X = 50 is its front face.
	return Gun->GetComponentTransform().TransformPosition(FVector(50.f, 0.f, 0.f));
}

void ABRCharacter::PlayMuzzleFlash()
{
	MuzzleFlashUntil = GetWorld()->GetTimeSeconds() + 0.05f;
}

void ABRCharacter::ApplyRecoil(float PitchDegrees)
{
	if (!Controller || !IsLocallyControlled())
	{
		return;
	}
	FRotator Rotation = Controller->GetControlRotation();
	Rotation.Pitch += PitchDegrees;
	Rotation.Yaw += FMath::FRandRange(-PitchDegrees, PitchDegrees) * 0.25f;
	Controller->SetControlRotation(Rotation);
}

// --- Input ---------------------------------------------------------------------------------------

void ABRCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	ABRPlayerController* PC = Cast<ABRPlayerController>(GetController());
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!PC || !EIC)
	{
		UE_LOG(LogTemp, Error, TEXT("ABRCharacter needs ABRPlayerController and Enhanced Input (see Config/DefaultInput.ini)."));
		return;
	}

	const UBRInputActions* A = PC->GetInputActions();
	EIC->BindAction(A->Move, ETriggerEvent::Triggered, this, &ABRCharacter::InputMove);
	EIC->BindAction(A->Look, ETriggerEvent::Triggered, this, &ABRCharacter::InputLook);
	EIC->BindAction(A->Jump, ETriggerEvent::Started, this, &ABRCharacter::InputJumpStarted);
	EIC->BindAction(A->Jump, ETriggerEvent::Completed, this, &ABRCharacter::InputJumpCompleted);
	EIC->BindAction(A->Fire, ETriggerEvent::Started, this, &ABRCharacter::InputFireStarted);
	EIC->BindAction(A->Fire, ETriggerEvent::Completed, this, &ABRCharacter::InputFireCompleted);
	EIC->BindAction(A->Aim, ETriggerEvent::Started, this, &ABRCharacter::InputAimStarted);
	EIC->BindAction(A->Aim, ETriggerEvent::Completed, this, &ABRCharacter::InputAimCompleted);
	EIC->BindAction(A->Reload, ETriggerEvent::Started, this, &ABRCharacter::InputReload);
	EIC->BindAction(A->Interact, ETriggerEvent::Started, this, &ABRCharacter::InputInteract);
	EIC->BindAction(A->Sprint, ETriggerEvent::Started, this, &ABRCharacter::InputSprintStarted);
	EIC->BindAction(A->Sprint, ETriggerEvent::Completed, this, &ABRCharacter::InputSprintCompleted);
	EIC->BindAction(A->Crouch, ETriggerEvent::Started, this, &ABRCharacter::InputCrouch);
	EIC->BindAction(A->Weapon1, ETriggerEvent::Started, this, &ABRCharacter::InputWeapon1);
	EIC->BindAction(A->Weapon2, ETriggerEvent::Started, this, &ABRCharacter::InputWeapon2);
	EIC->BindAction(A->CycleWeapon, ETriggerEvent::Started, this, &ABRCharacter::InputCycleWeapon);
}

void ABRCharacter::InputMove(const FInputActionValue& Value)
{
	if (bIsDead)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), static_cast<float>(Axis.Y));
	AddMovementInput(GetActorRightVector(), static_cast<float>(Axis.X));
	LastForwardInput = static_cast<float>(Axis.Y);
	LastMoveInputTime = GetWorld()->GetTimeSeconds();
}

void ABRCharacter::InputLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();

	float Sensitivity = 1.f;
	if (const ABRPlayerController* PC = Cast<ABRPlayerController>(Controller))
	{
		Sensitivity = PC->LookSensitivity;
		if (Weapons->IsAiming())
		{
			Sensitivity *= PC->AimSensitivityScale * FMath::Max(0.3f, Camera->FieldOfView / DefaultFov);
		}
	}

	AddControllerYawInput(static_cast<float>(Axis.X) * Sensitivity);
	AddControllerPitchInput(static_cast<float>(Axis.Y) * Sensitivity);
}

void ABRCharacter::InputJumpStarted()
{
	if (bIsCrouched)
	{
		UnCrouch();
		return;
	}
	Jump();
}

void ABRCharacter::InputJumpCompleted()
{
	StopJumping();
}

void ABRCharacter::InputFireStarted()
{
	Weapons->StartFire();
}

void ABRCharacter::InputFireCompleted()
{
	Weapons->StopFire();
}

void ABRCharacter::InputAimStarted()
{
	Weapons->SetAiming(true);
}

void ABRCharacter::InputAimCompleted()
{
	Weapons->SetAiming(false);
}

void ABRCharacter::InputReload()
{
	Weapons->RequestReload();
}

void ABRCharacter::InputInteract()
{
	ABRPickup* Pickup = FocusedPickup.Get();
	if (!Pickup || bIsDead)
	{
		return;
	}
	if (HasAuthority())
	{
		TryPickup(Pickup);
	}
	else
	{
		ServerInteract(Pickup);
	}
	FocusUpdateTimer = 0.f;
}

void ABRCharacter::ServerInteract_Implementation(ABRPickup* Pickup)
{
	TryPickup(Pickup);
}

void ABRCharacter::InputSprintStarted()
{
	bSprintHeld = true;
	if (bIsCrouched)
	{
		UnCrouch();
	}
}

void ABRCharacter::InputSprintCompleted()
{
	bSprintHeld = false;
}

void ABRCharacter::InputCrouch()
{
	if (bIsDead || bIsSkydiving)
	{
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void ABRCharacter::InputWeapon1()
{
	Weapons->SelectSlot(0);
}

void ABRCharacter::InputWeapon2()
{
	Weapons->SelectSlot(1);
}

void ABRCharacter::InputCycleWeapon(const FInputActionValue& Value)
{
	if (!FMath::IsNearlyZero(Value.Get<float>()))
	{
		Weapons->CycleSlot();
	}
}

// --- Pickups -------------------------------------------------------------------------------------

void ABRCharacter::UpdateFocusedPickup()
{
	ABRPickup* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();

	if (!bIsDead && !bIsSkydiving)
	{
		const FVector Eye = GetAimOrigin();
		const FVector Forward = GetAimRotation().Vector();
		for (TActorIterator<ABRPickup> It(GetWorld()); It; ++It)
		{
			const FVector PickupLocation = It->GetActorLocation();
			const float Distance = static_cast<float>(FVector::Dist2D(PickupLocation, GetActorLocation()));
			if (Distance > PickupReach || FMath::Abs(PickupLocation.Z - GetActorLocation().Z) > 200.0)
			{
				continue;
			}
			// Prefer what the player is looking at, then what is closest.
			const float Facing = static_cast<float>(FVector::DotProduct(Forward, (PickupLocation - Eye).GetSafeNormal()));
			const float Score = Distance * (1.6f - Facing);
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = *It;
			}
		}
	}

	FocusedPickup = Best;
}

bool ABRCharacter::TryPickup(ABRPickup* Pickup)
{
	if (!HasAuthority() || !Pickup || bIsDead || bIsSkydiving)
	{
		return false;
	}
	if (FVector::Dist(Pickup->GetActorLocation(), GetActorLocation()) > PickupReach + 150.f)
	{
		return false;
	}
	return Pickup->GiveTo(this);
}

// --- Skydiving -----------------------------------------------------------------------------------

void ABRCharacter::SetSkydiving(bool bNewSkydiving)
{
	bIsSkydiving = bNewSkydiving;
	ApplySkydivingState();
	ForceNetUpdate();
}

void ABRCharacter::OnRep_IsSkydiving()
{
	ApplySkydivingState();
}

void ABRCharacter::ApplySkydivingState()
{
	GetBRMovement()->SetSkydiving(bIsSkydiving);
	if (bIsSkydiving)
	{
		Weapons->StopFire();
		Weapons->SetAiming(false);
	}
	UpdateBodyPose();
}

void ABRCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	if (bIsSkydiving)
	{
		// Both the server and the owning client end the dive here, so movement stays in sync.
		bIsSkydiving = false;
		ApplySkydivingState();
		if (HasAuthority())
		{
			ForceNetUpdate();
		}
	}
}

// --- Damage & death ------------------------------------------------------------------------------

float ABRCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead || !HasAuthority())
	{
		return 0.f;
	}

	const ABRGameMode* GameMode = GetWorld()->GetAuthGameMode<ABRGameMode>();
	if (GameMode && !GameMode->IsDamageEnabled())
	{
		return 0.f;
	}

	const float Amount = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Amount <= 0.f)
	{
		return 0.f;
	}

	const bool bZoneDamage = DamageEvent.DamageTypeClass && DamageEvent.DamageTypeClass->IsChildOf(UBRZoneDamageType::StaticClass());

	bool bHeadshot = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		bHeadshot = PointEvent.HitInfo.GetComponent() == HeadMesh.Get();
	}

	const float Dealt = Health->ApplyDamage(Amount, bZoneDamage);

	if (!bZoneDamage && DamageCauser && DamageCauser != this)
	{
		ClientNotifyDamaged(DamageCauser->GetActorLocation());
	}

	if (!Health->IsAlive())
	{
		FString WeaponLabel = TEXT("Zone");
		AController* Killer = nullptr;
		if (!bZoneDamage)
		{
			Killer = EventInstigator;
			const ABRCharacter* Shooter = Cast<ABRCharacter>(DamageCauser);
			WeaponLabel = Shooter ? Shooter->GetWeapons()->GetActiveStats().DisplayName : TEXT("?");
		}
		Die(Killer, bHeadshot, WeaponLabel);
	}

	return Dealt;
}

void ABRCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	// Count it as an elimination so the alive count stays right, then let the engine clean up.
	if (HasAuthority() && !bIsDead)
	{
		Die(nullptr, false, TEXT("Fell"));
	}
	Super::FellOutOfWorld(DamageType);
}

void ABRCharacter::Die(AController* Killer, bool bHeadshot, const FString& WeaponLabel)
{
	if (bIsDead || !HasAuthority())
	{
		return;
	}

	Weapons->StopFire();
	DropInventory();

	bIsDead = true;
	OnRep_IsDead();

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetLifeSpan(20.f);

	if (ABRGameMode* GameMode = GetWorld()->GetAuthGameMode<ABRGameMode>())
	{
		GameMode->OnCharacterKilled(this, Killer, bHeadshot, WeaponLabel);
	}
}

void ABRCharacter::OnRep_IsDead()
{
	if (!bIsDead)
	{
		return;
	}

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WorldGun->SetVisibility(false);
	ViewModel->SetVisibility(false);
	MuzzleLight->SetVisibility(false);
	ShownWeapon = EBRWeaponType::None;
	FocusedPickup = nullptr;
	UpdateBodyPose();
}

void ABRCharacter::DropInventory()
{
	TArray<FBRPickupData> Drops;
	for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
	{
		const FBRWeaponSlot& Slot = Weapons->GetSlot(i);
		if (!Slot.IsEmpty())
		{
			Drops.Add(FBRPickupData::MakeWeapon(Slot.Type, Slot.AmmoInMag));
		}
	}
	for (int32 i = 0; i < static_cast<int32>(EBRAmmoType::Count); ++i)
	{
		const EBRAmmoType AmmoType = static_cast<EBRAmmoType>(i);
		const int32 Count = Weapons->GetReserveAmmo(AmmoType);
		if (Count > 0)
		{
			Drops.Add(FBRPickupData::MakeAmmo(AmmoType, Count));
		}
	}
	if (Health->GetArmor() >= 1.f)
	{
		Drops.Add(FBRPickupData::MakeArmor(FMath::RoundToInt(Health->GetArmor())));
	}
	Drops.Add(FBRPickupData::MakeHealth(25));

	const FVector Center = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BRDropTrace), false, this);
	for (int32 i = 0; i < Drops.Num(); ++i)
	{
		const float Angle = (2.f * PI * i) / Drops.Num();
		const FVector Offset(FMath::Cos(Angle) * 80.f, FMath::Sin(Angle) * 80.f, 0.f);
		const FVector Start = Center + Offset + FVector(0.f, 0.f, 50.f);
		const FVector End = Start - FVector(0.f, 0.f, 2000.f);

		FHitResult Hit;
		const FVector Ground = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)
			? FVector(Hit.ImpactPoint) : Center + Offset - FVector(0.f, 0.f, 50.f);
		ABRPickup::SpawnPickup(GetWorld(), Ground + FVector(0.f, 0.f, 45.f), Drops[i]);
	}

	Weapons->ClearInventory();
}

// --- Client notifications ------------------------------------------------------------------------

void ABRCharacter::ClientConfirmHit_Implementation(bool bHeadshot, bool bKill)
{
	if (const APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ABRHUD* HUD = PC->GetHUD<ABRHUD>())
		{
			HUD->NotifyHit(bHeadshot, bKill);
		}
	}
}

void ABRCharacter::ClientNotifyDamaged_Implementation(FVector_NetQuantize SourceLocation)
{
	if (const APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ABRHUD* HUD = PC->GetHUD<ABRHUD>())
		{
			HUD->NotifyDamaged(SourceLocation);
		}
	}
}
