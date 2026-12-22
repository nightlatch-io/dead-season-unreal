#include "World/DSPlay.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogDSPlay, Log, All);
#if UE_BUILD_SHIPPING
TSharedPtr<FDSPlay> FDSPlay::Make() { return nullptr; } void FDSPlay::Tick(ADSWorld&, float) {} void FDSPlay::Next(ADSWorld&) {} void FDSPlay::Say(const FString&) {} void FDSPlay::Check(ADSWorld&) {}
#else
static int32 KeyOf(const FString& N)
{
	static const TCHAR* K[] = { TEXT("interact"), TEXT("dodge"), TEXT("reload"), TEXT("pack"), TEXT("attack"), TEXT("aim"), TEXT("next"), TEXT("prev"), TEXT("sprint"), TEXT("sprinthold"), TEXT("torch"), TEXT("quick"), TEXT("pause"), TEXT("journal"), TEXT("zoomin"), TEXT("zoomout"), TEXT("up"), TEXT("down"), TEXT("left"), TEXT("right"), TEXT("accept"), TEXT("back"), TEXT("tabnext"), TEXT("tabprev"), TEXT("alt"), TEXT("click") };
	static_assert(UE_ARRAY_COUNT(K) == int32(EDS::Count)); for (int32 I = 0; I < int32(EDS::Count); ++I) if (N == K[I]) return I; UE_LOG(LogDSPlay, Error, TEXT("no key %s"), *N); return 0;
}
TSharedPtr<FDSPlay> FDSPlay::Make()
{
	FString F; if (!FParse::Value(FCommandLine::Get(), TEXT("DSPlay="), F)) return nullptr; auto P = MakeShared<FDSPlay>(); if (!FFileHelper::LoadFileToStringArray(P->Lines, *F)) { UE_LOG(LogDSPlay, Error, TEXT("can't read %s"), *F); return nullptr; }
	FParse::Value(FCommandLine::Get(), TEXT("DSOut="), P->Out); return P;
}
void FDSPlay::Say(const FString& T) { UE_LOG(LogDSPlay, Display, TEXT("%s"), *T); }
void FDSPlay::Check(ADSWorld& W)          // focus must always be on a real row while a menu is open
{
	const FDSMenu* M = W.Menus.Top(); if (M && !M->Rows.IsValidIndex(M->Index)) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FOCUS LOST in %s: %d of %d"), *M->Name, M->Index, M->Rows.Num()); }
	if (W.Player && !W.Player->bGone && !W.Player->Body->IsVisible()) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("PLAYER HIDDEN")); }
}
void FDSPlay::Next(ADSWorld& W)
{
	Keys.Empty(); Move = Aim = FVector2D::ZeroVector; bMash = bFight = false; if (At >= Lines.Num()) { Say(FString::Printf(TEXT("END bad=%d"), Bad)); FPlatformMisc::RequestExit(false); Left = 1e9; return; }
	const FString Ln = Lines[At++].TrimStartAndEnd(); if (Ln.IsEmpty() || Ln.StartsWith(TEXT("#"))) { Left = 0; return; } TArray<FString> A; Ln.ParseIntoArrayWS(A); const FString C = A[0]; A.SetNum(8); if (!W.Player && (C == TEXT("spot") || C == TEXT("near") || C == TEXT("weapon") || C == TEXT("hurt") || C == TEXT("give"))) { Say(TEXT("skipped, no player: ") + Ln); Left = 0; return; } auto N = [&](int32 I) { return FCString::Atod(*A[I]); }; Left = 0.05; FDSState& S = W.S(); const FString Rest = Ln.Mid(C.Len()).TrimStart();
	auto AddKeys = [&](int32 From) { for (int32 I = From; I < 8 && !A[I].IsEmpty(); ++I) Keys.Add(KeyOf(A[I])); };
	if (C == TEXT("wait")) Left = N(1);
	else if (C == TEXT("press")) { Keys.Add(KeyOf(A[1])); Left = 0.06; Lines.Insert(TEXT("wait 0.08"), At); }
	else if (C == TEXT("hold")) { Left = N(1); AddKeys(2); }
	else if (C == TEXT("move")) { Move = { N(1), N(2) }; Left = N(3); AddKeys(4); }
	else if (C == TEXT("aim")) { Aim = { N(1), N(2) }; Left = N(3); AddKeys(4); }
	else if (C == TEXT("fight")) { bFight = true; Left = N(1); } else if (C == TEXT("mash")) { bMash = true; Left = N(1); }
	else if (C == TEXT("new")) W.NewGame(A[1]); else if (C == TEXT("load")) W.LoadGame(A[1]); else if (C == TEXT("title")) W.Title();
	else if (C == TEXT("area")) { W.Menus.CloseAll(); W.LoadArea(A[1]); } else if (C == TEXT("close")) W.Menus.CloseAll();
	else if (C == TEXT("hour")) S.Minute = N(1) * 60; else if (C == TEXT("weather")) S.Weather = A[1]; else if (C == TEXT("day")) S.Day = int32(N(1)); else if (C == TEXT("advance")) S.Advance(N(1));
	else if (C == TEXT("tp")) { if (W.Player) W.Player->SetActorLocation(W.Area->Grid.Nearest(DSData::ToWorld({ N(1), N(2) }))); }
	else if (C == TEXT("spot")) { const FDSSpot* P = W.Area->Spots.FindByPredicate([&](const FDSSpot& X) { return X.Type == A[1] || X.Id == A[1]; }); if (P) W.Player->SetActorLocation(W.Area->Grid.Nearest(P->Pos)); else { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("no spot %s"), *A[1]); } }
	else if (C == TEXT("near")) { for (int32 I = 0; I < int32(N(2)); ++I) W.Spawn(A[1], W.Player->GetActorLocation() + FVector(FMath::Cos(I * 1.3), FMath::Sin(I * 1.3), 0) * N(3) * 100); }
	else if (C == TEXT("weapon")) { FDSSurvivor* M = S.Roster.Find(S.Player); M->Weapons.AddUnique(A[1]); M->Equipped = M->Weapons.Find(A[1]); M->bGearSet = true; W.Player->Hold(S.HeldWeapon(S.Player)); } else if (C == TEXT("give")) S.Roster.Find(S.Player)->Pack.FindOrAdd(A[1]) += int32(N(2)); else if (C == TEXT("store")) S.Add(A[1], int32(N(2)));
	else if (C == TEXT("level")) { FDSBuilding& B = S.Buildings.FindOrAdd(A[1]); B.Level = B.Target = int32(N(2)); S.RestoreWall(); W.LoadArea(TEXT("homestead")); } else if (C == TEXT("raid")) { W.bRaid = false; S.bRaidFought = false; W.StartRaid(); } else if (C == TEXT("god")) W.bGod = true; else if (C == TEXT("hurt")) W.HurtPerson(W.Player, N(1), W.Player->GetActorLocation() + FVector(100, 0, 0));
	else if (C == TEXT("shot")) { FScreenshotRequest::RequestScreenshot(Out / A[1] + TEXT(".png"), true, false); Left = 0.25; } else if (C == TEXT("perf0")) { Frames = Time = Worst = 0; }
	else if (C == TEXT("perf")) Say(FString::Printf(TEXT("PERF %s %.1f fps avg, worst frame %.0f ms"), *Rest, Frames / FMath::Max(0.001, Time), Worst * 1000));
	else if (C == TEXT("guide")) W.StartGuide();
	else if (C == TEXT("spawn")) { if (!W.Player || !W.Spawn(A[1], W.Player->GetActorLocation() + FVector(N(2) * 100, N(3) * 100, 0))) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: can't spawn %s"), At, *A[1]); } }
	else if (C == TEXT("unplug")) bUnplug = true;
	else if (C == TEXT("step")) { const int32 Is = W.Guide ? W.Guide->Step : -1; if (Is != int32(N(1))) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: tutorial step %d, wanted %s"), At, Is, *A[1]); } else Say(TEXT("ok   step ") + A[1]); }
	else if (C == TEXT("dead")) { for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead && !Z->bGone) { const FVector2D Q = DSData::ToData(Z->GetActorLocation()), G = DSData::ToData(Z->Goal); Say(FString::Printf(TEXT("dead %.1f,%.1f mind %d goal %.1f,%.1f hp %.0f T %.1f"), Q.X, Q.Y, int32(Z->Mind), G.X, G.Y, Z->Hp, Z->T)); } }
	else if (C == TEXT("say"))
	{
		const FDSMenu* M = W.Menus.Top(); const FDSSurvivor* P = S.Roster.Find(S.Player); const FVector2D L = W.Player ? DSData::ToData(W.Player->GetActorLocation()) : FVector2D::ZeroVector;
		Say(FString::Printf(TEXT("%s | day %d %s %s area=%s pos=%.1f,%.1f hp=%.0f stamina=%.0f weapon=%s alive=%d kills=%d raid=%d menu=%s row=%s near=%s wall=%.0f/%.0f"), *Rest, S.Day, *S.ClockText(), *S.Weather, W.Area ? *W.Area->Id : TEXT("-"), L.X, L.Y, P ? P->Hp : -1.0, W.Stamina, W.Player ? *W.Player->Weapon : TEXT("-"), W.Alive(), S.Kills, int32(W.bRaid), M ? *M->Name : TEXT("-"), M && M->Rows.IsValidIndex(M->Index) ? *M->Rows[M->Index].Text : TEXT("-"), W.Area && W.Area->Spots.IsValidIndex(W.NearSpot) ? *W.Area->Spots[W.NearSpot].Label : TEXT("-"), S.WallHp(), S.MaxWallHp()));
	}
	else if (C == TEXT("expect"))      // expect menu <name|none> | area <id> | kills <n> | alivebelow <n> | near <text> | row <text>
	{
		const FDSMenu* M = W.Menus.Top(); const FString Want = Rest.Mid(A[1].Len()).TrimStart(); bool b = false; FString Got;
		if (A[1] == TEXT("menu")) { Got = M ? M->Name : TEXT("none"); b = Got == Want; } else if (A[1] == TEXT("area")) { Got = W.Area->Id; b = Got == Want; } else if (A[1] == TEXT("kills")) { Got = FString::FromInt(S.Kills); b = S.Kills >= int32(N(2)); } else if (A[1] == TEXT("alivebelow")) { Got = FString::FromInt(W.Alive()); b = W.Alive() < int32(N(2)); }
		else if (A[1] == TEXT("near")) { Got = W.Area->Spots.IsValidIndex(W.NearSpot) ? W.Area->Spots[W.NearSpot].Label : TEXT("none"); b = Got.Contains(Want); } else if (A[1] == TEXT("row")) { Got = M && M->Rows.IsValidIndex(M->Index) ? M->Rows[M->Index].Text : TEXT("none"); b = Got.Contains(Want); }
		if (b) Say(TEXT("ok   ") + Rest); else { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: expected %s, got %s"), At, *Rest, *Got); }
	}
	else { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("don't know '%s'"), *Ln); }
}
void FDSPlay::Tick(ADSWorld& W, float Dt)
{
	W.In.bScripted = true; W.In.bPad = true; ++Frames; Time += Dt; Worst = FMath::Max(Worst, double(Dt)); Dt = FMath::Min(Dt, 0.05f); Left -= Dt; for (int32 I = 0; Left <= 0 && I < 50; ++I) Next(W);
	if (bMash && R.FRand() < 0.35)
	{
		Keys.Empty(); const EDS All[] = { EDS::Accept, EDS::Accept, EDS::Back, EDS::Up, EDS::Down, EDS::Down, EDS::Left, EDS::Right, EDS::TabNext, EDS::TabPrev, EDS::Alt, EDS::Pause, EDS::Pack, EDS::Journal, EDS::Interact }; const EDS K = All[R.RandHelper(UE_ARRAY_COUNT(All))]; const FDSMenu* M = W.Menus.Top();
		if (!(M && K == EDS::Accept && M->Rows.IsValidIndex(M->Index) && M->Rows[M->Index].Text == TEXT("Quit"))) Keys.Add(int32(K)); if (K == EDS::Accept) Move = FVector2D::ZeroVector; else Move = { R.FRandRange(-1, 1), R.FRandRange(-1, 1) };
	}
	W.In.Begin(); for (int32 K : Keys) W.In.Press(EDS(K)); W.In.Move = Move; W.In.Aim = Aim; W.In.bPadLost = bUnplug; bUnplug = false;
	if (bFight && W.Player && !W.Player->bGone && !W.Menus.Any())      // aim at the nearest one and swing
	{
		ADSPerson* B = nullptr; double Bd = 1e9; for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const double D = FVector::Dist2D(Z->GetActorLocation(), W.Player->GetActorLocation()); D < Bd) { Bd = D; B = Z; }
		if (B) { const FVector V = FRotator(0, 45, 0).RotateVector((B->GetActorLocation() - W.Player->GetActorLocation()).GetSafeNormal2D()); W.In.Aim = { V.Y, V.X }; if (Bd < 900) W.In.Press(EDS::Attack); }
	}
	W.Step(Dt); Check(W);
}
#endif
