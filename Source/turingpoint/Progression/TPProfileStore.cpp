#include "Progression/TPProfileStore.h"

#include "HAL/CriticalSection.h"
#include "HAL/FileManager.h"
#include "Hash/Blake3.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

namespace
{
	constexpr uint32 Format = 1;
	constexpr int64 MaxProfileBytes = 2 * 1024 * 1024;

	bool IsProfileKey(const FString& Key)
	{
		if (Key.Len() != 64) return false;
		for (TCHAR C : Key)
		{
			if (!FChar::IsHexDigit(C)) return false;
		}
		return true;
	}

	class FTPLocalProfileStore final : public ITPProfileStore
	{
	public:
		explicit FTPLocalProfileStore(FString InDirectory) : Directory(MoveTemp(InDirectory)) {}

		virtual ETPProfileLoadResult Load(const FString& Key, FTPPlayerProfile& OutProfile) override
		{
			if (!IsProfileKey(Key)) return ETPProfileLoadResult::Error;
			FSystemWideCriticalSection Lock(TEXT("TuringPointProfile_") + Key, FTimespan::FromMilliseconds(75));
			return Lock.IsValid() ? ReadLatest(Key, OutProfile) : ETPProfileLoadResult::Error;
		}

		virtual bool Save(const FString& Key, int64 ExpectedRevision, const FTPPlayerProfile& Profile) override
		{
			if (!IsProfileKey(Key) || ExpectedRevision < 0 || ExpectedRevision >= MAX_int64 ||
				Profile.Revision != ExpectedRevision + 1) return false;

			FSystemWideCriticalSection Lock(TEXT("TuringPointProfile_") + Key, FTimespan::FromMilliseconds(75));
			if (!Lock.IsValid()) return false;

			FTPPlayerProfile Current;
			const ETPProfileLoadResult Result = ReadLatest(Key, Current);
			if (Result == ETPProfileLoadResult::Error || Current.Revision != ExpectedRevision) return false;

			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			uint32 Version = Format;
			FString BoundKey = Key;
			Writer << Version << BoundKey;
			FObjectAndNameAsStringProxyArchive Archive(Writer, false);
			FTPPlayerProfile::StaticStruct()->SerializeItem(Archive, const_cast<FTPPlayerProfile*>(&Profile), nullptr);
			FBlake3Hash Hash = FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num());
			Writer.Serialize(Hash.GetBytes(), sizeof(Hash.GetBytes()));
			if (Writer.IsError() || Bytes.Num() > MaxProfileBytes) return false;

			// Only replace the older generation. Even a crash between delete and rename leaves the current file.
			const FString Target = Slot(Key, Profile.Revision % 2);
			const FString Temp = Target + TEXT(".tmp");
			IFileManager& Files = IFileManager::Get();
			if (!Files.MakeDirectory(*Directory, true) || !FFileHelper::SaveArrayToFile(Bytes, *Temp)) return false;
			return Files.Move(*Target, *Temp, true, false, false, true);
		}

	private:
		FString Directory;

		FString Slot(const FString& Key, int32 Index) const
		{
			return FPaths::Combine(Directory, Key + (Index == 0 ? TEXT(".a") : TEXT(".b")));
		}

		ETPProfileLoadResult ReadLatest(const FString& Key, FTPPlayerProfile& Out) const
		{
			Out = {};
			bool bFoundFile = false;
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const FString File = Slot(Key, Index);
				const int64 Size = IFileManager::Get().FileSize(*File);
				if (Size < 0) continue;
				bFoundFile = true;
				constexpr int32 DigestSize = sizeof(FBlake3Hash::ByteArray);
				TArray<uint8> Bytes;
				if (Size <= DigestSize || Size > MaxProfileBytes || !FFileHelper::LoadFileToArray(Bytes, *File) ||
					Bytes.Num() != Size) continue;
				const int32 PayloadSize = Bytes.Num() - DigestSize;
				const FBlake3Hash Hash = FBlake3::HashBuffer(Bytes.GetData(), PayloadSize);
				if (FMemory::Memcmp(Hash.GetBytes(), Bytes.GetData() + PayloadSize, DigestSize) != 0) continue;

				FMemoryReader Reader(Bytes);
				Reader.SetLimitSize(PayloadSize);
				Reader.ArMaxSerializeSize = MaxProfileBytes;
				uint32 Version = 0;
				FString BoundKey;
				Reader << Version << BoundKey;
				// Preserve data written by another version or copied from another identity.
				if (Version != Format || BoundKey != Key) return ETPProfileLoadResult::Error;
				FObjectAndNameAsStringProxyArchive Archive(Reader, false);
				FTPPlayerProfile Candidate;
				FTPPlayerProfile::StaticStruct()->SerializeItem(Archive, &Candidate, nullptr);
				if (!Reader.IsError() && Reader.Tell() == PayloadSize && Candidate.Revision > Out.Revision &&
					Candidate.Revision % 2 == Index) Out = MoveTemp(Candidate);
			}
			if (Out.Revision > 0) return ETPProfileLoadResult::Found;
			return bFoundFile ? ETPProfileLoadResult::Error : ETPProfileLoadResult::Missing;
		}
	};
}

FString ITPProfileStore::KeyForIdentity(const FString& Identity)
{
	const FTCHARToUTF8 Utf8(*Identity, Identity.Len());
	const FBlake3Hash Key = FBlake3::HashBuffer(Utf8.Get(), Utf8.Length());
	return BytesToHex(Key.GetBytes(), sizeof(Key.GetBytes()));
}

TSharedRef<ITPProfileStore> ITPProfileStore::CreateLocal(const FString& Directory)
{
	return MakeShared<FTPLocalProfileStore>(Directory);
}
