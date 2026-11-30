#pragma once

#include "Engine/StaticMesh.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Misc/Paths.h"

namespace TPFieldStyle
{
	inline const FSlateBrush* WeaponIcon(const UStaticMesh* Model)
	{
		static const TMap<FName, TSharedPtr<FSlateDynamicImageBrush>> Icons = [] {
			TMap<FName, TSharedPtr<FSlateDynamicImageBrush>> Result;
			for (const TCHAR* Mesh : { TEXT("SM_Rifle"), TEXT("SM_GrenadeLauncher"), TEXT("SM_ArcLance"), TEXT("SM_Pistol") })
			{
				const FString File = FPaths::ProjectContentDir() / TEXT("Slate/Armory") / (FString(Mesh) + TEXT(".png"));
				Result.Add(FName(Mesh), MakeShared<FSlateDynamicImageBrush>(FName(*File), FVector2D(88, 37)));
			}
			return Result;
		}();
		if (Model)
			if (const auto* Icon = Icons.Find(Model->GetFName())) return Icon->Get();
		return Icons.FindChecked(TEXT("SM_Rifle")).Get();
	}
}
