#include "UI/BRHUD.h"
#include "Player/BRCharacter.h"
#include "Player/BRHealthComponent.h"
#include "Weapons/BRWeaponComponent.h"
#include "World/BRPickup.h"
#include "World/BRZone.h"
#include "Game/BRGameState.h"
#include "Game/BRPlayerState.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor White(1.f, 1.f, 1.f, 0.9f);
	const FLinearColor Dim(1.f, 1.f, 1.f, 0.55f);
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.45f);
	const FLinearColor Accent(1.f, 0.8f, 0.2f, 1.f);
	const FLinearColor Danger(1.f, 0.25f, 0.2f, 1.f);
	const FLinearColor ZoneBlue(0.3f, 0.6f, 1.f, 0.95f);
}

// --- Entry point ---------------------------------------------------------------------------------

void ABRHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner)
	{
		return;
	}

	UIScale = Canvas->ClipY / 1080.f;
	const ABRGameState* GameState = GetWorld()->GetGameState<ABRGameState>();
	ABRCharacter* Character = GetViewedCharacter();
	const bool bOwnPawn = Character && Character == PlayerOwner->GetPawn();

	if (Character && !Character->IsDead())
	{
		const UBRWeaponComponent* Weapons = Character->GetWeapons();
		const bool bScoped = bOwnPawn && Weapons->IsAiming() && Weapons->GetActiveWeaponType() == EBRWeaponType::Sniper
			&& Character->GetCamera()->FieldOfView < Weapons->GetActiveStats().AdsFov + 10.f && !Character->IsSkydiving();

		if (bScoped)
		{
			DrawScope();
		}
		else if (!Character->IsSkydiving())
		{
			DrawCrosshair(Character);
		}

		if (bOwnPawn)
		{
			DrawHitMarker();
			DrawInteractPrompt(Character);
			DrawDamageIndicators(Character);
		}
		DrawVitals(Character);
		DrawWeapons(Character);
		DrawZoneWarning(GameState, Character);
	}

	if (GameState)
	{
		DrawMatchInfo(GameState);
		DrawMinimap(GameState, Character);
		DrawKillFeed(GameState);
		DrawCenterMessages(GameState, Character);
	}
}

ABRCharacter* ABRHUD::GetViewedCharacter() const
{
	if (ABRCharacter* Own = Cast<ABRCharacter>(PlayerOwner->GetPawn()))
	{
		return Own;
	}
	return PlayerOwner->PlayerCameraManager ? Cast<ABRCharacter>(PlayerOwner->PlayerCameraManager->GetViewTarget()) : nullptr;
}

void ABRHUD::NotifyHit(bool bHeadshot, bool bKill)
{
	HitMarkerTime = GetWorld()->GetTimeSeconds();
	bHitWasHeadshot = bHeadshot;
	bHitWasKill = bKill;
}

void ABRHUD::NotifyDamaged(const FVector& SourceLocation)
{
	const float Now = GetWorld()->GetTimeSeconds();
	LastDamageTime = Now;
	DamageIndicators.Add({ SourceLocation, Now });
	if (DamageIndicators.Num() > 8)
	{
		DamageIndicators.RemoveAt(0);
	}
}

// --- Helpers -------------------------------------------------------------------------------------

void ABRHUD::DrawShadowedText(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale)
{
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), X + 2.f * UIScale, Y + 2.f * UIScale, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void ABRHUD::DrawCenteredText(const FString& Text, float CenterX, float Y, const FLinearColor& Color, UFont* Font, float Scale)
{
	float W = 0.f;
	float H = 0.f;
	GetTextSize(Text, W, H, Font, Scale);
	DrawShadowedText(Text, CenterX - W * 0.5f, Y, Color, Font, Scale);
}

void ABRHUD::DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Fill, const FString& Label)
{
	DrawRect(Panel, X, Y, Width, Height);
	DrawRect(Fill, X + 2.f, Y + 2.f, (Width - 4.f) * FMath::Clamp(Fraction, 0.f, 1.f), Height - 4.f);
	DrawShadowedText(Label, X + 8.f * UIScale, Y + Height * 0.5f - 9.f * UIScale, White, GEngine->GetSmallFont(), 1.1f * UIScale);
}

void ABRHUD::DrawCircle2D(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Segments)
{
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = 2.f * PI * i / Segments;
		const float A1 = 2.f * PI * (i + 1) / Segments;
		DrawLine(Center.X + FMath::Cos(A0) * Radius, Center.Y + FMath::Sin(A0) * Radius,
			Center.X + FMath::Cos(A1) * Radius, Center.Y + FMath::Sin(A1) * Radius, Color, Thickness);
	}
}

FString ABRHUD::FormatTime(float Seconds)
{
	const int32 Total = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
}

// --- Crosshair & scope ---------------------------------------------------------------------------

void ABRHUD::DrawCrosshair(const ABRCharacter* Character)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const UBRWeaponComponent* Weapons = Character->GetWeapons();

	if (Weapons->GetActiveWeaponType() == EBRWeaponType::None)
	{
		DrawRect(White, CX - 2.f, CY - 2.f, 4.f, 4.f);
		return;
	}

	// Gap matches the real bullet cone at the current field of view.
	const float Fov = PlayerOwner->PlayerCameraManager ? PlayerOwner->PlayerCameraManager->GetFOVAngle() : 90.f;
	const float SpreadRad = FMath::DegreesToRadians(Weapons->GetCurrentSpreadDegrees());
	const float HalfFovRad = FMath::DegreesToRadians(Fov * 0.5f);
	const float Gap = FMath::Clamp(FMath::Tan(SpreadRad) / FMath::Tan(HalfFovRad) * Canvas->ClipX * 0.5f, 3.f * UIScale, 250.f * UIScale);
	const float Len = 10.f * UIScale;
	const float Thick = 2.f * UIScale;

	DrawLine(CX - Gap - Len, CY, CX - Gap, CY, White, Thick);
	DrawLine(CX + Gap, CY, CX + Gap + Len, CY, White, Thick);
	DrawLine(CX, CY - Gap - Len, CX, CY - Gap, White, Thick);
	DrawLine(CX, CY + Gap, CX, CY + Gap + Len, White, Thick);
	DrawRect(White, CX - 1.f, CY - 1.f, 2.f, 2.f);

	if (Weapons->GetActiveWeaponType() == EBRWeaponType::Shotgun)
	{
		DrawCircle2D(FVector2D(CX, CY), Gap, Dim, 1.f, 32);
	}
}

void ABRHUD::DrawScope()
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float R = Canvas->ClipY * 0.46f;
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);

	// Black everywhere except a circle: side panels, then strips that follow the circle's edge.
	DrawRect(Black, 0.f, 0.f, CX - R, Canvas->ClipY);
	DrawRect(Black, CX + R, 0.f, Canvas->ClipX - (CX + R), Canvas->ClipY);
	DrawRect(Black, CX - R, 0.f, R * 2.f, CY - R);
	DrawRect(Black, CX - R, CY + R, R * 2.f, Canvas->ClipY - (CY + R));
	const float Step = FMath::Max(1.f, 3.f * UIScale);
	for (float Y = CY - R; Y < CY + R; Y += Step)
	{
		const float Dy = FMath::Abs(Y + Step * 0.5f - CY);
		const float HalfWidth = FMath::Sqrt(FMath::Max(0.f, R * R - Dy * Dy));
		DrawRect(Black, CX - R, Y, R - HalfWidth, Step + 0.5f);
		DrawRect(Black, CX + HalfWidth, Y, R - HalfWidth, Step + 0.5f);
	}

	const FLinearColor Line(0.f, 0.f, 0.f, 0.9f);
	DrawLine(CX - R, CY, CX - 12.f, CY, Line, 2.f);
	DrawLine(CX + 12.f, CY, CX + R, CY, Line, 2.f);
	DrawLine(CX, CY - R, CX, CY - 12.f, Line, 2.f);
	DrawLine(CX, CY + 12.f, CX, CY + R, Line, 2.f);
	DrawRect(Danger, CX - 1.5f, CY - 1.5f, 3.f, 3.f);
	DrawCircle2D(FVector2D(CX, CY), R, Line, 3.f, 96);
}

void ABRHUD::DrawHitMarker()
{
	const float Age = GetWorld()->GetTimeSeconds() - HitMarkerTime;
	if (Age > 0.25f)
	{
		return;
	}

	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float Inner = 6.f * UIScale;
	const float Outer = (bHitWasKill ? 18.f : 13.f) * UIScale;
	FLinearColor Color = bHitWasKill ? Danger : (bHitWasHeadshot ? Accent : FLinearColor::White);
	Color.A = 1.f - Age / 0.25f;
	const float Thick = 2.5f * UIScale;

	DrawLine(CX - Outer, CY - Outer, CX - Inner, CY - Inner, Color, Thick);
	DrawLine(CX + Inner, CY - Inner, CX + Outer, CY - Outer, Color, Thick);
	DrawLine(CX - Outer, CY + Outer, CX - Inner, CY + Inner, Color, Thick);
	DrawLine(CX + Inner, CY + Inner, CX + Outer, CY + Outer, Color, Thick);
}

// --- Vitals & weapons ----------------------------------------------------------------------------

void ABRHUD::DrawVitals(const ABRCharacter* Character)
{
	const UBRHealthComponent* Health = Character->GetHealthComponent();
	const float X = 40.f * UIScale;
	const float W = 340.f * UIScale;
	const float H = 26.f * UIScale;
	const float Y = Canvas->ClipY - 100.f * UIScale;

	const float Armor = Health->GetArmor();
	DrawBar(X, Y, W, H, Armor / Health->GetMaxArmor(), FLinearColor(0.2f, 0.5f, 1.f, 0.9f), FString::Printf(TEXT("ARMOR  %d"), FMath::RoundToInt(Armor)));

	const float HP = Health->GetHealth();
	const float Fraction = HP / Health->GetMaxHealth();
	const FLinearColor HealthColor = FLinearColor::LerpUsingHSV(FLinearColor(0.9f, 0.15f, 0.1f, 0.9f), FLinearColor(0.25f, 0.85f, 0.3f, 0.9f), Fraction);
	DrawBar(X, Y + H + 6.f * UIScale, W, H, Fraction, HealthColor, FString::Printf(TEXT("HEALTH  %d"), FMath::RoundToInt(HP)));
}

void ABRHUD::DrawWeapons(const ABRCharacter* Character)
{
	const UBRWeaponComponent* Weapons = Character->GetWeapons();
	const float BoxW = 230.f * UIScale;
	const float BoxH = 62.f * UIScale;
	const float Gap = 8.f * UIScale;
	const float Right = Canvas->ClipX - 40.f * UIScale;
	const float Y = Canvas->ClipY - 40.f * UIScale - BoxH;

	for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
	{
		const float X = Right - (UBRWeaponComponent::NumSlots - i) * (BoxW + Gap) + Gap;
		const bool bActive = i == Weapons->GetActiveSlotIndex();
		const FBRWeaponSlot& Slot = Weapons->GetSlot(i);

		DrawRect(bActive ? FLinearColor(0.f, 0.f, 0.f, 0.65f) : Panel, X, Y, BoxW, BoxH);
		if (bActive)
		{
			DrawRect(Accent, X, Y + BoxH - 3.f * UIScale, BoxW, 3.f * UIScale);
		}

		DrawShadowedText(FString::Printf(TEXT("%d"), i + 1), X + 8.f * UIScale, Y + 6.f * UIScale, Dim, GEngine->GetSmallFont(), 1.f * UIScale);

		if (Slot.IsEmpty())
		{
			DrawShadowedText(TEXT("Empty"), X + 30.f * UIScale, Y + 20.f * UIScale, Dim, GEngine->GetMediumFont(), 1.f * UIScale);
			continue;
		}

		const FBRWeaponStats& Stats = BRGameData::GetWeaponStats(Slot.Type);
		DrawShadowedText(Stats.DisplayName, X + 30.f * UIScale, Y + 6.f * UIScale, bActive ? White : Dim, GEngine->GetMediumFont(), 1.f * UIScale);

		const int32 Reserve = Weapons->GetReserveAmmo(Stats.AmmoType);
		const FLinearColor AmmoColor = Slot.AmmoInMag == 0 ? Danger : (bActive ? White : Dim);
		FString AmmoText = FString::Printf(TEXT("%d / %d"), Slot.AmmoInMag, Reserve);
		if (bActive && Weapons->IsReloading())
		{
			AmmoText = TEXT("RELOADING...");
		}
		DrawShadowedText(AmmoText, X + 30.f * UIScale, Y + 32.f * UIScale, AmmoColor, GEngine->GetMediumFont(), 1.f * UIScale);
	}
}

// --- Match info, minimap, kill feed --------------------------------------------------------------

void ABRHUD::DrawMatchInfo(const ABRGameState* GameState)
{
	const float CX = Canvas->ClipX * 0.5f;
	float Y = 18.f * UIScale;

	int32 Kills = 0;
	if (const ABRPlayerState* PS = PlayerOwner->GetPlayerState<ABRPlayerState>())
	{
		Kills = PS->GetKills();
	}

	if (GameState->MatchPhase != EBRMatchPhase::Warmup)
	{
		const FString Top = FString::Printf(TEXT("ALIVE  %d        KILLS  %d"), GameState->AliveCount, Kills);
		DrawCenteredText(Top, CX, Y, White, GEngine->GetMediumFont(), 1.2f * UIScale);
		Y += 30.f * UIScale;
	}

	const ABRZone* Zone = GameState->Zone.Get();
	if (Zone && Zone->IsActive())
	{
		const FString Stage = Zone->IsShrinking()
			? FString::Printf(TEXT("ZONE %d/%d CLOSING  %s"), Zone->GetPhaseNumber(), Zone->GetNumPhases(), *FormatTime(Zone->GetStageTimeRemaining()))
			: FString::Printf(TEXT("ZONE %d/%d CLOSES IN  %s"), Zone->GetPhaseNumber(), Zone->GetNumPhases(), *FormatTime(Zone->GetStageTimeRemaining()));
		DrawCenteredText(Stage, CX, Y, Zone->IsShrinking() ? Danger : ZoneBlue, GEngine->GetSmallFont(), 1.3f * UIScale);
	}
}

void ABRHUD::DrawMinimap(const ABRGameState* GameState, const ABRCharacter* Character)
{
	const float Size = 230.f * UIScale;
	const float Left = Canvas->ClipX - Size - 24.f * UIScale;
	const float Top = 24.f * UIScale;
	const float Half = FMath::Max(1.f, GameState->MapHalfExtent);
	const float Scale = Size / (Half * 2.f);

	DrawRect(FLinearColor(0.05f, 0.12f, 0.05f, 0.75f), Left, Top, Size, Size);

	// World +X is up on the map, world +Y is right.
	auto ToMap = [&](const FVector& World) -> FVector2D
	{
		return FVector2D(Left + (World.Y + Half) * Scale, Top + (Half - World.X) * Scale);
	};
	auto Inside = [&](const FVector2D& P) -> bool
	{
		return P.X >= Left && P.X <= Left + Size && P.Y >= Top && P.Y <= Top + Size;
	};
	auto MapCircle = [&](const FVector& Center, float Radius, const FLinearColor& Color, float Thickness)
	{
		const int32 Segments = 64;
		for (int32 i = 0; i < Segments; ++i)
		{
			const float A0 = 2.f * PI * i / Segments;
			const float A1 = 2.f * PI * (i + 1) / Segments;
			const FVector2D P0 = ToMap(Center + FVector(FMath::Cos(A0) * Radius, FMath::Sin(A0) * Radius, 0.f));
			const FVector2D P1 = ToMap(Center + FVector(FMath::Cos(A1) * Radius, FMath::Sin(A1) * Radius, 0.f));
			if (Inside(P0) && Inside(P1))
			{
				DrawLine(P0.X, P0.Y, P1.X, P1.Y, Color, Thickness);
			}
		}
	};

	const ABRZone* Zone = GameState->Zone.Get();
	if (Zone && Zone->IsActive())
	{
		MapCircle(Zone->GetCurrentCenter(), Zone->GetCurrentRadius(), ZoneBlue, 2.f * UIScale);
		MapCircle(Zone->GetTargetCenter(), Zone->GetTargetRadius(), White, 1.5f * UIScale);
	}

	if (Character)
	{
		const FVector2D P = ToMap(Character->GetActorLocation());
		const float Yaw = FMath::DegreesToRadians(static_cast<float>(Character->GetActorRotation().Yaw));
		// Forward on the map: world X is screen up, world Y is screen right.
		const FVector2D Forward(FMath::Sin(Yaw), -FMath::Cos(Yaw));
		const FVector2D Side(-Forward.Y, Forward.X);
		const float L = 9.f * UIScale;
		const FVector2D Tip = P + Forward * L;
		const FVector2D BackL = P - Forward * (L * 0.6f) + Side * (L * 0.6f);
		const FVector2D BackR = P - Forward * (L * 0.6f) - Side * (L * 0.6f);
		DrawLine(Tip.X, Tip.Y, BackL.X, BackL.Y, Accent, 2.f * UIScale);
		DrawLine(Tip.X, Tip.Y, BackR.X, BackR.Y, Accent, 2.f * UIScale);
		DrawLine(BackL.X, BackL.Y, BackR.X, BackR.Y, Accent, 2.f * UIScale);
	}

	// Frame.
	DrawLine(Left, Top, Left + Size, Top, Dim, 1.f);
	DrawLine(Left + Size, Top, Left + Size, Top + Size, Dim, 1.f);
	DrawLine(Left + Size, Top + Size, Left, Top + Size, Dim, 1.f);
	DrawLine(Left, Top + Size, Left, Top, Dim, 1.f);
}

void ABRHUD::DrawKillFeed(const ABRGameState* GameState)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float Right = Canvas->ClipX - 24.f * UIScale;
	float Y = 24.f * UIScale + 230.f * UIScale + 14.f * UIScale;
	UFont* Font = GEngine->GetSmallFont();
	const float FontScale = 1.15f * UIScale;

	const TArray<FBRKillFeedEntry>& Feed = GameState->GetKillFeed();
	for (int32 i = Feed.Num() - 1; i >= 0; --i)
	{
		const FBRKillFeedEntry& Entry = Feed[i];
		const float Age = Now - Entry.Time;
		if (Age > 7.f)
		{
			continue;
		}
		const float Alpha = FMath::Clamp(7.f - Age, 0.f, 1.f);

		const FString Text = Entry.Killer.IsEmpty()
			? FString::Printf(TEXT("%s  [%s]"), *Entry.Victim, *Entry.Weapon)
			: FString::Printf(TEXT("%s  [%s%s]  %s"), *Entry.Killer, *Entry.Weapon, Entry.bHeadshot ? TEXT(" HEADSHOT") : TEXT(""), *Entry.Victim);

		float W = 0.f;
		float H = 0.f;
		GetTextSize(Text, W, H, Font, FontScale);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.4f * Alpha), Right - W - 12.f * UIScale, Y - 2.f * UIScale, W + 12.f * UIScale, H + 4.f * UIScale);
		DrawShadowedText(Text, Right - W - 6.f * UIScale, Y, FLinearColor(1.f, 1.f, 1.f, Alpha), Font, FontScale);
		Y += H + 6.f * UIScale;
	}
}

// --- Prompts, zone, damage -----------------------------------------------------------------------

void ABRHUD::DrawInteractPrompt(const ABRCharacter* Character)
{
	const ABRPickup* Pickup = Character->GetFocusedPickup();
	if (!Pickup || Character->IsSkydiving())
	{
		return;
	}

	FString Text = FString::Printf(TEXT("[E]  %s"), *Pickup->GetDisplayText());
	if (Pickup->GetData().Type == EBRPickupType::Weapon)
	{
		bool bFull = true;
		for (int32 i = 0; i < UBRWeaponComponent::NumSlots; ++i)
		{
			bFull &= !Character->GetWeapons()->GetSlot(i).IsEmpty();
		}
		if (bFull && !Character->GetWeapons()->HasWeapon(Pickup->GetData().Weapon))
		{
			Text += TEXT("  (swap)");
		}
	}
	FLinearColor Color = Pickup->GetDisplayColor();
	Color.A = 1.f;
	DrawCenteredText(Text, Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 90.f * UIScale, Color, GEngine->GetMediumFont(), 1.2f * UIScale);
}

void ABRHUD::DrawZoneWarning(const ABRGameState* GameState, const ABRCharacter* Character)
{
	const ABRZone* Zone = GameState ? GameState->Zone.Get() : nullptr;
	if (!Zone || !Zone->IsActive() || Character->IsSkydiving() || Zone->IsInsideCurrent(Character->GetActorLocation()))
	{
		return;
	}

	const float Pulse = 0.12f + 0.06f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f);
	DrawRect(FLinearColor(0.15f, 0.2f, 0.9f, Pulse), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);

	const float Distance = static_cast<float>(FVector::Dist2D(Character->GetActorLocation(), Zone->GetCurrentCenter())) - Zone->GetCurrentRadius();
	const FString Text = FString::Printf(TEXT("OUTSIDE THE ZONE  -%d HP/s   (safe in %d m)"),
		FMath::RoundToInt(Zone->GetDamagePerSecond()), FMath::Max(0, FMath::RoundToInt(Distance / 100.f)));
	DrawCenteredText(Text, Canvas->ClipX * 0.5f, 90.f * UIScale, ZoneBlue, GEngine->GetMediumFont(), 1.2f * UIScale);
}

void ABRHUD::DrawDamageIndicators(const ABRCharacter* Character)
{
	const float Now = GetWorld()->GetTimeSeconds();
	DamageIndicators.RemoveAll([Now](const FDamageIndicator& D) { return Now - D.Time > 1.2f; });

	// Red flash around the screen edge.
	const float FlashAlpha = FMath::Clamp(0.35f - (Now - LastDamageTime) * 0.7f, 0.f, 0.35f);
	if (FlashAlpha > 0.f)
	{
		const FLinearColor Red(0.8f, 0.f, 0.f, FlashAlpha);
		const float Edge = 40.f * UIScale;
		DrawRect(Red, 0.f, 0.f, Canvas->ClipX, Edge);
		DrawRect(Red, 0.f, Canvas->ClipY - Edge, Canvas->ClipX, Edge);
		DrawRect(Red, 0.f, Edge, Edge, Canvas->ClipY - Edge * 2.f);
		DrawRect(Red, Canvas->ClipX - Edge, Edge, Edge, Canvas->ClipY - Edge * 2.f);
	}

	// An arc around the crosshair pointing at whoever shot us.
	const float ViewYaw = PlayerOwner->PlayerCameraManager
		? static_cast<float>(PlayerOwner->PlayerCameraManager->GetCameraRotation().Yaw)
		: static_cast<float>(Character->GetActorRotation().Yaw);
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Radius = 150.f * UIScale;

	for (const FDamageIndicator& Indicator : DamageIndicators)
	{
		const FVector To = Indicator.Source - Character->GetActorLocation();
		const float SourceYaw = static_cast<float>(To.Rotation().Yaw);
		const float Relative = FMath::DegreesToRadians(FRotator::NormalizeAxis(SourceYaw - ViewYaw));
		const float Alpha = 1.f - (Now - Indicator.Time) / 1.2f;
		const FLinearColor Color(1.f, 0.1f, 0.1f, Alpha);

		// 0 = straight ahead (screen up), clockwise positive.
		const float Spread = FMath::DegreesToRadians(14.f);
		const int32 Steps = 6;
		for (int32 s = 0; s < Steps; ++s)
		{
			const float A0 = Relative - Spread + (2.f * Spread * s) / Steps;
			const float A1 = Relative - Spread + (2.f * Spread * (s + 1)) / Steps;
			DrawLine(Center.X + FMath::Sin(A0) * Radius, Center.Y - FMath::Cos(A0) * Radius,
				Center.X + FMath::Sin(A1) * Radius, Center.Y - FMath::Cos(A1) * Radius, Color, 6.f * UIScale);
		}
	}
}

void ABRHUD::DrawCenterMessages(const ABRGameState* GameState, const ABRCharacter* Character)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float Y = Canvas->ClipY * 0.28f;
	UFont* Large = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	const ABRPlayerState* OwnState = PlayerOwner->GetPlayerState<ABRPlayerState>();
	const bool bOwnPawn = Character && Character == PlayerOwner->GetPawn();

	switch (GameState->MatchPhase)
	{
	case EBRMatchPhase::Warmup:
	{
		DrawCenteredText(FString::Printf(TEXT("MATCH STARTS IN  %s"), *FormatTime(GameState->GetPhaseTimeRemaining())), CX, Y, Accent, Large, 1.6f * UIScale);
		DrawCenteredText(TEXT("Warmup: damage is off. Everyone drops in from the sky when the timer ends."), CX, Y + 50.f * UIScale, White, Medium, 1.f * UIScale);
		break;
	}
	case EBRMatchPhase::InProgress:
	{
		if (bOwnPawn && Character->IsSkydiving())
		{
			DrawCenteredText(TEXT("SKYDIVING: steer with WASD, look down to pick a landing spot"), CX, Y, White, Medium, 1.2f * UIScale);
		}
		else if (!PlayerOwner->GetPawn())
		{
			if (OwnState && OwnState->GetPlacement() > 0)
			{
				DrawCenteredText(FString::Printf(TEXT("ELIMINATED  -  #%d of %d"), OwnState->GetPlacement(), GameState->TotalPlayers), CX, Y, Danger, Large, 1.5f * UIScale);
			}
			if (Character && Character->GetPlayerState())
			{
				DrawCenteredText(FString::Printf(TEXT("Spectating %s   (click to switch)"), *Character->GetPlayerState()->GetPlayerName()),
					CX, Canvas->ClipY - 170.f * UIScale, White, Medium, 1.1f * UIScale);
			}
		}
		break;
	}
	case EBRMatchPhase::Ended:
	{
		const bool bWon = OwnState && OwnState->GetPlacement() == 1;
		if (bWon)
		{
			DrawCenteredText(TEXT("#1  -  LAST ONE STANDING!"), CX, Y, Accent, Large, 2.f * UIScale);
		}
		else
		{
			const FString Winner = GameState->WinnerName.IsEmpty() ? TEXT("Nobody") : GameState->WinnerName;
			DrawCenteredText(FString::Printf(TEXT("%s WINS"), *Winner), CX, Y, Accent, Large, 1.8f * UIScale);
			if (OwnState && OwnState->GetPlacement() > 0)
			{
				DrawCenteredText(FString::Printf(TEXT("You placed #%d"), OwnState->GetPlacement()), CX, Y + 60.f * UIScale, White, Medium, 1.2f * UIScale);
			}
		}
		DrawCenteredText(FString::Printf(TEXT("Next match in %s"), *FormatTime(GameState->GetPhaseTimeRemaining())), CX, Y + 100.f * UIScale, Dim, Medium, 1.f * UIScale);
		break;
	}
	}
}
