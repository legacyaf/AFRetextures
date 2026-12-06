#include "Player/BRHealthComponent.h"
#include "Net/UnrealNetwork.h"

UBRHealthComponent::UBRHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBRHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBRHealthComponent, Health);
	DOREPLIFETIME(UBRHealthComponent, Armor);
}

float UBRHealthComponent::ApplyDamage(float Amount, bool bIgnoreArmor)
{
	if (Amount <= 0.f || Health <= 0.f)
	{
		return 0.f;
	}

	float Remaining = Amount;
	if (!bIgnoreArmor && Armor > 0.f)
	{
		const float Absorbed = FMath::Min(Armor, Remaining);
		Armor -= Absorbed;
		Remaining -= Absorbed;
	}

	const float HealthDamage = FMath::Min(Health, Remaining);
	Health -= HealthDamage;
	return (Amount - Remaining) + HealthDamage;
}

bool UBRHealthComponent::Heal(float Amount)
{
	if (Health <= 0.f || Health >= MaxHealth)
	{
		return false;
	}
	Health = FMath::Min(MaxHealth, Health + Amount);
	return true;
}

bool UBRHealthComponent::AddArmor(float Amount)
{
	if (Armor >= MaxArmor)
	{
		return false;
	}
	Armor = FMath::Min(MaxArmor, Armor + Amount);
	return true;
}

void UBRHealthComponent::ResetToFull()
{
	Health = MaxHealth;
	Armor = 0.f;
}
