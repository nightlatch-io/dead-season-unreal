#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Rules/DSData.h"

/** SHA-256, for checking downloads. */
struct FDSSha { FDSSha(); void Add(const uint8* D, int64 N); FString End(); static FString Of(const uint8* D, int64 N); private: void Block(const uint8* P); uint32 H[8]; uint8 Buf[64]; uint64 Total = 0; };

/**
 * Looks for a newer version, downloads only the parts that changed, checks them and leaves them for DSBoot.cpp to swap in at the next start.
 * Anything going wrong leaves the installed version as it was. Saved games are never touched.
 */
class FDSUpdate : public TSharedFromThis<FDSUpdate>
{
public:
	static FDSUpdate& Get(); void Start(bool bWanted); void ReachedTitle(); void Restart();
	FString Status() const; bool Ready() const { return bReady; } static FString Version(); static int32 Number(const FString& V); static bool SafePath(const FString& P);
private:
	struct FPart { int64 To = 0, Len = 0; FString Sha; };                                             // a piece of a big file
	struct FFile { FString Path, Sha; int64 Size = 0, Offset = 0, Packed = 0; bool bPacked = false, bRun = false; TArray<FPart> Parts; };
	struct FSpan { int64 To, From, Len; };                                                              // where in the new file, where in the archive
	static bool Read(const FString& Text, TArray<FFile>& Out, FString& V, FString& Archive); FString Root() const; FString New(const FFile& F) const { return Root() / TEXT("update/new") / F.Path; }
	void Fetch(const FString& Url, int64 From, int64 Len, TFunction<void(bool, const TArray<uint8>&)> Then, int32 Try = 0); void Compare(const FString& Text); void Next(); void Span(); void Finish(); void Fail(const TCHAR* Why);
	FString Base, Archive, NewVersion, Trouble; TArray<FFile> Todo; TArray<FString> Gone; TArray<FSpan> Spans; TArray<uint8> Packed; int64 Need = 0, Got = 0; int32 At = 0; bool bReady = false, bBusy = false, bWhole = false; TArray<FFile> Have; FTSTicker::FDelegateHandle Later;
};
