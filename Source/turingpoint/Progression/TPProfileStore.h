#pragma once

#include "Progression/TPProfile.h"

enum class ETPProfileLoadResult : uint8 { Found, Missing, Error };

/** Server-side persistence adapter. Save must compare the revision and atomically publish a whole profile. */
class TURINGPOINT_API ITPProfileStore
{
public:
	virtual ~ITPProfileStore() = default;
	virtual ETPProfileLoadResult Load(const FString& Key, FTPPlayerProfile& OutProfile) = 0;
	virtual bool Save(const FString& Key, int64 ExpectedRevision, const FTPPlayerProfile& Profile) = 0;

	static FString KeyForIdentity(const FString& Identity);
	static TSharedRef<ITPProfileStore> CreateLocal(const FString& Directory);
};
