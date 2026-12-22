#include "Rules/DSItems.h"
using namespace DSData;
double FDSStack::Weight() const { return Num(Item(Id), TEXT("weight"), 0.5) * Count; }
bool FDSStack::Weapon() const { return Str(Item(Id), TEXT("category")) == TEXT("weapon"); }
double FDSStack::Condition() const { const double M = Num(DSData::Weapon(Id), TEXT("durability"), -1); return M <= 0 || Uses < 0 ? 1 : FMath::Clamp(Uses / M, 0.0, 1.0); }
FJson FDSStack::Json() const { FJson O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("id"), Id); O->SetNumberField(TEXT("n"), Count); if (Expires) O->SetNumberField(TEXT("rots"), Expires); if (Uses >= 0) O->SetNumberField(TEXT("uses"), Uses); if (Rounds) O->SetNumberField(TEXT("rounds"), Rounds); return O; }
bool FDSStack::From(const FJson& O, FDSStack& S)
{
	auto I = [&](const TCHAR* K, double D, double A, double B) { const double V = DSData::Num(O, K, D); return int32(FMath::IsFinite(V) ? FMath::Clamp(V, A, B) : D); };
	S.Id = Str(O, TEXT("id")); if (!Item(S.Id)) return false; S.Count = I(TEXT("n"), 1, 0, 99999); S.Expires = I(TEXT("rots"), 0, 0, 1e6); S.Uses = I(TEXT("uses"), -1, -1, FMath::Max(-1.0, DSData::Num(DSData::Weapon(S.Id), TEXT("durability"), -1))); S.Rounds = I(TEXT("rounds"), 0, 0, DSData::Num(DSData::Weapon(S.Id), TEXT("mag"))); return S.Count > 0;
}
int32 FDSStore::Count(const FString& Id) const { int32 N = 0; for (const FDSStack& S : All) if (S.Id == Id) N += S.Count; return N; }
int32 FDSStore::Total() const { int32 N = 0; for (const FDSStack& S : All) N += S.Count; return N; }
double FDSStore::Weight() const { double W = 0; for (const FDSStack& S : All) W += S.Weight(); return W; }
void FDSStore::Add(FDSStack S)
{
	if (S.Count <= 0 || S.Id.IsEmpty()) return; if (S.Weapon()) { const int32 N = FMath::Min(S.Count, 50); S.Count = 1; for (int32 I = 0; I < N; ++I) All.Add(S); return; }
	if (FDSStack* O = All.FindByPredicate([&](const FDSStack& X) { return X.Same(S); })) O->Count += S.Count; else All.Add(S);
}
void FDSStore::Sort()
{
	static const TArray<FString> Order = { TEXT("weapon"), TEXT("ammo"), TEXT("medical"), TEXT("food"), TEXT("drink"), TEXT("gear"), TEXT("material"), TEXT("fuel"), TEXT("misc") }; auto Rank = [](const FDSStack& S) { const int32 I = Order.Find(Str(Item(S.Id), TEXT("category"))); return I < 0 ? 99 : I; };
	All.StableSort([&](const FDSStack& A, const FDSStack& B) { const int32 X = Rank(A), Y = Rank(B); if (X != Y) return X < Y; if (A.Id != B.Id) return ItemName(A.Id) < ItemName(B.Id); return A.Expires != B.Expires ? A.Expires < B.Expires : A.Condition() > B.Condition(); });
}
FDSStack FDSStore::TakeAt(int32 I, int32 N) { FDSStack S; S.Count = 0; if (!All.IsValidIndex(I) || N <= 0) return S; S = All[I]; S.Count = FMath::Min(N, S.Count); if ((All[I].Count -= S.Count) <= 0) All.RemoveAt(I); return S; }
FDSStore FDSStore::Take(const FString& Id, int32 N)
{
	FDSStore Out; while (N > 0)
	{
		int32 B = -1; for (int32 I = 0; I < All.Num(); ++I) if (All[I].Id == Id) { if (B < 0) { B = I; continue; } const FDSStack &X = All[I], &Y = All[B]; const int32 Ex = X.Expires ? X.Expires : MAX_int32, Ey = Y.Expires ? Y.Expires : MAX_int32; if (Ex != Ey ? Ex < Ey : X.Condition() < Y.Condition()) B = I; }
		if (B < 0) break; const FDSStack S = TakeAt(B, N); N -= S.Count; Out.Add(S);
	} return Out;
}
TArray<TSharedPtr<FJsonValue>> FDSStore::Json() const { TArray<TSharedPtr<FJsonValue>> O; for (const FDSStack& S : All) O.Add(MakeShared<FJsonValueObject>(S.Json())); return O; }
FDSStore FDSStore::From(const FJson& O, const TCHAR* K) { FDSStore R; for (const FJson& X : Objs(O, K)) { FDSStack S; if (R.All.Num() < 600 && FDSStack::From(X, S)) R.Add(S); } if (Obj(O, K)) for (const auto& P : DSData::Counts(O, K)) if (Item(P.Key)) R.Add({ P.Key, P.Value }); return R; }
FDSItems FDSStore::Counts() const { FDSItems M; for (const FDSStack& S : All) M.FindOrAdd(S.Id) += S.Count; return M; }
void FDSStore::Subtract(const FDSStore& O) { for (const FDSStack& X : O.All) { int32 N = X.Count; for (int32 I = All.Num() - 1; I >= 0 && N > 0; --I) if (All[I].Same(X)) N -= TakeAt(I, N).Count; } }
