#include "Rules/DSData.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDSData, Log, All);

namespace DSData
{
static TMap<FString, TArray<FJson>> Lists;
static TMap<FString, TMap<FString, FJson>> Index;
static bool bLoaded = false;
static FMods ModInfo;
static uint32 Print = 0;
static TMap<FString, FJson> AsItems;                        // a weapon carried as an item

/** Lays B over A: objects field by field, everything else replaced. */
static void Merge(const FJson& A, const FJson& B)
{
	for (const auto& P : B->Values)
	{
		const FString K(*P.Key); const TSharedPtr<FJsonObject> *Old, *New;
		if (P.Value->TryGetObject(New) && A->TryGetObjectField(K, Old)) { FJson C = MakeShared<FJsonObject>(); C->Values = (*Old)->Values; Merge(C, *New); A->SetObjectField(K, C); }
		else A->SetField(K, P.Value);
	}
}
static FJson Read(const FString& File, FString& Why)
{
	FString Text; FJson Root; if (IFileManager::Get().FileSize(*File) > 16 * 1024 * 1024) { Why = TEXT("too big"); return nullptr; }
	if (!FFileHelper::LoadFileToString(Text, *File)) { Why = TEXT("can't be read"); return nullptr; }
	Text.ReplaceInline(TEXT("\r"), TEXT("")); Print = FCrc::StrCrc32(*Text, Print); TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(Text); if (!FJsonSerializer::Deserialize(R, Root) || !Root) { Why = R->GetErrorMessage(); if (Why.IsEmpty()) Why = TEXT("not a JSON object"); return nullptr; }
	return Root;
}
static void AddFile(const FJson& Root, const FString& Mod)
{
	for (const auto& Pair : Root->Values)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr; const FString Kind(*Pair.Key); auto& L = Lists.FindOrAdd(Kind);
		if (Pair.Value->Type == EJson::Object) { if (!Mod.IsEmpty() && L.Num()) Merge(L[0], Pair.Value->AsObject()); else L.Add(Pair.Value->AsObject()); continue; }
		if (!Pair.Value->TryGetArray(Arr)) continue; auto& Ix = Index.FindOrAdd(Kind);
		for (const auto& V : *Arr)
		{
			const TSharedPtr<FJsonObject>* O; if (!V->TryGetObject(O)) continue; const FString Id = Str(*O, TEXT("id"));
			if (Mod.IsEmpty()) { L.Add(*O); Ix.Add(Id, *O); continue; }
			if (Id.IsEmpty()) { ModInfo.Problems.Add(FString::Printf(TEXT("%s: something in \"%s\" has no id"), *Mod, *Kind)); continue; }
			const FJson* Old = Ix.Find(Id);
			if (Flag(*O, TEXT("remove"))) { if (Old) { const FJson Gone = *Old; L.Remove(Gone); Ix.Remove(Id); } }
			else if (Old) Merge(*Old, *O); else { L.Add(*O); Ix.Add(Id, *O); }
		}
	}
}
TArray<FString> ModFolders()
{
	TArray<FString> F; FString Only; if (FParse::Value(FCommandLine::Get(), TEXT("ModDir="), Only)) { F.Add(Only); return F; }
#if !WITH_EDITOR
	F.Add(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Mods")));       // next to the game
#endif
	F.Add(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Mods"))); return F;
}
/** Points at things that don't exist would only show up later as something missing, so say so now. */
static void Check()
{
	auto Miss = [](const TCHAR* Kind, const FString& Id) { return !Id.IsEmpty() && !Entry(Kind, Id); }; auto Bad = [](const FString& T) { if (ModInfo.Problems.Num() < 40) ModInfo.Problems.AddUnique(T); };
	auto Item = [&](const FString& Who, const FString& Id) { if (Miss(TEXT("items"), Id) && Miss(TEXT("weapons"), Id)) Bad(FString::Printf(TEXT("%s uses an unknown item, %s"), *Who, *Id)); };
	for (const FJson& W : List(TEXT("weapons"))) if (Has(W, TEXT("ammo"))) Item(Str(W, TEXT("id")), Str(W, TEXT("ammo")));
	for (const FJson& T : List(TEXT("loot_tables"))) for (const FJson& E : Objs(T, TEXT("entries"))) Item(Str(T, TEXT("id")), Str(E, TEXT("item")));
	for (const FJson& B : List(TEXT("buildings"))) for (const FJson& L : Objs(B, TEXT("levels"))) for (const auto& C : Counts(L, TEXT("cost"))) Item(Str(B, TEXT("id")), C.Key);
	for (const FJson& S : List(TEXT("survivors"))) for (const FString& W : Strs(S, TEXT("weapons"))) if (Miss(TEXT("weapons"), W)) Bad(FString::Printf(TEXT("%s has an unknown weapon, %s"), *Str(S, TEXT("id")), *W));
	for (const FJson& E : List(TEXT("enemies"))) { if (Miss(TEXT("behaviors"), Str(E, TEXT("behavior")))) Bad(FString::Printf(TEXT("%s has an unknown behavior, %s"), *Str(E, TEXT("id")), *Str(E, TEXT("behavior")))); if (Miss(TEXT("loot_tables"), Str(E, TEXT("loot_table")))) Bad(FString::Printf(TEXT("%s has an unknown loot table, %s"), *Str(E, TEXT("id")), *Str(E, TEXT("loot_table")))); }
	for (const FJson& A : List(TEXT("areas")))
	{
		for (const FJson& S : Objs(A, TEXT("spawns"))) if (Miss(TEXT("enemies"), Str(S, TEXT("enemy")))) Bad(FString::Printf(TEXT("%s has an unknown enemy, %s"), *Str(A, TEXT("id")), *Str(S, TEXT("enemy"))));
		for (const FJson& I : Objs(A, TEXT("interactables"))) { if (Miss(TEXT("loot_tables"), Str(I, TEXT("loot_table")))) Bad(FString::Printf(TEXT("%s has an unknown loot table, %s"), *Str(A, TEXT("id")), *Str(I, TEXT("loot_table")))); if (Miss(TEXT("survivors"), Str(I, TEXT("survivor")))) Bad(FString::Printf(TEXT("%s has an unknown survivor, %s"), *Str(A, TEXT("id")), *Str(I, TEXT("survivor")))); }
	}
	for (const FJson& Q : List(TEXT("quests"))) for (const FString& N : Strs(Obj(Q, TEXT("rewards")), TEXT("start"))) if (Miss(TEXT("quests"), N)) Bad(FString::Printf(TEXT("%s starts an unknown task, %s"), *Str(Q, TEXT("id")), *N));
}
FString Fingerprint() { Load(); return FString::Printf(TEXT("%08x"), Print); }
const FMods& Mods() { Load(); return ModInfo; }
void Reload() { Lists.Empty(); Index.Empty(); AsItems.Empty(); ModInfo = FMods(); Print = 0; bLoaded = false; Load(); }
void Load()
{
	if (bLoaded) return;
	bLoaded = true; IFileManager& FM = IFileManager::Get(); FString Why;
	TArray<FString> Files; FM.FindFilesRecursive(Files, *(FPaths::ProjectContentDir() / TEXT("Data")), TEXT("*.json"), true, false); Files.Sort();
	for (const FString& File : Files) if (const FJson Root = Read(File, Why)) AddFile(Root, FString()); else UE_LOG(LogDSData, Error, TEXT("Can't read %s: %s"), *File, *Why);
	for (const FString& Dir : ModFolders())
	{
		TArray<FString> Subs; FM.FindFiles(Subs, *(Dir / TEXT("*")), false, true); Subs.Sort();
		for (const FString& Sub : Subs)
		{
			const FString Path = Dir / Sub; FString Name = Sub; const FString Info = Path / TEXT("mod.json");
			if (FM.FileExists(*Info)) { if (const FJson I = Read(Info, Why)) { if (!Flag(I, TEXT("enabled"), true)) continue; Name = Str(I, TEXT("name"), Sub).Left(60); } else ModInfo.Problems.Add(Sub + TEXT("/mod.json: ") + Why); }
			TArray<FString> Own; FM.FindFilesRecursive(Own, *Path, TEXT("*.json"), true, false); Own.Sort(); ModInfo.Loaded.Add(Name);
			for (const FString& File : Own) if (FPaths::GetCleanFilename(File) != TEXT("mod.json")) { if (const FJson Root = Read(File, Why)) AddFile(Root, Name); else ModInfo.Problems.Add(Sub / FPaths::GetCleanFilename(File) + TEXT(": ") + Why); }
		}
	}
	if (ModInfo.Loaded.Num()) Check();
	UE_LOG(LogDSData, Display, TEXT("Loaded %d data files, %d kinds, %d mods"), Files.Num(), Lists.Num(), ModInfo.Loaded.Num());
	for (const FString& P : ModInfo.Problems) UE_LOG(LogDSData, Warning, TEXT("Mod problem: %s"), *P);
}

const TArray<FJson>& List(const FString& Kind) { Load(); return Lists.FindOrAdd(Kind); }
FJson Entry(const FString& Kind, const FString& Id)
{
	Load();
	const auto* M = Index.Find(Kind); const FJson* O = M ? M->Find(Id) : nullptr;
	return O ? *O : nullptr;
}
FJson Item(const FString& Id)
{
	if (FJson I = Entry(TEXT("items"), Id)) return I;
	if (FJson* Known = AsItems.Find(Id)) return *Known;
	FJson W = Weapon(Id);
	if (!W) return nullptr;
	FJson I = MakeShared<FJsonObject>();
	I->SetStringField(TEXT("id"), Id); I->SetStringField(TEXT("name"), Str(W, TEXT("name"))); I->SetStringField(TEXT("category"), TEXT("weapon"));
	I->SetNumberField(TEXT("weight"), Num(W, TEXT("weight"), 1.5)); I->SetStringField(TEXT("desc"), Str(W, TEXT("desc")));
	return AsItems.Add(Id, I);
}
FString ItemName(const FString& Id) { return Str(Item(Id), TEXT("name"), Id); }

bool Has(const FJson& O, const TCHAR* K) { return O && O->HasField(K); }
double Num(const FJson& O, const TCHAR* K, double D) { double V; return O && O->TryGetNumberField(K, V) ? V : D; }
FString Str(const FJson& O, const TCHAR* K, const FString& D) { FString V; return O && O->TryGetStringField(K, V) ? V : D; }
bool Flag(const FJson& O, const TCHAR* K, bool D) { bool V; return O && O->TryGetBoolField(K, V) ? V : D; }
FJson Obj(const FJson& O, const TCHAR* K) { const TSharedPtr<FJsonObject>* V; return O && O->TryGetObjectField(K, V) ? *V : nullptr; }
template <typename T, typename F> static TArray<T> Each(const FJson& O, const TCHAR* K, F Get)
{
	TArray<T> Out; const TArray<TSharedPtr<FJsonValue>>* A;
	if (O && O->TryGetArrayField(K, A)) for (const auto& V : *A) Get(V, Out);
	return Out;
}
TArray<FJson> Objs(const FJson& O, const TCHAR* K) { return Each<FJson>(O, K, [](auto& V, auto& Out) { const TSharedPtr<FJsonObject>* P; if (V->TryGetObject(P)) Out.Add(*P); }); }
TArray<FString> Strs(const FJson& O, const TCHAR* K) { return Each<FString>(O, K, [](auto& V, auto& Out) { FString S; if (V->TryGetString(S)) Out.Add(S); }); }
TArray<double> Nums(const FJson& O, const TCHAR* K) { return Each<double>(O, K, [](auto& V, auto& Out) { double N; if (V->TryGetNumber(N)) Out.Add(N); }); }
FVector2D Vec2(const FJson& O, const TCHAR* K, FVector2D D) { const auto N = Nums(O, K); return N.Num() >= 2 ? FVector2D(N[0], N[1]) : D; }
TMap<FString, int32> Counts(const FJson& O, const TCHAR* K)
{
	TMap<FString, int32> Out;
	if (FJson M = Obj(O, K)) for (const auto& P : M->Values) { double N; if (P.Value->TryGetNumber(N)) Out.Add(FString(*P.Key), FMath::RoundToInt(N)); }
	return Out;
}
}
