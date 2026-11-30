#pragma once

#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace TPFieldStyle
{
	inline const FLinearColor Ink(.018f, .032f, .040f, .94f);
	inline const FLinearColor Surface(.054f, .085f, .097f);
	inline const FLinearColor Paper(.92f, .96f, .96f);
	inline const FLinearColor Muted(.58f, .73f, .75f);
	inline const FLinearColor Signal(.32f, .94f, .78f);
	inline const FLinearColor Amber(1.f, .72f, .32f);
	inline const FLinearColor Alert(1.f, .35f, .30f);

	inline const FLinearColor Charcoal(FColor(36, 37, 33));
	inline const FLinearColor Stock(FColor(238, 235, 222));
	inline const FLinearColor Tile(FColor(213, 210, 197));
	inline const FLinearColor Orange(FColor(255, 91, 37));
	inline const FLinearColor Hairline(FColor(157, 157, 144));

	inline TSharedRef<SBorder> Fill(FLinearColor Color, TSharedRef<SWidget> Content, FMargin Padding = FMargin(0))
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Color).Padding(Padding)[ Content ];
	}

	inline TSharedRef<STextBlock> Caption(const FString& Value, FLinearColor Color = Charcoal)
	{
		return SNew(STextBlock).Text(FText::FromString(Value.ToUpper()))
			.Font(FCoreStyle::GetDefaultFontStyle("Mono", 10)).ColorAndOpacity(Color);
	}

	inline TSharedRef<SWidget> Rule(FLinearColor Color = Hairline)
	{
		return SNew(SBox).HeightOverride(1)[ Fill(Color, SNullWidget::NullWidget) ];
	}

	inline FString Name(FName Id)
	{
		return Id.IsNone() ? FString() : FName::NameToDisplayString(Id.ToString(), false);
	}

	inline TSharedRef<STextBlock> Label(const FString& Value, int32 Size = 14,
		FLinearColor Color = Paper, bool bBold = false)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Value))
			.Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
			.ColorAndOpacity(Color).AutoWrapText(true);
	}

	inline TSharedRef<SBorder> Panel(TSharedRef<SWidget> Content, FMargin Padding = FMargin(14, 10))
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Ink).Padding(Padding)[ Content ];
	}
}
