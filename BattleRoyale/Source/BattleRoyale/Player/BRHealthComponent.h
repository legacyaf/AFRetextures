#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BRHealthComponent.generated.h"

/** Server-authoritative health and armor. Armor soaks bullet damage first; zone damage skips it. */
UCLASS(ClassGroup = (BR), meta = (BlueprintSpawnableComponent))
class BATTLEROYALE_API UBRHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBRHealthComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Returns the total damage taken (health + armor). */
	float ApplyDamage(float Amount, bool bIgnoreArmor);

	/** Server only. Returns false if already at full health. */
	bool Heal(float Amount);

	/** Server only. Returns false if armor is already full. */
	bool AddArmor(float Amount);

	/** Server only. Full health, no armor. */
	void ResetToFull();

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetArmor() const { return Armor; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxArmor() const { return MaxArmor; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsAlive() const { return Health > 0.f; }

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "Health")
	float MaxArmor = 100.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Health")
	float Health = 100.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Health")
	float Armor = 0.f;
};
