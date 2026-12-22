#pragma once
#include "CoreMinimal.h"

struct FDSChip { FString Icon, Text; FLinearColor Tint = FLinearColor(0, 0, 0, 0); };                       // a small icon with an amount
struct FDSFact { FString Label, Value; FLinearColor Tint = FLinearColor(0, 0, 0, 0); double Bar = -1; };   // a line in the details panel
/** One thing you can choose. It can be focused even when it can't be used right now: Help then says why. */
struct FDSRow
{
	FString Text, Right, Help; bool bOn = true; TFunction<void()> Do; TFunction<void(int32)> Slide; FLinearColor Tint = FLinearColor(0, 0, 0, 0);
	FString Key, Icon, Sub, Desc;                    // Key keeps the selection on the same thing when the list changes
	TArray<FDSChip> Chips; TArray<FDSFact> Facts; double Bar = -1; FLinearColor BarTint = FLinearColor(0, 0, 0, 0);
	TFunction<void()> Quick, More; FString UseText, QuickText, MoreText;
	int32 Pane = 0; bool bHead = false, bMark = false;      // head: a heading, never selected. mark: in use
};
struct FDSPane { FString Title, Note; int32 Columns = 1; double Share = 1, Bar = -1; FString Empty; };
struct FDSMenu
{
	FString Name, Title, Body, Note; TArray<FString> Tabs; int32 Tab = 0, Index = 0; TArray<FDSRow> Rows; TArray<FDSPane> Panes;
	TFunction<void(FDSMenu&)> Fill;                  // writes Body and Rows; called again after every action
	TFunction<void()> OnBack, OnAlt; FString AltText; bool bCanBack = true, bWide = false, bDetail = false, bPopup = false;
	int32 Id = 0, Version = 0; TMap<int32, FString> LastKey;
	const FDSRow* On() const { return Rows.IsValidIndex(Index) ? &Rows[Index] : nullptr; }
};
/** The stack of open screens and what is selected on each. Knows nothing about how they look: UDSLayer shows them with CommonUI. */
class FDSMenus
{
public:
	void Open(FDSMenu M); void Close(); void CloseAll(); bool Any() const { return Stack.Num() > 0; } FDSMenu* Top() { return Stack.Num() ? &Stack.Last() : nullptr; } const FDSMenu* Top() const { return Stack.Num() ? &Stack.Last() : nullptr; }
	bool bStale = false;       // news came from the host: shown as soon as no button is held down, so a press is never lost
	void Refresh(); void SetTab(int32 T); void Focus(int32 MenuId, int32 Row);
	/** What the player pressed, carried out at the start of the next step so nothing changes under Unreal's feet. */
	void Ask(int32 MenuId, TFunction<void()> F) { Asked.Emplace(MenuId, MoveTemp(F)); } void Run();
	void Act(); void Quick(); void More(); void Slide(int32 D); void Back();
	TFunction<void(const TCHAR*)> Sound; const TArray<FDSMenu>& All() const { return Stack; }
private:
	TArray<FDSMenu> Stack; TArray<TPair<int32, TFunction<void()>>> Asked; void Clamp(); void Do(const TFunction<void()>& F); int32 Serial = 0, Ids = 0;
};
