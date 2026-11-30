#pragma once

#include "Progression/TPProfile.h"
#include "Widgets/SCompoundWidget.h"

class ATPExpeditionController;
class UTPProgressionComponent;
class SScrollBox;
class SVerticalBox;
class STextBlock;

enum class ETPFieldPage : uint8 { Destinations, Fireteam, Character, Inventory, Exchange, Journal, Settings, Count };

class STPFieldMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ATPExpeditionController>, Controller)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open();
	void SelectPage(ETPFieldPage NewPage);
	void Refresh();
	void SetNotice(const FString& Message);
	bool HandleKey(FKey Key);

private:
	TWeakObjectPtr<ATPExpeditionController> Owner;
	TSharedPtr<SVerticalBox> Body;
	TSharedPtr<SScrollBox> Scroll;
	TSharedPtr<STextBlock> Heading, Banner, Summary;
	TArray<TSharedPtr<SWidget>> Tabs;
	TMap<FString, TSharedPtr<SWidget>> Actions;
	TArray<FString> ActionOrder;
	ETPFieldPage Page = ETPFieldPage::Destinations;
	FGuid ItemId;
	bool bVault = false;
	bool bConfirmDismantle = false;
	bool bConfirmLeave = false;
	FName Destination;
	int32 Difficulty = 1;
	int64 Revision = -1;
	FString ContextKey;
	FString LastNotice;
	FString SessionStatus;

	UTPProgressionComponent* Progression() const;
	void Rebuild(bool bResetScroll = false);
	void Focus(TSharedPtr<SWidget> Widget);
	TSharedPtr<SWidget> Focused() const;
	void Section(const FString& Title);
	void Line(const FString& Value);
	void Action(const FString& Key, const FString& Caption, TFunction<void()> Run, bool bEnabled = true, bool bSelected = false);
	void Request(ETPProfileAction Kind, FName Id = NAME_None, FGuid Instance = {});
	void Character();
	void Inventory();
	void Exchange();
	void Journal();
	void Destinations();
	void Fireteam();
	void Settings();
};
