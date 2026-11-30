#pragma once

#include "Widgets/SCompoundWidget.h"

class ATPExpeditionController;
class ATPActivityDirector;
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
	TSharedPtr<STPFieldReticle> Reticle;
	TSharedPtr<STextBlock> Location, Objective, ObjectiveDetail, VitalText, ShieldText, Weapon, Ammo, AlertText, Notice;
	TSharedPtr<SProgressBar> Health, Shield;
	TArray<TSharedPtr<STextBlock>> Abilities;
	TWeakObjectPtr<APawn> LastPawn;
	float PreviousVital = 0;
	float HurtUntil = -1;
};
