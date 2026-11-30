#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Progression/TPProfile.h"
#include "TPFieldInterface.generated.h"

class STPFieldHUD;
class STPFieldMenu;
class SDPIScaler;
class ATPActivityDirector;
class UTPProgressionComponent;

/** Locally owned expedition HUD and director. Gameplay changes go through the owning server APIs. */
UCLASS()
class UTPFieldInterface : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetMenuOpen(bool bOpen);
	bool IsMenuOpen() const { return bMenuOpen; }
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override;
private:
	UFUNCTION() void ActionResult(ETPProfileAction Action, bool bSuccess);
	void DisplayNotice(const FString& Message);
	void UpdateProfileFeedback(const UTPProgressionComponent& Progression);
	TSharedPtr<STPFieldHUD> HUD;
	TSharedPtr<STPFieldMenu> Menu;
	TSharedPtr<SDPIScaler> Scaler;
	TWeakObjectPtr<ATPActivityDirector> Director;
	TWeakObjectPtr<UTPProgressionComponent> BoundProgression;
	double NoticeExpires = 0;
	int64 LastProfileRevision = 0;
	int32 LastXP = 0, LastGearCount = 0, LastLoreCount = 0;
	FName LastDialogue;
	float SampleDelay = 0;
	bool bMenuOpen = false;
};
