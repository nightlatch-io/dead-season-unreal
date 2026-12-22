#pragma once
#include "CommonActivatableWidget.h"
#include "CommonButtonBase.h"
#include "CommonUserWidget.h"
#include "UI/DSMenus.h"
#include "DSLayer.generated.h"
class ADSWorld; class UBorder; class UTextBlock; class UVerticalBox; class UScrollBox; class UTexture2D; class UDSPage;

/** A button that lets our own plate do the drawing. */
UCLASS() class UDSButtonStyle : public UCommonButtonStyle { GENERATED_BODY() public: UDSButtonStyle(); };

/** One row, tile or tab. Clicks, focus and hovering are CommonUI's; this only fills it in and lights it up. */
UCLASS()
class UDSButton : public UCommonButtonBase
{
	GENERATED_BODY()
public:
	UDSButton(const FObjectInitializer& O); TWeakObjectPtr<UDSPage> Page; int32 Row = -1, Tab = -1;
	void Fill(const FDSRow& R, bool bTile, bool bBig); void FillTab(const FString& Text, bool bThis); void Light(bool b); bool Lit() const { return bLit; }
	UFUNCTION() UWidget* Nudge(EUINavigation Way);
protected:
	virtual void NativeOnInitialized() override; virtual void HandleFocusReceived() override; virtual void HandleFocusLost() override; virtual void NativeOnClicked() override; virtual void NativeOnHovered() override;
private:
	UPROPERTY() TObjectPtr<UBorder> Plate; bool bLit = false, bTiled = false, bMark = false;
};

/** One open screen: a full page, or a pop-out over the page beneath it. */
UCLASS()
class UDSPage : public UCommonActivatableWidget
{
	GENERATED_BODY()
public:
	int32 MenuId = 0, Version = -1; TWeakObjectPtr<ADSWorld> World;
	void Show(const FDSMenu& M, const FString& Tip); void Follow(const FDSMenu& M, bool bTop); UDSButton* At(int32 Row) const { return Buttons.IsValidIndex(Row) ? Buttons[Row].Get() : nullptr; } int32 Lost = 0;
protected:
	virtual void NativeOnInitialized() override; virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& G, const FKeyEvent& K) override; virtual FReply NativeOnKeyDown(const FGeometry& G, const FKeyEvent& K) override; virtual FReply NativeOnAnalogValueChanged(const FGeometry& G, const FAnalogInputEvent& K) override;
private:
	void Detail(const FDSMenu& M); void Wire(const FDSMenu& M); friend class UDSLayer; void Hints(const FDSMenu& M); void OtherPane(const FDSMenu& M, int32 D);
	UPROPERTY() TObjectPtr<class UOverlay> Root; UPROPERTY() TArray<TObjectPtr<UDSButton>> Buttons; UPROPERTY() TArray<TObjectPtr<UScrollBox>> Scrolls; UPROPERTY() TObjectPtr<UScrollBox> Side; UPROPERTY() TObjectPtr<class UHorizontalBox> Foot; UPROPERTY() TObjectPtr<UTextBlock> Help;
	int32 Shown = -1; bool bPadWas = false; TArray<float> Offsets; int32 TabWas = -1;
};

/** Holds the open pages and keeps them matching FDSMenus. */
UCLASS()
class UDSLayer : public UCommonUserWidget
{
	GENERATED_BODY()
public:
	void Sync(ADSWorld& W); UDSPage* Top() const { return Pages.Num() ? Pages.Last().Get() : nullptr; } bool MouseMoved(); bool Pressed() const;
	static UTexture2D* Icon(const FString& Name);
protected:
	virtual void NativeOnInitialized() override;
private:
	UPROPERTY() TObjectPtr<class UOverlay> Root; UPROPERTY() TArray<TObjectPtr<UDSPage>> Pages; FVector2D Cursor = FVector2D(-1, -1);
};
