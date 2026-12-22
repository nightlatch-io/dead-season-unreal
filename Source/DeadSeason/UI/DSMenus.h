#pragma once
#include "CoreMinimal.h"
struct FDSInput;

/** One line of a menu. Every line can be focused, also one that can't be used right now: Help then says why. */
struct FDSRow { FString Text, Right, Help; bool bOn = true; TFunction<void()> Do; TFunction<void(int32)> Slide; FLinearColor Tint = FLinearColor(0, 0, 0, 0); };
struct FDSMenu
{
	FString Name, Title, Body; TArray<FString> Tabs; int32 Tab = 0, Index = 0, Top = 0; TArray<FDSRow> Rows;
	TFunction<void(FDSMenu&)> Fill;                  // writes Body and Rows; called again after every action
	TFunction<void()> OnBack, OnAlt; FString AltText; bool bCanBack = true, bWide = false;
};
/** The stack of open screens. Focus is just a row number that always points at a row, so it can never be lost. */
class DEADSEASON_API FDSMenus
{
public:
	void Open(FDSMenu M); void Close(); void CloseAll(); bool Any() const { return Stack.Num() > 0; } FDSMenu* Top() { return Stack.Num() ? &Stack.Last() : nullptr; } const FDSMenu* Top() const { return Stack.Num() ? &Stack.Last() : nullptr; }
	void Refresh(); void Input(FDSInput& I, float Dt); void Pick(int32 Row, bool bUse); void SetTab(int32 T);
	TFunction<void(const TCHAR*)> Sound; TArray<TPair<FBox2D, int32>> Hot, HotTabs;      // where the last frame drew each row and tab
	int32 Shown = 9;
private:
	TArray<FDSMenu> Stack; void Clamp(); void Act(); int32 Serial = 0; FVector2D LastMouse = FVector2D::ZeroVector;
};
