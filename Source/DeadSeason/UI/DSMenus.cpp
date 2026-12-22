#include "UI/DSMenus.h"
#include "World/DSInput.h"

void FDSMenus::Clamp()
{
	if (!Stack.Num()) return;
	FDSMenu& M = Stack.Last(); if (!M.Rows.Num()) { FDSRow R; R.Text = TEXT("Close"); R.Do = [this] { Close(); }; if (M.bCanBack) M.Rows.Add(R); }
	M.Index = FMath::Clamp(M.Index, 0, FMath::Max(0, M.Rows.Num() - 1)); M.Top = FMath::Clamp(M.Top, FMath::Max(0, M.Index - Shown + 1), M.Index); M.Top = FMath::Clamp(M.Top, 0, FMath::Max(0, M.Rows.Num() - Shown));
}
void FDSMenus::Refresh() { if (!Stack.Num()) return; const auto Fill = Stack.Last().Fill; if (Fill) { Stack.Last().Rows.Reset(); Fill(Stack.Last()); } Clamp(); }
void FDSMenus::Open(FDSMenu M) { ++Serial; Stack.Add(MoveTemp(M)); Hot.Reset(); HotTabs.Reset(); Refresh(); Clamp(); }
void FDSMenus::Close() { if (!Stack.Num()) return; ++Serial; const auto Back = Stack.Last().OnBack; Stack.Pop(); Hot.Reset(); HotTabs.Reset(); if (Back) Back(); Refresh(); }
void FDSMenus::CloseAll() { ++Serial; Stack.Empty(); Hot.Reset(); HotTabs.Reset(); }
void FDSMenus::SetTab(int32 T) { FDSMenu& M = Stack.Last(); if (!M.Tabs.Num()) return; M.Tab = (T + M.Tabs.Num()) % M.Tabs.Num(); M.Index = M.Top = 0; if (Sound) Sound(TEXT("move")); Refresh(); }
void FDSMenus::Act()
{
	const FDSRow* R = Stack.Last().Rows.IsValidIndex(Stack.Last().Index) ? &Stack.Last().Rows[Stack.Last().Index] : nullptr; if (!R) return;
	if (!R->bOn) { if (Sound) Sound(TEXT("deny")); return; }
	if (Sound) Sound(TEXT("accept"));
	if (R->Do) { const auto Do = R->Do; const int32 Was = Serial; Do(); if (Was == Serial) Refresh(); } else if (R->Slide) { const auto Sl = R->Slide; Sl(1); Refresh(); }
}
void FDSMenus::Pick(int32 Row, bool bUse) { if (!Any()) return; Stack.Last().Index = Row; Clamp(); if (bUse) Act(); }
void FDSMenus::Input(FDSInput& I, float Dt)
{
	if (!Any()) return;
	const int32 Was = Serial; const FIntPoint D = I.Nav(Dt); FDSMenu& M = Stack.Last();
	if (D.Y && M.Rows.Num()) { M.Index = (M.Index + D.Y + M.Rows.Num()) % M.Rows.Num(); Clamp(); if (Sound) Sound(TEXT("move")); }
	if (D.X) { if (M.Rows.IsValidIndex(M.Index) && M.Rows[M.Index].Slide && M.Rows[M.Index].bOn) { const auto Sl = M.Rows[M.Index].Slide; Sl(D.X); if (Sound) Sound(TEXT("move")); if (Serial == Was) Refresh(); } else if (M.Tabs.Num()) SetTab(M.Tab + D.X); }
	int32 Over = -1; for (const auto& H : Hot) if (H.Key.IsInside(I.Mouse)) Over = H.Value;
	if (Serial == Was && I.bMouseMoved && !I.bPad && Over >= 0 && Over != Stack.Last().Index) { Stack.Last().Index = Over; Clamp(); }
	if (Serial == Was && I.Hit(EDS::Click)) { if (Over >= 0) Pick(Over, true); else for (const auto& H : TArray<TPair<FBox2D, int32>>(HotTabs)) if (H.Key.IsInside(I.Mouse)) { SetTab(H.Value); break; } }
	else if (Serial == Was && I.Hit(EDS::Accept)) Act();
	else if (Serial == Was && I.Hit(EDS::Alt) && Stack.Last().OnAlt) { const auto F = Stack.Last().OnAlt; F(); if (Serial == Was) Refresh(); }
	else if (Serial == Was && I.Hit(EDS::TabNext) && Stack.Last().Tabs.Num()) SetTab(Stack.Last().Tab + 1);
	else if (Serial == Was && I.Hit(EDS::TabPrev) && Stack.Last().Tabs.Num()) SetTab(Stack.Last().Tab - 1);
	else if (Serial == Was && I.Hit(EDS::Back) && Stack.Last().bCanBack) { if (Sound) Sound(TEXT("back")); Close(); }
	if (Serial != Was) I.SwallowAll();
}
