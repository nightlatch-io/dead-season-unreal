#include "UI/DSMenus.h"

void FDSMenus::Clamp()
{
	if (!Stack.Num()) return; FDSMenu& M = Stack.Last();
	if (!M.Rows.ContainsByPredicate([](const FDSRow& R) { return !R.bHead; })) { FDSRow R; R.Text = TEXT("Close"); R.Key = TEXT("close"); R.Do = [this] { Close(); }; if (M.bCanBack) M.Rows.Add(R); }
	if (!M.Rows.Num()) { M.Index = 0; return; } M.Index = FMath::Clamp(M.Index, 0, M.Rows.Num() - 1);
	if (M.Rows[M.Index].bHead) { int32 I = M.Index; while (I < M.Rows.Num() && M.Rows[I].bHead) ++I; if (I >= M.Rows.Num()) { I = M.Index; while (I > 0 && M.Rows[I].bHead) --I; } M.Index = I; }
}
void FDSMenus::Refresh()
{
	bStale = false; if (!Stack.Num()) return; FDSMenu& M = Stack.Last(); ++M.Version; const FDSRow* Was = M.On(); const FString Key = Was ? Was->Key : M.LastKey.FindRef(M.Tab); const int32 Pane = Was ? Was->Pane : 0;
	if (M.Fill) { const auto Fill = M.Fill; M.Rows.Reset(); Fill(M); }
	if (!Key.IsEmpty()) if (const int32 I = M.Rows.IndexOfByPredicate([&](const FDSRow& R) { return R.Key == Key; }); I >= 0) M.Index = I;
	// the thing itself is gone: stay in the same pane, on what took its place
	if (Was && M.Rows.Num() && (!M.Rows.IsValidIndex(M.Index) || M.Rows[M.Index].Pane != Pane)) { int32 Best = -1; for (int32 I = 0; I < M.Rows.Num(); ++I) if (M.Rows[I].Pane == Pane && !M.Rows[I].bHead && (Best < 0 || FMath::Abs(I - M.Index) < FMath::Abs(Best - M.Index))) Best = I; if (Best >= 0) M.Index = Best; }
	Clamp();
}
void FDSMenus::Open(FDSMenu M) { ++Serial; M.Id = ++Ids; Stack.Add(MoveTemp(M)); Refresh(); }
void FDSMenus::Close() { if (!Stack.Num()) return; ++Serial; const auto Back = Stack.Last().OnBack; Stack.Pop(); if (Back) Back(); Refresh(); }
void FDSMenus::CloseAll() { ++Serial; Stack.Empty(); Asked.Empty(); }
void FDSMenus::SetTab(int32 T)
{
	FDSMenu* M = Top(); if (!M || M->Tabs.Num() < 2) return; if (const FDSRow* R = M->On()) M->LastKey.Add(M->Tab, R->Key);
	M->Tab = (T + M->Tabs.Num()) % M->Tabs.Num(); M->Index = 0; M->Rows.Reset(); if (Sound) Sound(TEXT("move")); Refresh();
}
void FDSMenus::Focus(int32 MenuId, int32 Row) { FDSMenu* M = Top(); if (!M || M->Id != MenuId || M->Index == Row || !M->Rows.IsValidIndex(Row) || M->Rows[Row].bHead) return; M->Index = Row; if (Sound) Sound(TEXT("move")); }
void FDSMenus::Do(const TFunction<void()>& F) { const TFunction<void()> G = F; const int32 Was = Serial; G(); if (Was == Serial) Refresh(); }
void FDSMenus::Act()
{
	const FDSRow* R = Top() ? Top()->On() : nullptr; if (!R) return; if (!R->bOn) { if (Sound) Sound(TEXT("deny")); return; }
	if (Sound) Sound(TEXT("accept")); if (R->Do) Do(R->Do); else if (R->Slide) Slide(1);
}
void FDSMenus::Slide(int32 D) { const FDSRow* R = Top() ? Top()->On() : nullptr; if (!R || !R->Slide || !R->bOn) return; const auto F = R->Slide; if (Sound) Sound(TEXT("move")); Do([F, D] { F(D); }); }
void FDSMenus::Quick() { const FDSMenu* M = Top(); const FDSRow* R = M ? M->On() : nullptr; if (R && R->Quick) { if (Sound) Sound(TEXT("accept")); Do(R->Quick); } else if (M && M->OnAlt) { if (Sound) Sound(TEXT("accept")); Do(M->OnAlt); } }
void FDSMenus::More() { const FDSRow* R = Top() ? Top()->On() : nullptr; if (R && R->More) { if (Sound) Sound(TEXT("accept")); Do(R->More); } }
void FDSMenus::Back() { if (Top() && Top()->bCanBack) { if (Sound) Sound(TEXT("back")); Close(); } }
void FDSMenus::Run() { const auto L = MoveTemp(Asked); Asked.Reset(); for (const auto& A : L) if (Top() && Top()->Id == A.Key) A.Value(); }
