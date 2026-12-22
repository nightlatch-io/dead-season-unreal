#include "World/DSUpdate.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#if PLATFORM_LINUX
#include <sys/stat.h>
#endif
DEFINE_LOG_CATEGORY_STATIC(LogDSUpdate, Log, All);
static const TCHAR* Home = TEXT("https://github.com/nightlatch-io/dead-season-unreal/releases/latest/download/");

FDSSha::FDSSha() { const uint32 I[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }; FMemory::Memcpy(H, I, 32); }
void FDSSha::Block(const uint8* P)
{
	static const uint32 K[64] = { 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
	auto R = [](uint32 X, int32 N) { return (X >> N) | (X << (32 - N)); }; uint32 W[64]; for (int32 I = 0; I < 16; ++I) W[I] = uint32(P[I * 4]) << 24 | uint32(P[I * 4 + 1]) << 16 | uint32(P[I * 4 + 2]) << 8 | P[I * 4 + 3];
	for (int32 I = 16; I < 64; ++I) W[I] = W[I - 16] + (R(W[I - 15], 7) ^ R(W[I - 15], 18) ^ (W[I - 15] >> 3)) + W[I - 7] + (R(W[I - 2], 17) ^ R(W[I - 2], 19) ^ (W[I - 2] >> 10));
	uint32 A = H[0], B = H[1], C = H[2], D = H[3], E = H[4], F = H[5], G = H[6], Z = H[7];
	for (int32 I = 0; I < 64; ++I) { const uint32 T1 = Z + (R(E, 6) ^ R(E, 11) ^ R(E, 25)) + ((E & F) ^ (~E & G)) + K[I] + W[I], T2 = (R(A, 2) ^ R(A, 13) ^ R(A, 22)) + ((A & B) ^ (A & C) ^ (B & C)); Z = G; G = F; F = E; E = D + T1; D = C; C = B; B = A; A = T1 + T2; }
	H[0] += A; H[1] += B; H[2] += C; H[3] += D; H[4] += E; H[5] += F; H[6] += G; H[7] += Z;
}
void FDSSha::Add(const uint8* D, int64 N) { while (N > 0) { const int32 O = int32(Total & 63), C = int32(FMath::Min<int64>(N, 64 - O)); if (C == 64) Block(D); else { FMemory::Memcpy(Buf + O, D, C); if (O + C == 64) Block(Buf); } Total += C; D += C; N -= C; } }
FString FDSSha::End() { const uint64 Bits = Total * 8; const uint8 One = 0x80, Zero = 0; Add(&One, 1); while ((Total & 63) != 56) Add(&Zero, 1); uint8 L[8]; for (int32 I = 0; I < 8; ++I) L[I] = uint8(Bits >> (56 - I * 8)); Add(L, 8); FString S; for (uint32 V : H) S += FString::Printf(TEXT("%08x"), V); return S; }
FString FDSSha::Of(const uint8* D, int64 N) { FDSSha S; S.Add(D, N); return S.End(); }
static FString ShaFile(const FString& P) { TUniquePtr<FArchive> F(IFileManager::Get().CreateFileReader(*P)); if (!F) return FString(); FDSSha S; TArray<uint8> B; B.SetNumUninitialized(1 << 20); for (int64 L = F->TotalSize(); L > 0; ) { const int64 N = FMath::Min<int64>(L, B.Num()); F->Serialize(B.GetData(), N); if (F->IsError()) return FString(); S.Add(B.GetData(), N); L -= N; } return S.End(); }

FDSUpdate& FDSUpdate::Get() { static TSharedRef<FDSUpdate> U = MakeShared<FDSUpdate>(); return *U; }
FString FDSUpdate::Version() { FString V; GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), V, GGameIni); return V; }
int32 FDSUpdate::Number(const FString& V) { TArray<FString> P; V.ParseIntoArray(P, TEXT(".")); int32 N = 0; for (int32 I = 0; I < 3; ++I) N = N * 1000 + (P.IsValidIndex(I) ? FMath::Clamp(FCString::Atoi(*P[I]), 0, 999) : 0); return N; }
bool FDSUpdate::SafePath(const FString& P) { if (P.IsEmpty() || P.Len() > 400 || P[0] == '/' || P[0] == '-' || P.Contains(TEXT("..")) || P.Contains(TEXT("//")) || P.EndsWith(TEXT("/")) || P.StartsWith(TEXT("update/"), ESearchCase::IgnoreCase)) return false; for (TCHAR C : P) if (C < 32 || C > 126 || C == ':' || C == '\\') return false; return true; }
FString FDSUpdate::Root() const { FString R = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("..")); FPaths::CollapseRelativeDirectories(R); return R; }
FString FDSUpdate::Status() const
{
	if (bReady) return FString::Printf(TEXT("Version %s is ready. Restart to play it."), *NewVersion); if (bBusy && Need > 0) return FString::Printf(TEXT("Getting version %s: %d%% of %d MB"), *NewVersion, int32(100 * Got / Need), int32(Need / 1000000) + 1); return Trouble;
}
bool FDSUpdate::Read(const FString& Text, TArray<FFile>& Out, FString& V, FString& Arc)
{
	FJson O; if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O || DSData::Num(O, TEXT("format")) != 1) return false; V = DSData::Str(O, TEXT("version")); Arc = DSData::Str(O, TEXT("archive")); if (Arc.Contains(TEXT("/")) || Arc.Contains(TEXT("\\"))) return false; TSet<FString> Seen;
	for (const FJson& J : DSData::Objs(O, TEXT("files")))
	{
		FFile F; F.Path = DSData::Str(J, TEXT("path")); F.Sha = DSData::Str(J, TEXT("sha256")); F.Size = int64(DSData::Num(J, TEXT("size"))); F.Offset = int64(DSData::Num(J, TEXT("offset"))); F.Packed = int64(DSData::Num(J, TEXT("packed"))); F.bPacked = DSData::Flag(J, TEXT("deflated")); F.bRun = DSData::Flag(J, TEXT("run"));
		if (!SafePath(F.Path) || F.Sha.Len() != 64 || F.Size < 0 || F.Packed < 0 || F.Offset < 0 || F.Size > (int64(8) << 30) || (F.bPacked && (F.Size > (int64(1) << 30) || F.Packed > (int64(1) << 30))) || Seen.Contains(F.Path.ToLower())) return false; Seen.Add(F.Path.ToLower());
		int64 To = 0; for (const FString& S : DSData::Strs(J, TEXT("parts"))) { FString L, H; if (!S.Split(TEXT(":"), &L, &H)) return false; FPart P; P.To = To; P.Len = FCString::Atoi64(*L); P.Sha = H; if (P.Len <= 0) return false; To += P.Len; F.Parts.Add(P); } if (F.Parts.Num() && (To != F.Size || F.bPacked)) return false; Out.Add(MoveTemp(F));
	}
	return Out.Num() > 0 && !V.IsEmpty();
}
void FDSUpdate::Fail(const TCHAR* Why) { UE_LOG(LogDSUpdate, Display, TEXT("Not updating: %s"), Why); bBusy = false; Spans.Empty(); Packed.Empty(); }
void FDSUpdate::Start(bool bWanted)
{
	if (!bWanted || bBusy || bReady || WITH_EDITOR || FParse::Param(FCommandLine::Get(), TEXT("NoUpdate"))) return;
	Base = Home; FString U; if (FParse::Value(FCommandLine::Get(), TEXT("UpdateFrom="), U) && U.StartsWith(TEXT("http://127.0.0.1:"))) Base = U;      // for trying updates on this computer
	IFileManager& FM = IFileManager::Get(); if (FM.FileExists(*(Root() / TEXT("update/plan.txt")))) return; FString Mine, V, A;
	if (!FFileHelper::LoadFileToString(Mine, *(Root() / TEXT("DeadSeason/installed.json"))) || !Read(Mine, Have, V, A)) return;                          // not a downloaded copy
	bBusy = true; Trouble.Empty(); const TCHAR* Name = PLATFORM_WINDOWS ? TEXT("update-windows.json") : TEXT("update-linux.json"); TWeakPtr<FDSUpdate> W = AsShared();
	Fetch(Base + Name, 0, 0, [W](bool bOk, const TArray<uint8>& D) { const TSharedPtr<FDSUpdate> T = W.Pin(); if (!T) return; if (!bOk || D.Num() > 32 * 1024 * 1024) return T->Fail(TEXT("no list to read")); const FUTF8ToTCHAR S(reinterpret_cast<const ANSICHAR*>(D.GetData()), D.Num()); T->Compare(FString(S.Length(), S.Get())); }, 2);
}
void FDSUpdate::Fetch(const FString& Url, int64 From, int64 Len, TFunction<void(bool, const TArray<uint8>&)> Then, int32 Try)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest(); R->SetURL(Url); R->SetVerb(TEXT("GET")); if (Len > 0) R->SetHeader(TEXT("Range"), FString::Printf(TEXT("bytes=%lld-%lld"), From, From + Len - 1)); TWeakPtr<FDSUpdate> W = AsShared();
	R->OnProcessRequestComplete().BindLambda([W, Url, From, Len, Then, Try](FHttpRequestPtr, FHttpResponsePtr P, bool bOk)
	{
		const TSharedPtr<FDSUpdate> T = W.Pin(); if (!T) return; const int32 Code = P ? P->GetResponseCode() : 0; const bool bGood = bOk && P && (Len > 0 ? Code == 206 && P->GetContent().Num() == Len : Code == 200); if (bGood) return Then(true, P->GetContent());
		if (Try >= 4 || Code == 404) return Then(false, {}); FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([W, Url, From, Len, Then, Try](float) { if (const TSharedPtr<FDSUpdate> X = W.Pin()) X->Fetch(Url, From, Len, Then, Try + 1); return false; }), 2.f * (1 << Try));
	});
	R->ProcessRequest();
}
void FDSUpdate::Compare(const FString& Text)
{
	TArray<FFile> Want; if (!Read(Text, Want, NewVersion, Archive)) return Fail(TEXT("the list is damaged")); if (Number(NewVersion) <= Number(Version())) return Fail(TEXT("this is the newest version")); IFileManager& FM = IFileManager::Get();
	FString Bad; if (FM.FileExists(*(Root() / TEXT("update/failed"))) && FFileHelper::LoadFileToString(Bad, *(Root() / TEXT("update/version"))) && Bad == NewVersion) return Fail(TEXT("that version didn't start here last time"));
	const FString Probe = Root() / TEXT("update/new/probe"); if (!FFileHelper::SaveStringToFile(TEXT("x"), *Probe)) { Trouble = FString::Printf(TEXT("Version %s is out, but this folder can't be changed."), *NewVersion); return Fail(TEXT("no permission to change the game folder")); } FM.Delete(*Probe);
	TMap<FString, const FFile*> Old; for (const FFile& F : Have) Old.Add(F.Path, &F); TSet<FString> Keep; Todo.Empty(); Gone.Empty(); Need = Got = 0; At = 0; int64 Room = 0; TSet<FString> Pieces; for (const FFile& F : Have) for (const FPart& P : F.Parts) Pieces.Add(P.Sha);
	for (const FFile& F : Want) { Keep.Add(F.Path.ToLower()); const FFile* const* O = Old.Find(F.Path); if (O && (*O)->Sha == F.Sha && FM.FileSize(*(Root() / F.Path)) == F.Size) continue; Todo.Add(F); Room += F.Size; if (F.Parts.Num()) { for (const FPart& P : F.Parts) if (!Pieces.Contains(P.Sha)) Need += P.Len; } else Need += F.Packed; }
	for (const FFile& F : Have) if (!Keep.Contains(F.Path.ToLower())) Gone.Add(F.Path);
	uint64 All = 0, Free = 0; if (FPlatformMisc::GetDiskTotalAndFreeSpace(Root(), All, Free) && Free < uint64(Room) + (uint64(1) << 30)) { Trouble = FString::Printf(TEXT("Version %s needs %d GB of free space."), *NewVersion, int32(Room >> 30) + 2); return Fail(TEXT("not enough disk space")); }
	FFileHelper::SaveStringToFile(NewVersion, *(Root() / TEXT("update/version"))); FM.Delete(*(Root() / TEXT("update/failed"))); UE_LOG(LogDSUpdate, Display, TEXT("Updating to %s: %d files, %lld MB to download, %d files to remove"), *NewVersion, Todo.Num(), Need / 1000000, Gone.Num()); Next();
}
void FDSUpdate::Next()                       // each file: use what's already here, download the rest, check it
{
	if (At >= Todo.Num()) return Finish(); const FFile F = Todo[At]; const FString Path = New(F), From = Root(); const TArray<FFile> Mine = F.Parts.Num() && !bWhole ? Have : TArray<FFile>(); TWeakPtr<FDSUpdate> W = AsShared();
	Async(EAsyncExecution::ThreadPool, [W, F, Path, From, Mine]
	{
		TArray<FSpan> Miss; IFileManager& FM = IFileManager::Get(); const bool bHere = FM.FileSize(*Path) == F.Size && ShaFile(Path) == F.Sha; bool bOk = true;
		if (!bHere && F.Parts.Num())
		{
			struct FAt { FString File; int64 Off; }; TMap<FString, FAt> Local; for (const FFile& M : Mine) for (const FPart& P : M.Parts) Local.Add(P.Sha, { From / M.Path, P.To }); TMap<FString, TUniquePtr<FArchive>> Open; TUniquePtr<FArchive> Out(FM.CreateFileWriter(*Path)); TArray<uint8> B; bOk = Out.IsValid();
			for (int32 I = 0; bOk && I < F.Parts.Num(); ++I)
			{
				const FPart& P = F.Parts[I]; B.SetNumZeroed(P.Len, EAllowShrinking::No); bool bGot = false;
				if (const FAt* L = Local.Find(P.Sha)) { TUniquePtr<FArchive>* In = Open.Find(L->File); if (!In) In = &Open.Add(L->File, TUniquePtr<FArchive>(FM.CreateFileReader(*L->File, FILEREAD_AllowWrite))); if (*In && L->Off + P.Len <= (*In)->TotalSize()) { (*In)->Seek(L->Off); (*In)->Serialize(B.GetData(), P.Len); bGot = !(*In)->IsError() && FDSSha::Of(B.GetData(), P.Len).Left(P.Sha.Len()) == P.Sha; } }
				if (!bGot) { FMemory::Memzero(B.GetData(), P.Len); if (Miss.Num() && Miss.Last().To + Miss.Last().Len == P.To && Miss.Last().Len + P.Len <= (8 << 20)) Miss.Last().Len += P.Len; else Miss.Add({ P.To, F.Offset + P.To, P.Len }); }
				Out->Serialize(B.GetData(), P.Len); bOk = !Out->IsError();
			}
			if (Out) bOk = Out->Close() && bOk;
		}
		else if (!bHere) for (int64 O = 0; O < F.Packed; O += 8 << 20) Miss.Add({ O, F.Offset + O, FMath::Min<int64>(8 << 20, F.Packed - O) });
		AsyncTask(ENamedThreads::GameThread, [W, bHere, bOk, Miss] { const TSharedPtr<FDSUpdate> T = W.Pin(); if (!T) return; if (!bOk) return T->Fail(TEXT("can't write the new files")); if (bHere) { ++T->At; T->bWhole = false; return T->Next(); } T->Spans = Miss; T->Packed.Reset(); T->Span(); });
	});
}
void FDSUpdate::Span()
{
	const FFile F = Todo[At]; const FString Path = New(F); TWeakPtr<FDSUpdate> W = AsShared();
	if (Spans.Num()) { const FSpan S = Spans[0]; Spans.RemoveAt(0); return Fetch(Base + Archive, S.From, S.Len, [W, S, F, Path](bool bOk, const TArray<uint8>& D)
	{
		const TSharedPtr<FDSUpdate> T = W.Pin(); if (!T) return; if (!bOk) return T->Fail(TEXT("the download stopped")); T->Got = FMath::Min(T->Got + S.Len, T->Need);
		if (F.Parts.Num()) { TUniquePtr<IFileHandle> H(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, true)); if (!H || !H->Seek(S.To) || !H->Write(D.GetData(), D.Num())) return T->Fail(TEXT("can't write the new files")); } else T->Packed.Append(D); T->Span();
	}); }
	Async(EAsyncExecution::ThreadPool, [W, F, Path, Raw = MoveTemp(Packed)]
	{
		bool bOk = true; if (!F.Parts.Num()) { TArray<uint8> Out; if (F.bPacked) { Out.SetNumUninitialized(F.Size); bOk = FCompression::UncompressMemory(NAME_Zlib, Out.GetData(), F.Size, Raw.GetData(), Raw.Num(), COMPRESS_NoFlags, -15); } bOk = bOk && FFileHelper::SaveArrayToFile(F.bPacked ? Out : Raw, *Path); }
		bOk = bOk && ShaFile(Path) == F.Sha;
#if PLATFORM_LINUX
		if (bOk && F.bRun) chmod(TCHAR_TO_UTF8(*Path), 0755);
#endif
		AsyncTask(ENamedThreads::GameThread, [W, bOk, F] { const TSharedPtr<FDSUpdate> T = W.Pin(); if (!T) return; if (!bOk) { IFileManager::Get().Delete(*T->New(F)); if (T->bWhole || !F.Parts.Num()) return T->Fail(TEXT("a file didn't match its checksum")); T->bWhole = true; return T->Next(); } T->bWhole = false; ++T->At; T->Next(); });
	}); Packed.Reset();
}
void FDSUpdate::Finish()
{
	FString L; for (const FFile& F : Todo) L += F.Path + TEXT("\n"); for (const FString& G : Gone) L += TEXT("-") + G + TEXT("\n"); L += TEXT("end\n"); const FString P = Root() / TEXT("update/plan.txt"); bBusy = false;
	if (!Todo.Num() || !FFileHelper::SaveStringToFile(L, *(P + TEXT(".part")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !IFileManager::Get().Move(*P, *(P + TEXT(".part")))) return Fail(TEXT("can't write the new files")); bReady = true; UE_LOG(LogDSUpdate, Display, TEXT("Version %s is ready"), *NewVersion);
}
void FDSUpdate::ReachedTitle() { const FString U = Root() / TEXT("update"); IFileManager& FM = IFileManager::Get(); if (WITH_EDITOR || !FM.FileExists(*(U / TEXT("applied.txt")))) return; FM.Delete(*(U / TEXT("applied.txt"))); FM.Delete(*(U / TEXT("tries"))); FM.DeleteDirectory(*(U / TEXT("old")), false, true); FM.DeleteDirectory(*(U / TEXT("new")), false, true); UE_LOG(LogDSUpdate, Display, TEXT("Now running %s"), *Version()); }
void FDSUpdate::Restart() { FString A = FCommandLine::GetOriginal(); FString Pid = FString::Printf(TEXT(" -DSWait=%u"), FPlatformProcess::GetCurrentProcessId()); FProcHandle H = FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *(A + Pid), true, false, false, nullptr, 0, nullptr, nullptr); if (H.IsValid()) FPlatformMisc::RequestExit(false); }
