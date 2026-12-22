#include "Rules/DSData.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDSData, Log, All);

namespace DSData
{
static TMap<FString, TArray<FJson>> Lists;
static TMap<FString, TMap<FString, FJson>> Index;
static bool bLoaded = false;

void Load()
{
	if (bLoaded) return;
	bLoaded = true;
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(FPaths::ProjectContentDir() / TEXT("Data")), TEXT("*.json"), true, false);
	Files.Sort();
	for (const FString& File : Files)
	{
		FString Text; FJson Root;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			UE_LOG(LogDSData, Error, TEXT("Can't read %s"), *File);
			continue;
		}
		for (const auto& Pair : Root->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr;
			const FString Kind(*Pair.Key);
			if (Pair.Value->Type == EJson::Object) { Lists.FindOrAdd(Kind).Add(Pair.Value->AsObject()); continue; }
			if (!Pair.Value->TryGetArray(Arr)) continue;
			for (const auto& V : *Arr)
			{
				const TSharedPtr<FJsonObject>* O;
				if (!V->TryGetObject(O)) continue;
				Lists.FindOrAdd(Kind).Add(*O);
				Index.FindOrAdd(Kind).Add(Str(*O, TEXT("id")), *O);
			}
		}
	}
	UE_LOG(LogDSData, Display, TEXT("Loaded %d data files, %d kinds"), Files.Num(), Lists.Num());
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
	static TMap<FString, FJson> AsItems;                    // a weapon carried as an item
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
