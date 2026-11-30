#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TPFieldInterface.generated.h"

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
	bool bMenuOpen = false;
};
