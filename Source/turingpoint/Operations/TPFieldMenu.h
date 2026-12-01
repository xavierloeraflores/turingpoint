#pragma once

#include "Progression/TPProfile.h"
#include "Widgets/SCompoundWidget.h"

class ATPExpeditionController;
class UTPProgressionComponent;
class SScrollBox;
class SVerticalBox;
class STextBlock;

enum class ETPFieldPage : uint8 { Armory, Developer, Fireteam, Exchange, Journal, Settings, Count };

enum class ETPArmorySection : uint8 { Equipment, Character, Inventory, Abilities, Count };

class STPFieldMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STPFieldMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ATPExpeditionController>, Controller)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void Open();
	void Close();
	void SelectPage(ETPFieldPage NewPage);
	void Refresh(bool bResetScroll = false);
	void SetNotice(const FString& Message);
	bool HandleKey(FKey Key);

private:
	TWeakObjectPtr<ATPExpeditionController> Owner;
	TSharedPtr<SVerticalBox> Body;
	TSharedPtr<SScrollBox> Scroll;
	TSharedPtr<STextBlock> Heading, Banner, Summary, Register;
	TArray<TSharedPtr<SWidget>> Tabs;
	TSharedPtr<SWidget> ManageItems;
	TMap<FString, TSharedPtr<SWidget>> Actions;
	TArray<FString> ActionOrder;
	ETPFieldPage Page = ETPFieldPage::Armory;
	ETPArmorySection ArmorySection = ETPArmorySection::Equipment;
	void SelectArmorySection(ETPArmorySection Section);
	int32 SelectedSlot = 0;
	bool bDestinationPicker = false;
	bool bWeaponDetails = false;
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
	void Abilities();
	void Armory();
	TSharedRef<SWidget> Control(const FString& Key, const FString& Caption, TFunction<void()> Run, bool bSelected = false,
		TSharedPtr<SWidget> Content = nullptr);
	void Inventory();
	void Exchange();
	void Journal();
	void Destinations();
	void Fireteam();
	void Settings();
};
