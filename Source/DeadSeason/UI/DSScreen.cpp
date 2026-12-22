#include "UI/DSScreen.h"
#include "Camera/CameraActor.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSUpdate.h"
#include "World/DSWorld.h"

static const FLinearColor Bone(0.80f, 0.74f, 0.62f), Dim(0.42f, 0.38f, 0.32f), Amber(1.0f, 0.60f, 0.16f), Rust(0.55f, 0.12f, 0.05f), Ink(0.010f, 0.009f, 0.008f), Good(0.42f, 0.62f, 0.25f);

void SDSScreen::Construct(const FArguments& A) { W = A._World; SetCanTick(false); ForceVolatile(true); SetVisibility(EVisibility::HitTestInvisible); }

namespace
{
	struct FPen
	{
		const FGeometry& G; FSlateWindowElementList& Out; int32& L; double K; FVector2D Off;       // drawn on a 1080-high page
		static FSlateFontInfo Font(int32 Size, bool bTitle)
		{
			static const FString Dir = FPaths::ProjectContentDir() / TEXT("Fonts/"); static const bool bOwn = IFileManager::Get().FileExists(*(Dir + TEXT("Title.ttf"))) && IFileManager::Get().FileExists(*(Dir + TEXT("Body.ttf")));
			return bOwn ? FSlateFontInfo(Dir + (bTitle ? TEXT("Title.ttf") : TEXT("Body.ttf")), Size * (bTitle ? 1.1f : 1.18f)) : FCoreStyle::GetDefaultFontStyle(bTitle ? TEXT("Bold") : TEXT("Regular"), Size);
		}
		FPaintGeometry At(FVector2D P, FVector2D Z) const { return G.ToPaintGeometry(FVector2f(Z * K), FSlateLayoutTransform(FVector2f(Off + P * K))); }
		void Box(FVector2D P, FVector2D Z, FLinearColor C) { FSlateDrawElement::MakeBox(Out, ++L, At(P, Z), FCoreStyle::Get().GetBrush("GenericWhiteBox"), ESlateDrawEffect::None, C); }
		void Edge(FVector2D P, FVector2D Z, FLinearColor C, double T = 2) { Box(P, { Z.X, T }, C); Box({ P.X, P.Y + Z.Y - T }, { Z.X, T }, C); Box(P, { T, Z.Y }, C); Box({ P.X + Z.X - T, P.Y }, { T, Z.Y }, C); }
		static FVector2D Size(const FString& T, int32 S, bool bTitle = false) { return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, Font(S, bTitle))); }
		void Text(const FString& T, FVector2D P, int32 S, FLinearColor C, double Align = 0, bool bTitle = false)
		{
			if (T.IsEmpty()) return; const FVector2D Z = Size(T, S, bTitle); P.X -= Z.X * Align; const FSlateFontInfo F = Font(FMath::Max(6, FMath::RoundToInt32(S * K)), bTitle);
			FLinearColor Sh(0, 0, 0, C.A * 0.85f); FSlateDrawElement::MakeText(Out, ++L, At(P + FVector2D(1.5, 1.5), Z + 40), T, F, ESlateDrawEffect::None, Sh); FSlateDrawElement::MakeText(Out, ++L, At(P, Z + 40), T, F, ESlateDrawEffect::None, C);
		}
		static TArray<FString> Wrap(const FString& T, int32 S, double Width)
		{
			TArray<FString> Out, Paras; T.ParseIntoArray(Paras, TEXT("\n"), false);
			for (const FString& P : Paras) { TArray<FString> Words; P.ParseIntoArray(Words, TEXT(" ")); FString Ln; for (const FString& Wd : Words) { const FString Try = Ln.IsEmpty() ? Wd : Ln + TEXT(" ") + Wd; if (!Ln.IsEmpty() && Size(Try, S).X > Width) { Out.Add(Ln); Ln = Wd; } else Ln = Try; } Out.Add(Ln); }
			return Out;
		}
		void Line(const TArray<FVector2D>& Pts, FLinearColor C, double T = 2, bool bSmooth = true) { TArray<FVector2f> V; for (const FVector2D& X : Pts) V.Add(FVector2f(X * K)); if (V.Num() > 1) FSlateDrawElement::MakeLines(Out, ++L, G.ToPaintGeometry(), V, ESlateDrawEffect::None, C, bSmooth, float(T * K)); }
		void Ring(FVector2D C, double R, FLinearColor Col, double T = 2) { TArray<FVector2D> V; for (int32 I = 0; I <= 64; ++I) V.Add(C + FVector2D(FMath::Cos(I * PI / 32), FMath::Sin(I * PI / 32)) * R); Line(V, Col, T); }
		void Disc(FVector2D C, double R, FLinearColor Col) { static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Keep; TSharedPtr<FSlateRoundedBoxBrush>& Br = Keep.FindOrAdd(int32(R * K * 4)); if (!Br) Br = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, float(R * K)); FSlateDrawElement::MakeBox(Out, ++L, At(C - FVector2D(R, R), FVector2D(R, R) * 2), Br.Get(), ESlateDrawEffect::None, Col); }
		void Arrow(FVector2D C, FVector2D Dir, double Z, FLinearColor Col) { const FVector2D S(-Dir.Y, Dir.X); for (double F = 0; F <= 1; F += 0.09) { const FVector2D M = C + Dir * Z * (1 - 2 * F); Line({ M - S * Z * F * 0.85, M + S * Z * F * 0.85 }, Col, Z * 0.24, false); } }
		void Bar(FVector2D P, double Wd, double H, double F, FLinearColor C) { Box(P - FVector2D(2, 2), { Wd + 4, H + 4 }, FLinearColor(0, 0, 0, 0.65f)); Box(P, { Wd, H }, FLinearColor(0.05f, 0.045f, 0.04f, 0.8f)); if (F > 0) Box(P, { Wd * FMath::Clamp(F, 0.0, 1.0), H }, C); }
	};
}

/** Where a world direction points on screen. The camera never turns, so the map never does either. */
static FVector2D OnScreen(const ADSWorld* D, const FVector& V) { const FRotator R(0, D->Camera ? D->Camera->GetActorRotation().Yaw : -45, 0); const FVector F = R.Vector(), Rt = FRotationMatrix(R).GetUnitAxis(EAxis::Y); return FVector2D(V | Rt, -(V | F)); }
static void DrawMap(FPen& P, const ADSWorld* D, const FDSGoal& Go, FVector2D C, double R, double Reach)
{
	const FVector Me = D->Player->GetActorLocation(); const double K = R / (Reach * 100); auto At = [&](const FVector& V) { return OnScreen(D, V - Me) * K; }; const double In = R - 5;
	P.Disc(C, R + 7, FLinearColor(0.012f, 0.010f, 0.008f, 0.92f)); P.Disc(C, R, FLinearColor(0.045f, 0.042f, 0.032f, 0.92f));
	auto Seg = [&](FVector2D A, FVector2D B, FLinearColor Col, double T) { const FVector2D V = B - A; const double Q = V | V, H = A | V, W = (A | A) - In * In; if (Q < 1e-6) return; const double Dd = H * H - Q * W; if (Dd <= 0) return; const double S = FMath::Sqrt(Dd), T0 = FMath::Max(0.0, (-H - S) / Q), T1 = FMath::Min(1.0, (-H + S) / Q); if (T0 < T1) P.Line({ C + A + V * T0, C + A + V * T1 }, Col, T); };
	const FJson Def = D->AreaDef(); for (const FJson& Rd : DSData::Objs(Def, TEXT("props"))) { if (DSData::Str(Rd, TEXT("type")) != TEXT("road")) continue; TArray<FVector2D> Pt; const TArray<TSharedPtr<FJsonValue>>* L; if (Rd->TryGetArrayField(TEXT("points"), L) || Rd->TryGetArrayField(TEXT("path"), L)) for (const auto& V : *L) { const auto& X = V->AsArray(); if (X.Num() > 1) Pt.Add({ X[0]->AsNumber(), X[1]->AsNumber() }); } else { Pt.Add(DSData::Vec2(Rd, TEXT("from"))); Pt.Add(DSData::Vec2(Rd, TEXT("to"))); } for (int32 I = 1; I < Pt.Num(); ++I) Seg(At(DSData::ToWorld(Pt[I - 1])), At(DSData::ToWorld(Pt[I])), FLinearColor(0.16f, 0.14f, 0.11f), FMath::Max(3.0, DSData::Num(Rd, TEXT("width"), 6) * 100 * K)); }
	static const TSet<FString> Houses = { TEXT("house"), TEXT("shop"), TEXT("barn"), TEXT("church"), TEXT("gas_station") }; for (const TCHAR* Kd : { TEXT("props"), TEXT("plots") }) for (const FJson& B : DSData::Objs(Def, Kd)) { if (*Kd == TEXT('p') && Kd[1] == TEXT('r') && !Houses.Contains(DSData::Str(B, TEXT("type")))) continue; const FString Id = DSData::Str(B, TEXT("building")); if (Id == TEXT("palisade") || (!Id.IsEmpty() && D->S().Level(Id) <= 0 && Id != TEXT("farmhouse"))) continue; const FVector2D Ps = DSData::Vec2(B, TEXT("pos")), Z = DSData::Vec2(B, TEXT("size"), FVector2D(6, 5)) / 2; const double An = FMath::DegreesToRadians(-DSData::Num(B, TEXT("rot"))); FVector2D Q[4]; for (int32 I = 0; I < 4; ++I) { const FVector2D V((I == 1 || I == 2 ? 1 : -1) * Z.X, (I > 1 ? 1 : -1) * Z.Y); Q[I] = At(DSData::ToWorld(Ps + V.GetRotated(FMath::RadiansToDegrees(An)))); } for (int32 I = 0; I < 4; ++I) Seg(Q[I], Q[(I + 1) % 4], FLinearColor(0.50f, 0.40f, 0.24f), 2); }
	if (D->Home() && D->S().MaxWallHp() > 0) { const auto& Wl = D->S().Wall; for (int32 I = 0; I < Wl.Sections.Num(); ++I) for (int32 J = 0; J < 4; ++J) Seg(At(DSData::ToWorld(Wl.SectionPoint(I, J / 4.0))), At(DSData::ToWorld(Wl.SectionPoint(I, (J + 1) / 4.0))), D->S().Broken(I) ? FLinearColor(0.9f, 0.15f, 0.05f) : FLinearColor(0.72f, 0.50f, 0.22f), 3); }
	auto Dot = [&](const FVector& V, FLinearColor Col, double Z) { const FVector2D X = At(V); if (X.Size() < In - Z) P.Disc(C + X, Z, Col); };
	for (const FDSSpot& S : D->Area->Spots) if (!S.bUsed && (S.Id.StartsWith(TEXT("drop_")) || S.Type == TEXT("plan_table") || S.Type == TEXT("stash") || S.Type == TEXT("travel") || S.Type == TEXT("rescue"))) Dot(S.Pos, S.Type == TEXT("rescue") ? Good * 1.6f : Dim * 1.5f, 3);
	for (const auto& X : D->People) if (X && !X->bGone && X != D->Player) { const bool bDead = X->Kind == EDSKind::Dead; if (!bDead || D->bRaid || FVector::Dist2D(X->GetActorLocation(), Me) < 1400) Dot(X->GetActorLocation(), bDead ? FLinearColor(0.85f, 0.12f, 0.05f) : Good * 1.7f, 3.5); }
	P.Ring(C, R, FLinearColor(0.50f, 0.36f, 0.17f), 3); P.Ring(C, R + 6, FLinearColor(0.20f, 0.14f, 0.07f), 2);
	const FVector2D N = OnScreen(D, FVector(1, 0, 0)).GetSafeNormal(); for (int32 I = 0; I < 8; ++I) { const FVector2D V = N.GetRotated(I * 45); P.Line({ C + V * (R - (I % 2 ? 5 : 9)), C + V * R }, FLinearColor(0.72f, 0.54f, 0.28f), 2); }
	P.Disc(C + N * (R + 3), 13, FLinearColor(0.02f, 0.017f, 0.012f)); P.Ring(C + N * (R + 3), 13, FLinearColor(0.72f, 0.54f, 0.28f), 2); P.Text(TEXT("N"), C + N * (R + 3) - FVector2D(0, 13), 15, Bone, 0.5, true);
	P.Arrow(C, OnScreen(D, D->Player->GetActorForwardVector()).GetSafeNormal(), 9, Bone);
	if (Go.bAt) { const FVector Via = D->Through(Go.At); const FVector2D X = At(Via); if (X.Size() < In - 10) { P.Disc(C + X, 8 + FMath::Sin(D->Now * 4) * 1.5, FLinearColor(Amber.R, Amber.G, Amber.B, 0.35f)); P.Disc(C + X, 5, Amber); } else { const FVector2D V = X.GetSafeNormal(); P.Arrow(C + V * (R - 6), V, 15, Amber); } }
}

int32 SDSScreen::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 L, const FWidgetStyle&, bool) const
{
	ADSWorld* D = W.Get(); if (!D || !D->Game) return L; const FDSState& S = D->S(); const FVector2D Full(G.GetLocalSize()); const double K = FMath::Min(Full.Y / 1080, Full.X / 1500), Wd = Full.X / K, Ht = Full.Y / K; FPen P{ G, Out, L, K, FVector2D::ZeroVector }; const bool bPad = D->In.bPad;
	auto Fade = [](FLinearColor C, float A) { C.A *= A; return C; };
	if (S.Weather == TEXT("rain") || S.Weather == TEXT("snow") || S.Weather == TEXT("blizzard"))       // weather in front of the lens
	{
		const bool bRain = S.Weather == TEXT("rain"); FRandomStream R(5); const double T = D->Now; const int32 N = S.Weather == TEXT("blizzard") ? 260 : bRain ? 150 : 130;
		for (int32 I = 0; I < N; ++I) { const double V = bRain ? R.FRandRange(1500, 2100) : R.FRandRange(90, 220) * (N > 200 ? 3 : 1), X0 = R.FRandRange(-0.1, 1.1) * Wd, Y0 = R.FRand() * Ht, Y = FMath::Fmod(Y0 + V * T, Ht + 60) - 40, X = bRain ? X0 - Y * 0.08 : FMath::Fmod(X0 + (N > 200 ? T * 500 : 0) + FMath::Sin(T * 0.8 + I) * 30, Wd * 1.1); P.Box({ X, Y }, bRain ? FVector2D(1.2, 26) : FVector2D(3.4, 3.4) * R.FRandRange(0.6, 1.3), bRain ? FLinearColor(0.6f, 0.7f, 0.8f, 0.16f) : FLinearColor(0.85f, 0.88f, 0.92f, 0.6f)); }
	}
	if (D->bTitle) { const FString U = FDSUpdate::Get().Status(); P.Text(TEXT("Version ") + FDSUpdate::Version(), { Wd - 44, 1016 }, 15, Dim * 1.3f, 1); if (!U.IsEmpty()) P.Text(U, { Wd - 44, 988 }, 17, Bone, 1); }
	if (!D->bTitle && D->Player)
	{
		const FDSSurvivor* M = S.Roster.Find(D->Player->Id); if (!M) return L; const double Max = S.MaxHp(D->Player->Id);
		if (D->HitFlash > 0) for (int32 E = 0; E < 4; ++E)
		{
			const FLinearColor C(0.45f, 0.01f, 0, D->HitFlash * 0.55f), Z(0.45f, 0.01f, 0, 0); const double T = 170; const bool bAcross = E > 1; const FVector2D At2(E == 3 ? Wd - T : 0, E == 1 ? Ht - T : 0), Sz(bAcross ? T : Wd, bAcross ? Ht : T);
			TArray<FSlateGradientStop> St; St.Emplace(FVector2f(0, 0), E % 2 ? Z : C); St.Emplace(FVector2f(Sz * K), E % 2 ? C : Z); FSlateDrawElement::MakeGradient(Out, ++L, P.At(At2, Sz), St, bAcross ? Orient_Vertical : Orient_Horizontal);
		}
		// you: health, stamina and only the needs that need attention
		const double Y = Ht - 92; P.Bar({ 44, Y }, 300, 16, M->Hp / Max, M->Hp < Max * 0.3 ? FLinearColor(0.75f, 0.08f, 0.04f) : FLinearColor(0.42f, 0.09f, 0.06f)); P.Bar({ 44, Y + 24 }, 220, 7, D->Stamina / FMath::Max(1.0, DSData::Num(D->Player->Data, TEXT("stamina"), 100)), FLinearColor(0.55f, 0.48f, 0.26f));
		double X = 44; auto Need = [&](const TCHAR* N, double V, bool bUp) { const double F = bUp ? 100 - V : V; if (F > 45) return; const FLinearColor C = F < 20 ? FLinearColor(0.9f, 0.2f, 0.08f) : Amber; P.Text(N, { X, Y + 38 }, 17, C); X += FPen::Size(N, 17).X + 20; };
		Need(TEXT("Hungry"), M->Hunger, false); Need(TEXT("Thirsty"), M->Thirst, false); Need(TEXT("Tired"), M->Fatigue, true); Need(TEXT("Cold"), M->Warmth, false);
		// weapon
		const FJson We = DSData::Weapon(D->Player->Weapon); P.Text(DSData::ItemName(D->Player->Weapon), { Wd - 44, Ht - 112 }, 22, Bone, 1, true);
		if (DSData::Has(We, TEXT("ammo"))) P.Text(D->ReloadT > 0 ? FString(TEXT("Reloading")) : FString::Printf(TEXT("%d / %d"), D->S().Held(D->Player->Id) ? D->S().Held(D->Player->Id)->Rounds : 0, M->Pack.Count(DSData::Str(We, TEXT("ammo")))), { Wd - 44, Ht - 74 }, 19, Dim * 1.5f, 1);
		// the map: north marked, what's around you, and where the task is
		const FDSGoal Go = !D->Guide || D->Guide->Step >= FDSGuide::End ? D->Goal() : FDSGoal(); const FVector2D Mc(Wd - 150, 150); const double Mr = 104, Reach = D->Home() ? 42 : 34; DrawMap(P, D, Go, Mc, Mr, Reach);
		double Cy = 272; auto Ln2 = [&](const FString& T, int32 Z, FLinearColor C, bool bT = false) { P.Text(T, { Mc.X, Cy }, Z, C, 0.5, bT); Cy += bT ? 36 : 27; };
		Ln2(FString::Printf(TEXT("Day %d   %s"), S.Day, *S.ClockText()), 21, Bone, true); Ln2(DSData::Str(S.Season(), TEXT("name")) + (S.Weather == TEXT("clear") ? FString() : TEXT(", ") + S.Weather), 16, Dim * 1.4f);
		if (D->Home() || S.RaidTonight()) { const int32 N = S.DaysUntilRaid(); const bool bNow = S.RaidTonight() && !S.bRaidFought; if (D->bRaid) Ln2(FString::Printf(TEXT("Horde: %d left"), D->RaidLeft + D->Alive(true)), 17, FLinearColor(0.9f, 0.2f, 0.08f)); else if (bNow) Ln2(TEXT("Horde tonight"), 17, FLinearColor(0.9f, 0.2f, 0.08f)); else if (N > 0) Ln2(N == 1 ? FString(TEXT("Horde tomorrow night")) : FString::Printf(TEXT("Horde in %d days"), N), 16, N == 1 ? Amber : Dim * 1.4f); }
		// the task
		if (!Go.Text.IsEmpty() && !D->Menus.Any())
		{
			P.Box({ 44, 41 }, { 4, Go.bAt || Go.Need > 1 ? 50.0 : 26.0 }, Amber); P.Text(Go.Text, { 60, 36 }, 20, Bone); FString Sub = Go.Need > 1 ? FString::Printf(TEXT("%d of %d"), Go.Have, Go.Need) : FString();
			if (Go.bAt) { const double M2 = FVector::Dist2D(Go.At, D->Player->GetActorLocation()) / 100; if (M2 > 4) Sub += (Sub.IsEmpty() ? TEXT("") : TEXT("     ")) + FString::Printf(TEXT("%d yd away"), FMath::RoundToInt32(M2 * 1.094)); } P.Text(Sub, { 60, 64 }, 16, Dim * 1.6f);
		}
		// use prompt
		if (!D->Menus.Any()) { if (D->SearchT >= 0) { P.Text(D->bHoldSearch ? TEXT("Burning the nest. Keep holding.") : TEXT("Searching"), { Wd / 2, Ht * 0.70 }, 15, Bone, 0.5); P.Bar({ Wd / 2 - 110, Ht * 0.70 + 28 }, 220, 8, D->SearchT / D->SearchLen, Amber); }
			else if (D->Area && D->Area->Spots.IsValidIndex(D->NearSpot)) { const FString Key = FDSInput::Prompt(EDS::Interact, bPad), T = D->Area->Spots[D->NearSpot].Label; const double Kw = FPen::Size(Key, 15, true).X + 18, Tw = FPen::Size(T, 16).X, X0 = Wd / 2 - (Kw + 12 + Tw) / 2, Y0 = Ht * 0.72; P.Box({ X0, Y0 }, { Kw, 28 }, FLinearColor(0.02f, 0.02f, 0.02f, 0.85f)); P.Edge({ X0, Y0 }, { Kw, 28 }, Amber); P.Text(Key, { X0 + Kw / 2, Y0 + 3 }, 15, Amber, 0.5, true); P.Text(T, { X0 + Kw + 12, Y0 + 2 }, 16, Bone); } }
	}
	const double Now = D->Now; double Ty = Ht - 176; for (int32 I = D->Toasts.Num() - 1; I >= 0; --I) { const FDSToast& T = D->Toasts[I]; const float A = float(FMath::Clamp((T.Until - Now) * 2, 0.0, 1.0)); P.Text(T.Text, { Wd / 2, Ty }, 19, Fade(T.Kind == TEXT("danger") ? FLinearColor(0.95f, 0.22f, 0.10f) : T.Kind == TEXT("warn") ? Amber : T.Kind == TEXT("loot") || T.Kind == TEXT("rescue") || T.Kind == TEXT("quest") ? Good * 1.5f : Bone, A), 0.5); Ty -= 32; }
	if (Now < D->BannerUntil && !D->Menus.Any()) { const float A = float(FMath::Clamp((D->BannerUntil - Now), 0.0, 1.0)); P.Text(D->BannerText, { Wd / 2, Ht * 0.17 }, 44, Fade(Bone, A), 0.5, true); P.Text(D->BannerSub, { Wd / 2, Ht * 0.17 + 70 }, 20, Fade(Bone * 0.8f, A), 0.5); }
	D->Menus.Hot.Reset(); D->Menus.HotTabs.Reset();
	if (const FDSMenu* M = D->Menus.Top())
	{
		const bool bTitle = M->Name == TEXT("title"); if (!bTitle) P.Box({ 0, 0 }, { Wd, Ht }, FLinearColor(0, 0, 0, 0.55f));
		const double Pw = bTitle ? 460 : M->bWide ? 1080 : 760, Px = bTitle ? 110 : (Wd - Pw) / 2; double Py = bTitle ? 210 : 110; const double Ph = Ht - 220; if (bTitle) { P.Text(TEXT("DEAD SEASON"), { Px, Py }, 64, Bone, 0, true); P.Text(TEXT("Early Unreal build"), { Px + 4, Py + 92 }, 14, Amber); Py += 170; }
		else { P.Box({ Px, Py }, { Pw, Ph }, FLinearColor(Ink.R, Ink.G, Ink.B, 0.94f)); P.Edge({ Px, Py }, { Pw, Ph }, FLinearColor(0.16f, 0.12f, 0.08f)); P.Text(M->Title, { Px + 36, Py + 24 }, 28, Bone, 0, true); Py += 84; }
		auto Screen = [&](FVector2D A, FVector2D Z) { const FVector2D A2(G.LocalToAbsolute(FVector2f(A * K)) - FVector2f(G.LocalToAbsolute(FVector2f::ZeroVector))), Z2(G.LocalToAbsolute(FVector2f((A + Z) * K)) - FVector2f(G.LocalToAbsolute(FVector2f::ZeroVector))); return FBox2D(A2, Z2); };
		if (M->Tabs.Num()) { double X = Px + 36; for (int32 I = 0; I < M->Tabs.Num(); ++I) { const double Tw = FPen::Size(M->Tabs[I], 16, true).X; P.Text(M->Tabs[I], { X, Py }, 16, I == M->Tab ? Amber : Dim * 1.4f, 0, true); if (I == M->Tab) P.Box({ X, Py + 28 }, { Tw, 3 }, Amber); D->Menus.HotTabs.Emplace(Screen({ X - 8, Py - 4 }, { Tw + 16, 36 }), I); X += Tw + 34; } Py += 52; }
		if (!M->Body.IsEmpty()) { int32 N = 0; const int32 Fs = 15; for (const FString& Ln : FPen::Wrap(M->Body, Fs, Pw - 72)) { if (++N > 22) break; P.Text(Ln, { Px + 36, Py }, Fs, Bone * 0.9f); Py += 24; } Py += 16; }
		const double Bottom = bTitle ? Ht - 60 : 110 + Ph - 84, Rh = 42; D->Menus.Shown = FMath::Max(3, int32((Bottom - Py) / Rh)); const int32 Top = FMath::Clamp(M->Top, FMath::Max(0, M->Index - D->Menus.Shown + 1), FMath::Max(0, M->Index));
		for (int32 I = Top; I < M->Rows.Num() && I < Top + D->Menus.Shown; ++I)
		{
			const FDSRow& R = M->Rows[I]; const bool bOn = I == M->Index; const double Y = Py + (I - Top) * Rh, Xr = bTitle ? Px : Px + 24, Wr = bTitle ? Pw : Pw - 48;
			if (bOn) { P.Box({ Xr, Y }, { Wr, Rh - 6 }, FLinearColor(0.20f, 0.085f, 0.02f, 0.92f)); P.Edge({ Xr, Y }, { Wr, Rh - 6 }, Amber, 2.5); P.Box({ Xr - 9, Y + 9 }, { 5, Rh - 24 }, Amber); }
			const FLinearColor C = !R.bOn ? Dim : R.Tint.A > 0 ? R.Tint : bOn ? FLinearColor(1, 0.92f, 0.78f) : Bone; P.Text(R.Text, { Xr + (bOn ? 20 : 14), Y + 2 }, 17, C); P.Text(R.Slide && bOn ? TEXT("<  ") + R.Right + TEXT("  >") : R.Right, { Xr + Wr - 16, Y + 4 }, 15, R.bOn ? C : Dim, 1);
			D->Menus.Hot.Emplace(Screen({ Xr, Y }, { Wr, Rh - 6 }), I);
		}
		if (M->Rows.Num() > D->Menus.Shown) { const double H = D->Menus.Shown * Rh, F = double(D->Menus.Shown) / M->Rows.Num(); P.Box({ Px + Pw - 14, Py }, { 4, H }, FLinearColor(0.08f, 0.07f, 0.06f)); P.Box({ Px + Pw - 14, Py + H * Top / M->Rows.Num() }, { 4, H * F }, Dim); }
		const double Hy = bTitle ? Ht - 66 : 110 + Ph - 68; if (M->Rows.IsValidIndex(M->Index) && !M->Rows[M->Index].Help.IsEmpty()) P.Text(M->Rows[M->Index].Help, { bTitle ? 110 : Px + 36, Hy }, 14, M->Rows[M->Index].bOn ? Bone * 0.8f : Amber);
		FString Hint = FDSInput::Prompt(EDS::Accept, bPad) + TEXT("  Choose"); if (M->bCanBack) Hint += TEXT("      ") + FDSInput::Prompt(EDS::Back, bPad) + TEXT("  Back"); if (M->OnAlt) Hint += TEXT("      ") + FDSInput::Prompt(EDS::Alt, bPad) + TEXT("  ") + M->AltText; if (M->Tabs.Num()) Hint += TEXT("      ") + FDSInput::Prompt(EDS::TabPrev, bPad) + TEXT(" / ") + FDSInput::Prompt(EDS::TabNext, bPad) + TEXT("  Tabs"); P.Text(Hint, { bTitle ? 110 : Px + 36, Hy + 28 }, 13, Dim * 1.3f);
	}
	if (D->Guide && !D->Guide->bOver)          // the first day's steps, also beside the pack
	{
		const FDSMenu* M = D->Menus.Top(); const double Wide = M ? (Wd - (M->bWide ? 1080 : 760)) / 2 - 88 : 430; if (Wide > 200 && (!M || M->Name == TEXT("pack") || M->Name == TEXT("loot")))
		{
			const auto Ln = FPen::Wrap(D->Guide->Text(bPad), 19, Wide); const bool bEnd = D->Guide->Step >= FDSGuide::End; const double Y0 = bEnd ? 84 : 34; P.Box({ 28, Y0 - 10 }, { Wide + 32, 74.0 + Ln.Num() * 30 }, FLinearColor(0.01f, 0.009f, 0.008f, 0.72f)); P.Box({ 28, Y0 - 10 }, { 4, 74.0 + Ln.Num() * 30 }, D->Guide->bDone ? Good * 1.5f : Amber);
			P.Text(D->Guide->Title(), { 46, Y0 - 4 }, 23, D->Guide->bDone ? Good * 1.5f : Amber, 0, true); double Yt = Y0 + 34; for (const FString& X : Ln) { P.Text(X, { 46, Yt }, 19, Bone); Yt += 30; }
			if (!M && D->Guide->Step < 2) P.Text(FDSInput::Prompt(EDS::Pause, bPad) + TEXT(" to skip the tutorial"), { 46, Yt + 8 }, 14, Dim * 1.4f);
		}
	}
	if (!D->bTitle && D->Net) { double Y = 926; for (const auto& F : D->Net->Mates()) { P.Text(F.Name, { 44, Y }, 15, Bone); P.Bar({ 210, Y + 7 }, 132, 8, F.Health, Rust); Y -= 28; } }
	if (D->FadeIn > 0) P.Box({ 0, 0 }, { Wd, Ht }, FLinearColor(0, 0, 0, FMath::Min(1.f, D->FadeIn)));
	return L;
}
