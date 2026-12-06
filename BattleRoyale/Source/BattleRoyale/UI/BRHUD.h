#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BRHUD.generated.h"

class ABRCharacter;
class ABRGameState;
class UFont;

/**
 * Canvas-drawn HUD (no UMG assets): crosshair, health/armor, weapons and ammo, players left,
 * zone timer, minimap with the circle, kill feed, hit markers, damage direction, sniper scope,
 * pickup prompt and match messages.
 */
UCLASS()
class BATTLEROYALE_API ABRHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	void NotifyHit(bool bHeadshot, bool bKill);
	void NotifyDamaged(const FVector& SourceLocation);

protected:
	ABRCharacter* GetViewedCharacter() const;

	void DrawCrosshair(const ABRCharacter* Character);
	void DrawScope();
	void DrawHitMarker();
	void DrawVitals(const ABRCharacter* Character);
	void DrawWeapons(const ABRCharacter* Character);
	void DrawMatchInfo(const ABRGameState* GameState);
	void DrawMinimap(const ABRGameState* GameState, const ABRCharacter* Character);
	void DrawKillFeed(const ABRGameState* GameState);
	void DrawInteractPrompt(const ABRCharacter* Character);
	void DrawZoneWarning(const ABRGameState* GameState, const ABRCharacter* Character);
	void DrawDamageIndicators(const ABRCharacter* Character);
	void DrawCenterMessages(const ABRGameState* GameState, const ABRCharacter* Character);

	// Helpers
	void DrawShadowedText(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale);
	void DrawCenteredText(const FString& Text, float CenterX, float Y, const FLinearColor& Color, UFont* Font, float Scale);
	void DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Fill, const FString& Label);
	void DrawCircle2D(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Segments = 48);
	static FString FormatTime(float Seconds);

	float UIScale = 1.f;
	float HitMarkerTime = -10.f;
	bool bHitWasHeadshot = false;
	bool bHitWasKill = false;
	float LastDamageTime = -10.f;

	struct FDamageIndicator
	{
		FVector Source;
		float Time;
	};
	TArray<FDamageIndicator> DamageIndicators;
};
