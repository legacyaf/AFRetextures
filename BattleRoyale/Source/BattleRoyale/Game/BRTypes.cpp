#include "Game/BRTypes.h"

namespace
{
	FBRWeaponStats MakeWeapon(const TCHAR* Name, EBRAmmoType Ammo, float Damage, float Interval, bool bAuto, int32 Mag,
		float Reload, float Hip, float Ads, int32 Pellets, float Range, float Recoil, float AdsFov,
		const FLinearColor& Color, const FVector& Scale, float HeadMult = 2.f)
	{
		FBRWeaponStats S;
		S.DisplayName = Name;
		S.AmmoType = Ammo;
		S.Damage = Damage;
		S.HeadshotMultiplier = HeadMult;
		S.FireInterval = Interval;
		S.bAutomatic = bAuto;
		S.MagSize = Mag;
		S.ReloadTime = Reload;
		S.HipSpread = Hip;
		S.AdsSpread = Ads;
		S.Pellets = Pellets;
		S.Range = Range;
		S.Recoil = Recoil;
		S.AdsFov = AdsFov;
		S.Color = Color;
		S.ModelScale = Scale;
		return S;
	}

	TArray<FBRWeaponStats> BuildWeaponTable()
	{
		TArray<FBRWeaponStats> T;
		T.SetNum(static_cast<int32>(EBRWeaponType::Count));

		FBRWeaponStats NoneStats;
		NoneStats.DisplayName = TEXT("Unarmed");
		NoneStats.MagSize = 0;
		NoneStats.Damage = 0.f;
		T[static_cast<int32>(EBRWeaponType::None)] = NoneStats;

		//                                                          Name            Ammo                Dmg   Intvl  Auto   Mag Reload Hip   Ads   Pel Range    Recoil AdsFov Color                                   Model scale
		T[static_cast<int32>(EBRWeaponType::Pistol)]       = MakeWeapon(TEXT("Pistol"),        EBRAmmoType::Light,  22.f, 0.16f, false, 12, 1.3f, 1.2f, 0.4f,  1, 6000.f,  0.9f, 75.f, FLinearColor(0.25f, 0.25f, 0.28f), FVector(0.25f, 0.06f, 0.12f));
		T[static_cast<int32>(EBRWeaponType::SMG)]          = MakeWeapon(TEXT("SMG"),           EBRAmmoType::Light,  15.f, 0.07f, true,  30, 1.8f, 2.4f, 1.0f,  1, 5000.f,  0.35f, 72.f, FLinearColor(0.1f, 0.35f, 0.6f),   FVector(0.40f, 0.07f, 0.12f));
		T[static_cast<int32>(EBRWeaponType::AssaultRifle)] = MakeWeapon(TEXT("Assault Rifle"), EBRAmmoType::Heavy,  24.f, 0.10f, true,  30, 2.2f, 1.8f, 0.35f, 1, 15000.f, 0.5f, 65.f, FLinearColor(0.35f, 0.28f, 0.15f), FVector(0.60f, 0.07f, 0.12f));
		T[static_cast<int32>(EBRWeaponType::Shotgun)]      = MakeWeapon(TEXT("Shotgun"),       EBRAmmoType::Shells, 11.f, 0.90f, false, 5,  2.8f, 6.5f, 4.5f,  9, 3000.f,  3.5f, 75.f, FLinearColor(0.55f, 0.12f, 0.08f), FVector(0.55f, 0.09f, 0.11f), 1.5f);
		T[static_cast<int32>(EBRWeaponType::Sniper)]       = MakeWeapon(TEXT("Sniper Rifle"),  EBRAmmoType::Sniper, 95.f, 1.40f, false, 5,  3.0f, 7.0f, 0.03f, 1, 40000.f, 4.0f, 22.f, FLinearColor(0.15f, 0.4f, 0.15f),  FVector(0.80f, 0.06f, 0.11f), 2.5f);
		return T;
	}
}

const FBRWeaponStats& BRGameData::GetWeaponStats(EBRWeaponType Type)
{
	static const TArray<FBRWeaponStats> Table = BuildWeaponTable();
	const int32 Index = FMath::Clamp(static_cast<int32>(Type), 0, Table.Num() - 1);
	return Table[Index];
}

FString BRGameData::GetAmmoName(EBRAmmoType Type)
{
	switch (Type)
	{
	case EBRAmmoType::Light: return TEXT("Light Ammo");
	case EBRAmmoType::Heavy: return TEXT("Heavy Ammo");
	case EBRAmmoType::Shells: return TEXT("Shells");
	case EBRAmmoType::Sniper: return TEXT("Sniper Ammo");
	default: return TEXT("Ammo");
	}
}

int32 BRGameData::GetAmmoBoxSize(EBRAmmoType Type)
{
	switch (Type)
	{
	case EBRAmmoType::Light: return 60;
	case EBRAmmoType::Heavy: return 60;
	case EBRAmmoType::Shells: return 12;
	case EBRAmmoType::Sniper: return 8;
	default: return 30;
	}
}

int32 BRGameData::GetMaxReserve(EBRAmmoType Type)
{
	switch (Type)
	{
	case EBRAmmoType::Light: return 240;
	case EBRAmmoType::Heavy: return 240;
	case EBRAmmoType::Shells: return 40;
	case EBRAmmoType::Sniper: return 30;
	default: return 120;
	}
}

FLinearColor BRGameData::GetAmmoColor(EBRAmmoType Type)
{
	switch (Type)
	{
	case EBRAmmoType::Light: return FLinearColor(0.9f, 0.75f, 0.2f);
	case EBRAmmoType::Heavy: return FLinearColor(0.2f, 0.55f, 0.9f);
	case EBRAmmoType::Shells: return FLinearColor(0.9f, 0.25f, 0.15f);
	case EBRAmmoType::Sniper: return FLinearColor(0.3f, 0.85f, 0.3f);
	default: return FLinearColor::White;
	}
}
