#pragma once

#include "Widgets/SCompoundWidget.h"

class ATPExpeditionController;
class ATPActivityDirector;
class STPFieldCompass;
class SImage;
class STPFieldRadar;
class STPFieldReticle;
class SProgressBar;
class STextBlock;

class STPFieldHUD : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldHUD) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&);
	void Refresh(ATPExpeditionController& PC, ATPActivityDirector* Director);
	void SetNotice(const FString& Message);

private:
	TSharedPtr<STPFieldRadar> Radar;
	TSharedPtr<STPFieldCompass> Compass;
	TSharedPtr<SImage> Silhouette;
	TSharedPtr<SWidget> Prompt;
	TSharedPtr<STextBlock> ActionText, Reserve;
	TSharedPtr<STPFieldReticle> Reticle;
	TSharedPtr<STextBlock> Location, Objective, ObjectiveDetail, VitalText, ShieldText, Weapon, Ammo, AlertText, Notice;
	TSharedPtr<SProgressBar> Health, Shield;
	TArray<TSharedPtr<STextBlock>> Abilities;
	TArray<TSharedPtr<SWidget>> AbilityTiles;
	TArray<TSharedPtr<SImage>> AbilityImages;
	TArray<TSharedPtr<struct FSlateDynamicImageBrush>> AbilityIcons;
	TWeakObjectPtr<APawn> LastPawn;
	float PreviousVital = 0;
	float HurtUntil = -1;
};
