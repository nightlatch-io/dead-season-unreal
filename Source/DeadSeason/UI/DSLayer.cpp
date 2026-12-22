#include "UI/DSLayer.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "World/DSGuide.h"
#include "World/DSWorld.h"

namespace DSLook
{
	static const FLinearColor Bone(0.80f, 0.74f, 0.62f), Faint(0.46f, 0.42f, 0.35f), Amber(1.0f, 0.60f, 0.16f), Bad(0.90f, 0.22f, 0.10f), Good(0.50f, 0.74f, 0.30f), Ink(0.012f, 0.011f, 0.010f, 0.965f), Well(0.024f, 0.021f, 0.018f, 0.9f), Edge(0.20f, 0.14f, 0.075f), None(0, 0, 0, 0);
	static FLinearColor Or(const FLinearColor& C, const FLinearColor& D) { return C.A > 0 ? C : D; }
	static FSlateFontInfo Font(int32 Size, bool bTitle) { static const FString Dir = FPaths::ProjectContentDir() / TEXT("Fonts/"); return FSlateFontInfo(Dir + (bTitle ? TEXT("Title.ttf") : TEXT("Body.ttf")), Size * 0.75f * (bTitle ? 1.1f : 1.18f)); }
	static FSlateBrush Box(const FLinearColor& Fill, const FLinearColor& Line = None, float W = 0, float R = 3) { return FSlateRoundedBoxBrush(Fill, R, Line, W); }
	template<class T> static T* Make(UUserWidget* Of) { return Of->WidgetTree->ConstructWidget<T>(); }
	static UTextBlock* Text(UUserWidget* Of, const FString& S, int32 Size, const FLinearColor& C, bool bTitle = false, bool bWrap = false)
	{
		UTextBlock* T = Make<UTextBlock>(Of); T->SetText(FText::FromString(S)); T->SetFont(Font(Size, bTitle)); T->SetColorAndOpacity(C); T->SetAutoWrapText(bWrap); T->SetShadowOffset(FVector2D(1, 1)); T->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.8f)); T->SetVisibility(ESlateVisibility::HitTestInvisible); return T;
	}
	static UHorizontalBoxSlot* Put(UHorizontalBox* H, UWidget* W, FMargin P = FMargin(0), bool bFill = false, EVerticalAlignment V = VAlign_Center, float Share = 1) { UHorizontalBoxSlot* S = H->AddChildToHorizontalBox(W); S->SetPadding(P); S->SetVerticalAlignment(V); if (bFill) { FSlateChildSize Z(ESlateSizeRule::Fill); Z.Value = Share; S->SetSize(Z); } return S; }
	static UVerticalBoxSlot* Put(UVerticalBox* B, UWidget* W, FMargin P = FMargin(0), bool bFill = false) { UVerticalBoxSlot* S = B->AddChildToVerticalBox(W); S->SetPadding(P); if (bFill) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); return S; }
	static UWidget* Picture(UUserWidget* Of, const FString& Name, float Z, float Alpha = 1) { UTexture2D* T = UDSLayer::Icon(Name); if (!T) return nullptr; UImage* I = Make<UImage>(Of); FSlateBrush B; B.SetResourceObject(T); B.ImageSize = FVector2D(Z, Z); B.DrawAs = ESlateBrushDrawType::Image; I->SetBrush(B); I->SetColorAndOpacity(FLinearColor(1, 1, 1, Alpha)); I->SetVisibility(ESlateVisibility::HitTestInvisible); return I; }
	static UWidget* Bar(UUserWidget* Of, double F, const FLinearColor& C, float H = 6)
	{
		USizeBox* S = Make<USizeBox>(Of); S->SetHeightOverride(H); UProgressBar* P = Make<UProgressBar>(Of); FProgressBarStyle St; St.SetBackgroundImage(Box(FLinearColor(0.05f, 0.045f, 0.04f, 0.9f), None, 0, 2)).SetFillImage(Box(FLinearColor::White, None, 0, 2)); P->SetWidgetStyle(St); P->SetFillColorAndOpacity(C); P->SetPercent(float(FMath::Clamp(F, 0.0, 1.0))); S->AddChild(P); S->SetVisibility(ESlateVisibility::HitTestInvisible); return S;
	}
	static UWidget* Chips(UUserWidget* Of, const TArray<FDSChip>& L, int32 Size)
	{
		UHorizontalBox* H = Make<UHorizontalBox>(Of); for (const FDSChip& C : L) { if (UWidget* I = Picture(Of, C.Icon, Size * 1.5f)) Put(H, I, FMargin(0, 0, 5, 0)); Put(H, Text(Of, C.Text, Size, Or(C.Tint, Faint * 1.5f)), FMargin(0, 0, 18, 0)); } return H;
	}
}
using namespace DSLook;

UDSButtonStyle::UDSButtonStyle() { FSlateBrush N; N.DrawAs = ESlateBrushDrawType::NoDrawType; NormalBase = NormalHovered = NormalPressed = SelectedBase = SelectedHovered = SelectedPressed = Disabled = N; }

// ---------------------------------------------------------------- one button
UDSButton::UDSButton(const FObjectInitializer& O) : Super(O) { SetStyle(UDSButtonStyle::StaticClass()); SetIsFocusable(true); }
void UDSButton::NativeOnInitialized() { Super::NativeOnInitialized(); Plate = Make<UBorder>(this); Plate->SetHorizontalAlignment(HAlign_Fill); Plate->SetVerticalAlignment(VAlign_Fill); WidgetTree->RootWidget = Plate; }
void UDSButton::Light(bool b)
{
	bLit = b; if (!Plate) return; if (Tab >= 0) { Plate->SetBrush(Box(b ? FLinearColor(0.16f, 0.075f, 0.02f, 0.9f) : FLinearColor(0.03f, 0.026f, 0.022f, 0.7f), b ? Amber : Edge, b ? 2 : 1)); return; }
	Plate->SetBrush(b ? Box(FLinearColor(0.23f, 0.10f, 0.022f, 0.96f), Amber, 3) : bMark ? Box(FLinearColor(0.05f, 0.055f, 0.03f, 0.85f), FLinearColor(0.26f, 0.36f, 0.14f), 1.5f) : Box(FLinearColor(0.030f, 0.026f, 0.022f, bTiled ? 0.9f : 0.55f), Edge * 0.7f, 1));
}
void UDSButton::FillTab(const FString& T, bool bThis) { Plate->SetPadding(FMargin(20, 7)); Plate->SetContent(Text(this, T, 21, bThis ? FLinearColor(1, 0.90f, 0.72f) : Faint * 1.4f, true)); Light(bThis); }
void UDSButton::Fill(const FDSRow& R, bool bTile, bool bBig)
{
	bTiled = bTile; bMark = R.bMark; const FLinearColor C = !R.bOn ? Faint : Or(R.Tint, Bone);
	if (bTile)
	{
		USizeBox* S = Make<USizeBox>(this); S->SetHeightOverride(128); UOverlay* O = Make<UOverlay>(this); S->AddChild(O); auto Add = [&](UWidget* W, EHorizontalAlignment H, EVerticalAlignment V, FMargin P = FMargin(0)) { if (!W) return; UOverlaySlot* Sl = O->AddChildToOverlay(W); Sl->SetHorizontalAlignment(H); Sl->SetVerticalAlignment(V); Sl->SetPadding(P); };
		UWidget* I = Picture(this, R.Icon, 62, R.bOn ? 1 : 0.45f); Add(I ? I : Text(this, R.Text.Left(1), 40, Faint, true), HAlign_Center, VAlign_Top, FMargin(0, 8, 0, 0)); Add(Text(this, R.Right, 19, FLinearColor(1, 0.94f, 0.82f)), HAlign_Right, VAlign_Top, FMargin(0, 2, 8, 0));
		UTextBlock* N = Text(this, R.Text, 15, C, false, true); N->SetLineHeightPercentage(0.86f); N->SetJustification(ETextJustify::Center); Add(N, HAlign_Fill, VAlign_Bottom, FMargin(5, 0, 5, R.Bar >= 0 ? 13 : 7)); if (R.Bar >= 0) Add(Bar(this, R.Bar, Or(R.BarTint, Amber), 5), HAlign_Fill, VAlign_Bottom, FMargin(7, 0, 7, 5));
		if (!R.Sub.IsEmpty()) Add(Text(this, R.Sub, 14, Or(R.BarTint, Amber)), HAlign_Left, VAlign_Top, FMargin(8, 4, 0, 0)); Plate->SetPadding(FMargin(1)); Plate->SetContent(S); Light(false); return;
	}
	UHorizontalBox* H = Make<UHorizontalBox>(this); if (UWidget* I = Picture(this, R.Icon, R.Sub.IsEmpty() && !R.Chips.Num() ? 32 : 46, R.bOn ? 1 : 0.5f)) Put(H, I, FMargin(0, 0, 14, 0));
	UVerticalBox* V = Make<UVerticalBox>(this); UTextBlock* T = Text(this, R.Text, bBig ? 25 : 21, C, bBig); T->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis); Put(V, T); if (!R.Sub.IsEmpty()) { UTextBlock* U = Text(this, R.Sub, 16, Faint * 1.45f); U->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis); Put(V, U, FMargin(0, 1, 0, 0)); } if (R.Chips.Num()) Put(V, Chips(this, R.Chips, 17), FMargin(0, 4, 0, 0)); if (R.Bar >= 0) Put(V, Bar(this, R.Bar, Or(R.BarTint, Amber)), FMargin(0, 6, 0, 2));
	Put(H, V, FMargin(0), true); if (!R.Right.IsEmpty() || R.Slide) Put(H, Text(this, R.Slide ? TEXT("<  ") + R.Right + TEXT("  >") : R.Right, 18, R.bOn ? Or(R.Tint, Bone * 0.9f) : Faint), FMargin(16, 0, 0, 0)); Plate->SetPadding(FMargin(15, 7)); Plate->SetContent(H); Light(false);
}
void UDSButton::HandleFocusReceived() { Super::HandleFocusReceived(); if (Tab < 0) { Light(true); if (Page.IsValid() && Page->World.IsValid()) Page->World->Menus.Focus(Page->MenuId, Row); } }
void UDSButton::HandleFocusLost() { Super::HandleFocusLost(); if (Tab < 0) Light(false); }
void UDSButton::NativeOnClicked()
{
	Super::NativeOnClicked(); if (!Page.IsValid() || !Page->World.IsValid()) return; FDSMenus& M = Page->World->Menus; const int32 I = Row, T = Tab, Id = Page->MenuId; M.Ask(Id, [&M, I, T, Id] { if (T >= 0) M.SetTab(T); else { M.Focus(Id, I); M.Act(); } });
}
void UDSButton::NativeOnHovered() { Super::NativeOnHovered(); if (Tab < 0 && Page.IsValid() && Page->World.IsValid() && Page->World->Layer && Page->World->Layer->MouseMoved()) SetFocus(); }
UWidget* UDSButton::Nudge(EUINavigation Way) { if (Page.IsValid() && Page->World.IsValid()) { FDSMenus& M = Page->World->Menus; const int32 D = Way == EUINavigation::Left ? -1 : 1; M.Ask(Page->MenuId, [&M, D] { M.Slide(D); }); } return this; }

// ---------------------------------------------------------------- one page
void UDSPage::NativeOnInitialized() { Super::NativeOnInitialized(); Root = Make<UOverlay>(this); WidgetTree->RootWidget = Root; SetIsFocusable(true); for (const EUINavigation N : { EUINavigation::Left, EUINavigation::Right, EUINavigation::Up, EUINavigation::Down, EUINavigation::Next, EUINavigation::Previous }) SetNavigationRuleBase(N, EUINavigationRule::Stop); }
UWidget* UDSPage::NativeGetDesiredFocusTarget() const { const ADSWorld* W = World.Get(); const FDSMenu* M = W ? W->Menus.Top() : nullptr; UDSButton* B = M && M->Id == MenuId ? At(M->Index) : nullptr; return B ? static_cast<UWidget*>(B) : const_cast<UDSPage*>(this); }
void UDSPage::Show(const FDSMenu& M, const FString& Tip)
{
	if (TabWas != M.Tab) Offsets.Reset(); else { Offsets.Reset(); for (UScrollBox* S : Scrolls) Offsets.Add(S ? S->GetScrollOffset() : 0); } TabWas = M.Tab; Version = M.Version; Shown = -1; Root->ClearChildren(); Buttons.Reset(); Scrolls.Reset(); Side = nullptr; Foot = nullptr; Help = nullptr;
	const bool bTitle = M.Name == TEXT("title"); const int32 Np = FMath::Max(1, M.Panes.Num()); auto Over = [&](UWidget* W, EHorizontalAlignment H, EVerticalAlignment V, FMargin P = FMargin(0)) { UOverlaySlot* S = Root->AddChildToOverlay(W); S->SetHorizontalAlignment(H); S->SetVerticalAlignment(V); S->SetPadding(P); };
	if (!bTitle) { UBorder* Dark = Make<UBorder>(this); Dark->SetBrush(Box(FLinearColor(0, 0, 0, M.bPopup ? 0.60f : 0.66f), None, 0, 0)); Over(Dark, HAlign_Fill, VAlign_Fill); }
	USizeBox* Size = Make<USizeBox>(this); const bool bFull = M.bDetail || Np > 1; if (bTitle) Size->SetWidthOverride(480); else if (M.bPopup) { Size->SetWidthOverride(660); Size->SetMaxDesiredHeight(820); } else { Size->SetWidthOverride(bFull ? 1560 : M.bWide ? 1100 : 780); if (bFull) Size->SetHeightOverride(920); else Size->SetMaxDesiredHeight(900); }
	UVerticalBox* V = Make<UVerticalBox>(this); if (bTitle) Size->AddChild(V); else { UBorder* Panel = Make<UBorder>(this); Panel->SetBrush(Box(Ink, Edge * 1.5f, 2, 4)); Panel->SetPadding(FMargin(34, 22, 34, 18)); Panel->SetContent(V); Size->AddChild(Panel); }
	Over(Size, bTitle ? HAlign_Left : HAlign_Center, bTitle ? VAlign_Top : VAlign_Center, bTitle ? FMargin(110, 400, 0, 0) : FMargin(0));
	if (!Tip.IsEmpty() && !bTitle) { UBorder* T = Make<UBorder>(this); T->SetBrush(Box(FLinearColor(0.11f, 0.055f, 0.012f, 0.9f), Amber, 1.5f)); T->SetPadding(FMargin(16, 9)); T->SetContent(Text(this, Tip, 20, Bone, false, true)); Put(V, T, FMargin(0, 0, 0, 14)); }
	if (!bTitle) { UHorizontalBox* H = Make<UHorizontalBox>(this); UTextBlock* T = Text(this, M.Title, M.bPopup ? 32 : 40, Bone, true); T->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis); Put(H, T, FMargin(0), true); if (!M.Note.IsEmpty()) Put(H, Text(this, M.Note, 20, Faint * 1.5f), FMargin(20, 0, 0, 0)); Put(V, H, FMargin(0, 0, 0, 10)); }
	if (M.Tabs.Num()) { UHorizontalBox* H = Make<UHorizontalBox>(this); for (int32 I = 0; I < M.Tabs.Num(); ++I) { UDSButton* B = CreateWidget<UDSButton>(this); B->Page = this; B->Tab = I; B->SetIsFocusable(false); B->FillTab(M.Tabs[I], I == M.Tab); Put(H, B, FMargin(0, 0, 8, 0)); } Put(V, H, FMargin(0, 0, 0, 14)); }
	if (!M.Body.IsEmpty()) { if (M.Body.Len() > 700) { USizeBox* Bs = Make<USizeBox>(this); Bs->SetMaxDesiredHeight(480); Side = Make<UScrollBox>(this); Side->AddChild(Text(this, M.Body, 20, Bone * 0.95f, false, true)); Bs->AddChild(Side); Put(V, Bs, FMargin(0, 0, 0, 14)); } else Put(V, Text(this, M.Body, 20, Bone * 0.95f, false, true), FMargin(0, 0, 0, 14)); }
	UHorizontalBox* Mid = Make<UHorizontalBox>(this); Put(V, Mid, FMargin(0), bFull || !M.bPopup); Buttons.SetNum(M.Rows.Num());
	for (int32 P = 0; P < Np; ++P)
	{
		const FDSPane Pn = M.Panes.IsValidIndex(P) ? M.Panes[P] : FDSPane(); UVerticalBox* Col = Make<UVerticalBox>(this);
		if (!Pn.Title.IsEmpty()) { UHorizontalBox* H = Make<UHorizontalBox>(this); Put(H, Text(this, Pn.Title, 23, Amber, true), FMargin(0), true); Put(H, Text(this, Pn.Note, 17, Pn.Bar > 1 ? Bad : Faint * 1.5f)); Put(Col, H, FMargin(4, 0, 4, 4)); if (Pn.Bar >= 0) Put(Col, Bar(this, Pn.Bar, Pn.Bar > 0.95 ? Bad : Amber), FMargin(4, 0, 4, 6)); }
		UScrollBox* S = Make<UScrollBox>(this); S->SetScrollBarVisibility(ESlateVisibility::HitTestInvisible); S->SetScrollbarThickness(FVector2D(5, 5)); S->SetNavigationDestination(EDescendantScrollDestination::IntoView); Scrolls.Add(S); if (M.bPopup) { USizeBox* Cap = Make<USizeBox>(this); Cap->SetMaxDesiredHeight(560); Cap->AddChild(S); Put(Col, Cap); } else Put(Col, S, FMargin(0), true);       // a long pop-out scrolls inside its box
		UUniformGridPanel* Grid = nullptr; int32 K = 0; TArray<int32> Mine;
		for (int32 I = 0; I < M.Rows.Num(); ++I)
		{
			const FDSRow& R = M.Rows[I]; if (FMath::Clamp(R.Pane, 0, Np - 1) != P) continue;
			if (R.bHead) { Grid = nullptr; K = 0; UHorizontalBox* H = Make<UHorizontalBox>(this); Put(H, Text(this, R.Text, 19, Amber * 0.9f, true), FMargin(0), true); Put(H, Text(this, R.Right, 16, Or(R.Tint, Faint * 1.4f))); S->AddChild(H); Cast<UScrollBoxSlot>(H->Slot)->SetPadding(FMargin(6, Mine.Num() ? 14 : 2, 12, 5)); continue; }
			UDSButton* B = CreateWidget<UDSButton>(this); B->Page = this; B->Row = I; B->Fill(R, Pn.Columns > 1, bTitle); Buttons[I] = B; Mine.Add(I); if (R.Slide) for (const EUINavigation N : { EUINavigation::Left, EUINavigation::Right }) { FCustomWidgetNavigationDelegate D; D.BindUFunction(B, TEXT("Nudge")); B->SetNavigationRuleCustom(N, D); }
			if (Pn.Columns > 1) { if (!Grid) { Grid = Make<UUniformGridPanel>(this); Grid->SetSlotPadding(FMargin(4)); Grid->SetMinDesiredSlotWidth(10); S->AddChild(Grid); Cast<UScrollBoxSlot>(Grid->Slot)->SetPadding(FMargin(0, 0, 10, 0)); for (int32 C = 0; C < Pn.Columns; ++C) { USpacer* Gap = Make<USpacer>(this); UUniformGridSlot* Gs = Grid->AddChildToUniformGrid(Gap, 0, C); Gs->SetHorizontalAlignment(HAlign_Fill); } } UUniformGridSlot* G = Grid->AddChildToUniformGrid(B, K / Pn.Columns, K % Pn.Columns); G->SetHorizontalAlignment(HAlign_Fill); G->SetVerticalAlignment(VAlign_Fill); ++K; }
			else { S->AddChild(B); Cast<UScrollBoxSlot>(B->Slot)->SetPadding(FMargin(2, 3, 12, 3)); }
		}
		if (!Mine.Num() && !Pn.Empty.IsEmpty()) S->AddChild(Text(this, Pn.Empty, 19, Faint * 1.3f, false, true));
		Put(Mid, Col, FMargin(P ? 18 : 0, 0, 0, 0), true, VAlign_Fill, float(Pn.Share));
	}
	Wire(M);
	if (M.bDetail) { USizeBox* Ds = Make<USizeBox>(this); Ds->SetWidthOverride(430); UBorder* B = Make<UBorder>(this); B->SetBrush(Box(Well, Edge, 1)); B->SetPadding(FMargin(20, 16)); Side = Make<UScrollBox>(this); Side->SetScrollbarThickness(FVector2D(5, 5)); B->SetContent(Side); Ds->AddChild(B); Put(Mid, Ds, FMargin(18, 0, 0, 0), false, VAlign_Fill); }
	Help = Text(this, FString(), 18, Bone * 0.85f, false, true); Put(V, Help, FMargin(2, 12, 0, 0)); Foot = Make<UHorizontalBox>(this); Put(V, Foot, FMargin(0, 12, 0, 0));
	for (int32 I = 0; I < Scrolls.Num() && I < Offsets.Num(); ++I) Scrolls[I]->SetScrollOffset(Offsets[I]);
}
/** Where each direction leads from every button, so no press is ever a dead end: rows wrap round, short lines catch what falls past them, and the sides lead into each other. */
void UDSPage::Wire(const FDSMenu& M)
{
	const int32 Np = FMath::Max(1, M.Panes.Num()); TArray<TArray<TArray<int32>>> P; P.SetNum(Np); bool bNew = true;
	for (int32 K = 0; K < Np; ++K) { const int32 Cols = M.Panes.IsValidIndex(K) ? FMath::Max(1, M.Panes[K].Columns) : 1; bNew = true; for (int32 I = 0; I < M.Rows.Num(); ++I) { if (FMath::Clamp(M.Rows[I].Pane, 0, Np - 1) != K) continue; if (M.Rows[I].bHead) { bNew = true; continue; } if (bNew || P[K].Last().Num() >= Cols) P[K].AddDefaulted(); bNew = false; P[K].Last().Add(I); } }
	for (int32 K = 0; K < Np; ++K) for (int32 L = 0; L < P[K].Num(); ++L) for (int32 C = 0; C < P[K][L].Num(); ++C)
	{
		UDSButton* B = Buttons[P[K][L][C]]; if (!B) continue; const int32 N = P[K].Num(); auto Line = [&](int32 Ln) { const TArray<int32>& X = P[K][(Ln + N) % N]; return Buttons[X[FMath::Min(C, X.Num() - 1)]].Get(); }; B->SetNavigationRuleExplicit(EUINavigation::Up, Line(L - 1)); B->SetNavigationRuleExplicit(EUINavigation::Down, Line(L + 1)); if (M.Rows[P[K][L][C]].Slide) continue;
		auto Side2 = [&](int32 D) -> UDSButton* { for (int32 Q = K + D; Q >= 0 && Q < Np; Q += D) if (P[Q].Num()) { const TArray<int32>& X = P[Q][FMath::Min(L, P[Q].Num() - 1)]; return Buttons[D > 0 ? X[0] : X.Last()]; } return nullptr; };
		UDSButton* Lf = C > 0 ? Buttons[P[K][L][C - 1]].Get() : Side2(-1); UDSButton* Rt = C + 1 < P[K][L].Num() ? Buttons[P[K][L][C + 1]].Get() : Side2(1); const bool bGrid = P[K][L].Num() > 1 || (M.Panes.IsValidIndex(K) && M.Panes[K].Columns > 1);
		if (!Lf && bGrid && Np == 1) Lf = Buttons[P[K][(L + N - 1) % N].Last()]; if (!Rt && bGrid && Np == 1) Rt = Buttons[P[K][(L + 1) % N][0]]; if (Lf) B->SetNavigationRuleExplicit(EUINavigation::Left, Lf); else B->SetNavigationRuleBase(EUINavigation::Left, EUINavigationRule::Stop); if (Rt) B->SetNavigationRuleExplicit(EUINavigation::Right, Rt); else B->SetNavigationRuleBase(EUINavigation::Right, EUINavigationRule::Stop);
	}
}
void UDSPage::Detail(const FDSMenu& M)
{
	const FDSRow* R = M.On(); if (!R) return; Help->SetText(FText::FromString(R->Help)); Help->SetColorAndOpacity(R->bOn ? Bone * 0.85f : Amber); Help->SetVisibility(R->Help.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible); if (!M.bDetail || !Side) return;
	Side->ClearChildren(); Side->SetScrollOffset(0); UVerticalBox* V = Make<UVerticalBox>(this); Side->AddChild(V); UHorizontalBox* H = Make<UHorizontalBox>(this); if (UWidget* I = Picture(this, R->Icon, 76)) Put(H, I, FMargin(0, 0, 16, 0)); UVerticalBox* N = Make<UVerticalBox>(this); Put(N, Text(this, R->Text, 29, Bone, true, true)); if (!R->Right.IsEmpty()) Put(N, Text(this, R->Right, 18, Faint * 1.5f)); Put(H, N, FMargin(0), true); Put(V, H, FMargin(0, 0, 0, 12));
	if (!R->Desc.IsEmpty()) Put(V, Text(this, R->Desc, 18, Bone * 0.8f, false, true), FMargin(0, 0, 0, 14));
	for (const FDSFact& F : R->Facts)
	{
		if (F.Value.IsEmpty() && F.Bar < 0) { Put(V, Text(this, F.Label, 18, Or(F.Tint, Amber), F.Tint.A <= 0, true), FMargin(0, F.Tint.A > 0 ? 2 : 10, 0, 3)); continue; }
		UHorizontalBox* L = Make<UHorizontalBox>(this); Put(L, Text(this, F.Label, 18, Faint * 1.55f), FMargin(0, 0, 14, 0), false, VAlign_Top); UTextBlock* Va = Text(this, F.Value, 18, Or(F.Tint, Bone), false, true); Va->SetJustification(ETextJustify::Right); Put(L, Va, FMargin(0), true, VAlign_Top); Put(V, L, FMargin(0, 3, 0, 1)); if (F.Bar >= 0) Put(V, Bar(this, F.Bar, Or(F.Tint, Amber)), FMargin(0, 1, 0, 5));
	}
}
void UDSPage::Hints(const FDSMenu& M)
{
	if (!Foot || !World.IsValid()) return; Foot->ClearChildren(); const bool bPad = World->In.bPad; const FDSRow* R = M.On(); auto Add = [&](const FString& K, const FString& T) { UBorder* B = Make<UBorder>(this); B->SetBrush(Box(FLinearColor(0.02f, 0.02f, 0.02f, 0.9f), Amber * 0.8f, 1.5f, 9)); B->SetPadding(FMargin(9, 1)); B->SetContent(Text(this, K, 16, Amber, true)); Put(Foot, B, FMargin(0, 0, 7, 0)); Put(Foot, Text(this, T, 17, Faint * 1.6f), FMargin(0, 0, 24, 0)); };
	if (R && R->bOn && (R->Do || R->Slide)) Add(FDSInput::Prompt(EDS::Accept, bPad), R->UseText.IsEmpty() ? FString(TEXT("Choose")) : R->UseText); if (R && R->Quick) Add(FDSInput::Prompt(EDS::Alt, bPad), R->QuickText); else if (M.OnAlt) Add(FDSInput::Prompt(EDS::Alt, bPad), M.AltText); if (R && R->More) Add(bPad ? TEXT("Y") : TEXT("F"), R->MoreText); if (M.bCanBack) Add(FDSInput::Prompt(EDS::Back, bPad), TEXT("Back")); if (M.Tabs.Num() > 1) Add(FDSInput::Prompt(EDS::TabPrev, bPad) + TEXT(" ") + FDSInput::Prompt(EDS::TabNext, bPad), TEXT("Tabs")); if (M.Panes.Num() > 1) Add(bPad ? TEXT("LT RT") : TEXT("Z C"), TEXT("Side"));
}
/** Every frame: the details of what's selected, and the focus where the menu says it is. */
void UDSPage::Follow(const FDSMenu& M, bool bTop)
{
	const bool bPad = World.IsValid() && World->In.bPad; if (Shown != M.Index || bPadWas != bPad) { Shown = M.Index; bPadWas = bPad; Detail(M); Hints(M); }
	SetVisibility(bTop ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible); if (!bTop) return;
	UDSButton* B = At(M.Index); if (!B) { if (!HasKeyboardFocus()) SetFocus(); return; }
	if (B->HasFocusedDescendants() || B->HasKeyboardFocus()) Lost = 0; else { ++Lost; B->SetFocus(); if (Scrolls.Num()) if (UScrollBox* S = Scrolls[FMath::Clamp(M.Rows[M.Index].Pane, 0, Scrolls.Num() - 1)]) S->ScrollWidgetIntoView(B, false, EDescendantScrollDestination::IntoView, 14); }
}
void UDSPage::OtherPane(const FDSMenu& M, int32 D)
{
	const FDSRow* R = M.On(); if (!R || M.Panes.Num() < 2) return; for (int32 K = 1; K < M.Panes.Num(); ++K) { const int32 P = (R->Pane + D * K + M.Panes.Num() * K) % M.Panes.Num(); const int32 I = M.Rows.IndexOfByPredicate([P](const FDSRow& X) { return X.Pane == P && !X.bHead; }); if (I >= 0 && At(I)) { At(I)->SetFocus(); return; } }
}
FReply UDSPage::NativeOnPreviewKeyDown(const FGeometry& G, const FKeyEvent& K) { return K.IsRepeat() && FSlateApplication::Get().GetNavigationActionFromKey(K) == EUINavigationAction::Accept ? FReply::Handled() : Super::NativeOnPreviewKeyDown(G, K); }      // the press that opened this doesn't choose anything
FReply UDSPage::NativeOnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	ADSWorld* W = World.Get(); const FDSMenu* M = W ? W->Menus.Top() : nullptr; if (!M || M->Id != MenuId) return FReply::Handled(); const FKey K = E.GetKey(); FDSMenus& Ms = W->Menus; auto Is = [&](std::initializer_list<FKey> L) { for (const FKey& X : L) if (X == K) return true; return false; }; if (E.IsRepeat()) return FReply::Handled();
	if (Is({ EKeys::Gamepad_FaceButton_Right, EKeys::Escape, EKeys::BackSpace })) Ms.Ask(MenuId, [&Ms] { Ms.Back(); });
	else if (Is({ EKeys::Gamepad_FaceButton_Left, EKeys::X, EKeys::RightMouseButton })) Ms.Ask(MenuId, [&Ms] { Ms.Quick(); });
	else if (Is({ EKeys::Gamepad_FaceButton_Top, EKeys::F })) Ms.Ask(MenuId, [&Ms] { Ms.More(); });
	else if (Is({ EKeys::Gamepad_RightShoulder, EKeys::E })) Ms.Ask(MenuId, [&Ms] { Ms.SetTab(Ms.Top()->Tab + 1); });
	else if (Is({ EKeys::Gamepad_LeftShoulder, EKeys::Q })) Ms.Ask(MenuId, [&Ms] { Ms.SetTab(Ms.Top()->Tab - 1); });
	else if (Is({ EKeys::Gamepad_RightTrigger, EKeys::C })) OtherPane(*M, 1); else if (Is({ EKeys::Gamepad_LeftTrigger, EKeys::Z })) OtherPane(*M, -1);
	else if (Is({ EKeys::Gamepad_Special_Right, EKeys::Gamepad_Special_Left, EKeys::P, EKeys::Tab, EKeys::I, EKeys::J }) && !W->bTitle) Ms.Ask(MenuId, [&Ms] { while (Ms.Top() && Ms.Top()->bCanBack) { const bool bPop = Ms.Top()->bPopup; Ms.Back(); if (!bPop) break; } });
	return FReply::Handled();
}
FReply UDSPage::NativeOnAnalogValueChanged(const FGeometry& G, const FAnalogInputEvent& E)
{
	if (E.GetKey() == EKeys::Gamepad_RightY) { if (UScrollBox* S = Side ? Side.Get() : Scrolls.Num() ? Scrolls[0].Get() : nullptr; S && FMath::Abs(E.GetAnalogValue()) > 0.2f) S->SetScrollOffset(FMath::Clamp(S->GetScrollOffset() - E.GetAnalogValue() * 16, 0.f, S->GetScrollOffsetOfEnd())); return FReply::Handled(); } return Super::NativeOnAnalogValueChanged(G, E);
}

// ---------------------------------------------------------------- all of them
/** A picture from a file with smaller copies of itself, so it stays clean at any size. */
static UTexture2D* Smooth(const FString& File)
{
	FImage Im; if (!FImageUtils::LoadImage(*File, Im)) return nullptr; Im.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB); UTexture2D* T = UTexture2D::CreateTransient(Im.SizeX, Im.SizeY, PF_B8G8R8A8); if (!T) return nullptr; T->bNotOfflineProcessed = true; T->SRGB = true; T->Filter = TF_Trilinear; T->LODGroup = TEXTUREGROUP_UI; T->NeverStream = true;
	auto& Mips = T->GetPlatformData()->Mips; int32 W = Im.SizeX, H = Im.SizeY; for (int32 L = 0; W >= 8 && H >= 8; ++L, W /= 2, H /= 2)
	{
		FImage At; if (L) Im.ResizeTo(At, W, H, ERawImageFormat::BGRA8, EGammaSpace::sRGB); const FImage& Use = L ? At : Im; if (L) Mips.Add(new FTexture2DMipMap(W, H, 1)); FTexture2DMipMap& M = Mips[L]; M.BulkData.Lock(LOCK_READ_WRITE); void* To = M.BulkData.Realloc(Use.RawData.Num()); FMemory::Memcpy(To, Use.RawData.GetData(), Use.RawData.Num()); M.BulkData.Unlock();
	}
	T->UpdateResource(); return T;
}
UTexture2D* UDSLayer::Icon(const FString& Name)
{
	static TMap<FString, TStrongObjectPtr<UTexture2D>> Got; if (Name.IsEmpty()) return nullptr; if (const auto* T = Got.Find(Name)) return T->Get(); const FString File = FPaths::ProjectContentDir() / TEXT("Icons") / FPaths::GetCleanFilename(Name) + TEXT(".png");
	UTexture2D* T = FApp::CanEverRender() && IFileManager::Get().FileExists(*File) ? Smooth(File) : nullptr; Got.Add(Name, TStrongObjectPtr<UTexture2D>(T)); return T;
}
void UDSLayer::NativeOnInitialized()
{
	Super::NativeOnInitialized(); Root = Make<UOverlay>(this); WidgetTree->RootWidget = Root; SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	const TSharedRef<FNavigationConfig> C = MakeShared<FNavigationConfig>(); C->bTabNavigation = false; C->KeyEventRules.Add(EKeys::W, EUINavigation::Up); C->KeyEventRules.Add(EKeys::S, EUINavigation::Down); C->KeyEventRules.Add(EKeys::A, EUINavigation::Left); C->KeyEventRules.Add(EKeys::D, EUINavigation::Right); FSlateApplication::Get().SetNavigationConfig(C);
}
bool UDSLayer::MouseMoved() { const FVector2D P(FSlateApplication::Get().GetCursorPos()); const bool b = FVector2D::Distance(P, Cursor) > 2; Cursor = P; return b; }
bool UDSLayer::Pressed() const { const UDSPage* P = Top(); return P && P->Buttons.ContainsByPredicate([](const auto& B) { return B && B->IsPressed(); }); }
void UDSLayer::Sync(ADSWorld& W)
{
	const TArray<FDSMenu>& L = W.Menus.All(); const bool bHad = Pages.Num() > 0;
	for (int32 I = Pages.Num() - 1; I >= 0; --I) if (!L.ContainsByPredicate([&](const FDSMenu& M) { return M.Id == Pages[I]->MenuId; })) { Pages[I]->DeactivateWidget(); Pages[I]->RemoveFromParent(); Pages.RemoveAt(I); }
	const FDSGuide* Gd = W.Guide.Get(); int32 Base = L.Num() - 1; while (Base > 0 && L[Base].bPopup) --Base;      // what shows: the last full page and any pop-outs on it
	for (int32 I = 0; I < L.Num(); ++I)
	{
		const FDSMenu& M = L[I]; const TObjectPtr<UDSPage>* Has = Pages.FindByPredicate([&](const TObjectPtr<UDSPage>& P) { return P->MenuId == M.Id; }); UDSPage* P = Has ? Has->Get() : nullptr; const bool bTop = I == L.Num() - 1;
		if (!P) { P = CreateWidget<UDSPage>(this); P->MenuId = M.Id; P->World = &W; Pages.Insert(P, FMath::Min(I, Pages.Num())); UOverlaySlot* S = Root->AddChildToOverlay(P); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
		if (I < Base) { P->SetVisibility(ESlateVisibility::Collapsed); continue; }
		if (P->Version != M.Version) P->Show(M, Gd && !Gd->bOver && (M.Name == TEXT("pack") || M.Name == TEXT("loot")) ? Gd->Text(W.In.bPad) : FString()); if (bTop && !P->IsActivated()) P->ActivateWidget(); P->Follow(M, bTop);
	}
	if (bHad && !Pages.Num()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}
