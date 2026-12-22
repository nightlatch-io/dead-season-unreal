#include "World/DSPlay.h"
#include "AI/DSMind.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "GameFramework/WorldSettings.h"
#include "UnrealClient.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSWorld.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/DSLayer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDSPlay, Log, All);
#if UE_BUILD_SHIPPING
TSharedPtr<FDSPlay> FDSPlay::Make() { return nullptr; } void FDSPlay::Tick(ADSWorld&, float) {} void FDSPlay::Next(ADSWorld&) {} void FDSPlay::Say(const FString&) {} void FDSPlay::Check(ADSWorld&) {}
#else
static int32 KeyOf(const FString& N)
{
	static const TCHAR* K[] = { TEXT("interact"), TEXT("dodge"), TEXT("reload"), TEXT("pack"), TEXT("attack"), TEXT("aim"), TEXT("next"), TEXT("prev"), TEXT("sprint"), TEXT("sprinthold"), TEXT("torch"), TEXT("quick"), TEXT("pause"), TEXT("journal"), TEXT("zoomin"), TEXT("zoomout"), TEXT("up"), TEXT("down"), TEXT("left"), TEXT("right"), TEXT("accept"), TEXT("back"), TEXT("tabnext"), TEXT("tabprev"), TEXT("alt"), TEXT("click"), TEXT("order") };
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
	if (const UDSPage* P = M && W.Layer ? W.Layer->Top() : nullptr; P && P->Lost == 4) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("UNREAL FOCUS LOST in %s on %s"), *M->Name, M->On() ? *M->On()->Text : TEXT("nothing")); }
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
	else if (C == TEXT("pick"))      // walk down a menu with the D-pad until this row is selected
	{
		static int32 Tries = 0; const FDSMenu* M = W.Menus.Top(); const FString Got = M && M->Rows.IsValidIndex(M->Index) ? M->Rows[M->Index].Text : FString(); if (Got.Contains(Rest)) { Tries = 0; Say(TEXT("ok   ") + Ln); } else if (!M || ++Tries > 80) { Tries = 0; ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: no row %s"), At, *Rest); } else { --At; const TCHAR* Way = TEXT("down"); const int32 Pn = M->Rows.IsValidIndex(M->Index) ? M->Rows[M->Index].Pane : 0, Cols = M->Panes.IsValidIndex(Pn) ? M->Panes[Pn].Columns : 1; if (Cols > 1) { int32 A0 = 0, B0 = -1, K0 = 0; for (int32 I = 0; I < M->Rows.Num(); ++I) { if (M->Rows[I].Pane != Pn || M->Rows[I].bHead) continue; if (I == M->Index) A0 = K0; if (B0 < 0 && M->Rows[I].Text.Contains(Rest)) B0 = K0; ++K0; } if (B0 >= 0) Way = B0 / Cols != A0 / Cols ? (B0 > A0 ? TEXT("down") : TEXT("up")) : B0 > A0 ? TEXT("right") : TEXT("left"); } Keys.Add(KeyOf(Way)); Left = 0.06; Lines.Insert(TEXT("wait 0.08"), At); }
	}
	else if (C == TEXT("slow")) W.GetWorldSettings()->SetTimeDilation(float(N(1))); else if (C == TEXT("close")) W.Menus.CloseAll(); else if (C == TEXT("zoom")) W.Dist = N(1);
	else if (C == TEXT("tree")) { double Best = 1e18; FVector At0 = FVector::ZeroVector; for (const FDSTree& T : W.Area->Trees) if (const double D = FVector::DistSquared2D(T.Pos, W.Player->GetActorLocation()); T.Fall < 0 && D < Best) { Best = D; At0 = T.Pos; } const FVector P = W.Area->Grid.Nearest(At0 + FVector(0, 120, 0)); W.Player->SetActorLocation(P); const FVector2D F = DSData::ToData(At0) - DSData::ToData(P); Lines.Insert({ FString::Printf(TEXT("chopat %.2f %.2f"), F.X, F.Y) }, At); }
	else if (C == TEXT("chopat")) { Aim = FVector2D(N(1), N(2)).GetSafeNormal(); Keys = { KeyOf(TEXT("aim")), KeyOf(TEXT("attack")) }; Left = 9; }
	else if (C == TEXT("spot")) { const FDSSpot* P = W.Area->Spots.FindByPredicate([&](const FDSSpot& X) { return X.Type == A[1] || X.Id == A[1]; }); if (P) W.Player->SetActorLocation(W.Area->Grid.Nearest(P->Pos)); else { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("no spot %s"), *A[1]); } }
	else if (C == TEXT("near")) { for (int32 I = 0; I < int32(N(2)); ++I) if (!W.Spawn(A[1], W.Player->GetActorLocation() + FVector(FMath::Cos(I * 1.3), FMath::Sin(I * 1.3), 0) * N(3) * 100)) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: can't spawn %s"), At, *A[1]); break; } }
	else if (C == TEXT("weapon")) { FDSSurvivor* M = S.Roster.Find(S.Player); int32 K = M->Weapons.IndexOfByPredicate([&](const FDSStack& X) { return X.Id == A[1]; }); if (K < 0) { FDSStack G; G.Id = A[1]; if (M->Weapons.Num() < 3) K = M->Weapons.Add(G); else M->Weapons[K = 2] = G; } M->Equipped = K; M->bGearSet = true; W.Rearm(); } else if (C == TEXT("give")) S.Roster.Find(S.Player)->Pack.Add(S.Fresh(A[1], int32(N(2)))); else if (C == TEXT("store")) S.Add(A[1], int32(N(2)));
	else if (C == TEXT("level")) { FDSBuilding& B = S.Buildings.FindOrAdd(A[1]); B.Level = B.Target = int32(N(2)); S.RestoreWall(); W.LoadArea(TEXT("homestead")); } else if (C == TEXT("raid")) { W.bRaid = false; S.bRaidFought = false; W.StartRaid(); } else if (C == TEXT("god")) W.bGod = true; else if (C == TEXT("mortal")) W.bGod = false; else if (C == TEXT("save")) { if (!W.Game->Save(A[1])) ++Bad; } else if (C == TEXT("hurt")) W.HurtPerson(W.Player, N(1), W.Player->GetActorLocation() + FVector(100, 0, 0));
	else if (C == TEXT("shot")) { FScreenshotRequest::RequestScreenshot(Out / A[1] + TEXT(".png"), true, false); Left = 0.25 * W.GetWorldSettings()->GetEffectiveTimeDilation(); } else if (C == TEXT("perf0")) { Frames = Time = Worst = 0; }
	else if (C == TEXT("perf")) Say(FString::Printf(TEXT("PERF %s %.1f fps avg, worst frame %.0f ms"), *Rest, Frames / FMath::Max(0.001, Time), Worst * 1000));
	else if (C == TEXT("guide")) W.StartGuide(); else if (C == TEXT("host")) { if (!W.Net->Host()) ++Bad; } else if (C == TEXT("join")) W.Net->Join(A[1]);
	else if (C == TEXT("until"))       // until <seconds> players|players_is|area|count|wood_below|builds|alive|kills|looted <value>: waits for something the other player does
	{
		static int32 Line = -1; static double End = 0; if (Line != At) { Line = At; End = FPlatformTime::Seconds() + N(1); } const FString& K = A[2]; int32 V = 0; bool b = false;
		if (K == TEXT("players")) { V = W.Net->Players(); b = V == int32(N(3)); } else if (K == TEXT("area")) b = W.Area && W.Area->Id == A[3]; else if (K == TEXT("stash")) { V = S.Count(A[3]); b = V >= int32(N(4)); } else if (K == TEXT("building")) { V = S.Buildings.FindRef(A[3]).Target; b = V >= int32(N(4)); } else if (K == TEXT("dead")) { V = W.Alive(); b = V >= int32(N(3)); } else if (K == TEXT("nodead")) { V = W.Alive(); b = V == 0; } else if (K == TEXT("kills")) { V = S.Kills; b = V >= int32(N(3)); } else if (K == TEXT("bodies")) { for (auto& P : W.People) V += P->Kind != EDSKind::Dead && !P->bGone; b = V >= int32(N(3)); } else if (K == TEXT("day")) { V = S.Day; b = V >= int32(N(3)); } else if (K == TEXT("title")) b = W.bTitle; else if (K == TEXT("pack")) { V = S.Roster.Find(S.Player) ? S.Roster.Find(S.Player)->Pack.Count(A[3]) : 0; b = V >= int32(N(4)); } else if (K == TEXT("level")) { V = S.Level(A[3]); b = V >= int32(N(4)); } else if (K == TEXT("nests")) { V = S.Area(W.Area->Id).Nests.Num(); b = V >= int32(N(3)); } else if (K == TEXT("rescued")) { V = S.Area(W.Area->Id).Rescued.Num(); b = V >= int32(N(3)); } else if (K == TEXT("bags")) { for (const FDSSpot& X : W.Area->Spots) V += X.Id.StartsWith(TEXT("drop_")); b = V >= int32(N(3)); } else if (K == TEXT("looted")) { V = S.Area(W.Area->Id).Looted.Num(); b = V >= int32(N(3)); } else if (K == TEXT("deaths")) { V = S.Deaths; b = V >= int32(N(3)); } else if (K == TEXT("hurt")) { const FDSSurvivor* Q = S.Roster.Find(S.Player); V = Q ? int32(Q->Hp) : 0; b = V < int32(N(3)); } else if (K == TEXT("raid")) b = W.bRaid; else if (K == TEXT("menu")) b = W.Menus.Top() && W.Menus.Top()->Name == A[3]; else if (K == TEXT("felled")) { V = S.Area(W.Area->Id).Felled.Num(); b = V >= int32(N(3)); }
		if (b) Say(FString::Printf(TEXT("ok   %s"), *Rest)); else if (FPlatformTime::Seconds() > End) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: gave up on '%s' at %d  %s"), At, *Rest, V, *W.Net->Trouble); } else { --At; Line = At + 1; Left = 0.05; }
	}
	else if (C == TEXT("spawn")) { if (!W.Player || !W.Spawn(A[1], W.Player->GetActorLocation() + FVector(N(2) * 100, N(3) * 100, 0))) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: can't spawn %s"), At, *A[1]); } }
	else if (C == TEXT("unplug")) bUnplug = true;
	else if (C == TEXT("step")) { const int32 Is = W.Guide ? W.Guide->Step : -1; if (Is != int32(N(1))) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: tutorial step %d, wanted %s"), At, Is, *A[1]); } else Say(TEXT("ok   step ") + A[1]); }
	else if (C == TEXT("dead")) { for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead && !Z->bGone) { const FVector2D Q = DSData::ToData(Z->GetActorLocation()), G = DSData::ToData(Z->Goal); Say(FString::Printf(TEXT("dead %.1f,%.1f %s goal %.1f,%.1f hp %.0f T %.1f"), Q.X, Q.Y, *StaticEnum<EDSDo>()->GetNameStringByValue(int64(Z->Doing)), G.X, G.Y, Z->Hp, Z->T)); } }
	else if (C == TEXT("folk")) { for (auto& F : W.People) if (F->Kind == EDSKind::Friend) { const FVector2D Q = DSData::ToData(F->GetActorLocation()); Say(FString::Printf(TEXT("%s %s job %s %s at %.1f,%.1f up %.0f post %s phase %d load %s holds %s"), *Rest, *F->Id, *S.Roster[F->Id].Job, *StaticEnum<EDSDo>()->GetNameStringByValue(int64(F->Doing)), Q.X, Q.Y, F->GetActorLocation().Z, F->bPost ? *F->PostKey : TEXT("-"), F->Phase, *F->Load, *F->Weapon)); } }
	else if (C == TEXT("row")) { TArray<FString> Names; A[1].ParseIntoArray(Names, TEXT(",")); for (int32 Nth = 0; Nth < Names.Num(); ++Nth) W.Area->Plant(TEXT("Props/") + Names[Nth], W.Player->GetActorLocation() * FVector(1, 1, 0) + FRotator(0, -45, 0).RotateVector(FVector(0, (Nth - (Names.Num() - 1) / 2.0) * 170, 0)), 0, 1); }          // row a,b,c: models side by side across the picture
	else if (C == TEXT("stand")) { if (ADSPerson* F = W.BodyOf(A[1])) W.Player->SetActorLocation(W.Area->Grid.Nearest(F->GetActorLocation() * FVector(1, 1, 0) + FVector(-90, 0, 0))); else ++Bad; }          // stand <who>: beside them
	else if (C == TEXT("turn_dead")) { for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead) { const FVector V = Z->GetActorLocation() - W.Player->GetActorLocation(); Z->SetActorRotation(FRotator(0, V.Rotation().Yaw + (A[1] == TEXT("away") ? 0 : 180), 0)); } } else if (C == TEXT("clear_dead")) { for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead) Z->bLeft = true; } else if (C == TEXT("hp")) Say(FString::Printf(TEXT("%s hp %.0f"), *Rest, S.Roster[S.Player].Hp));
	else if (C == TEXT("join_us")) { S.Rescue(A[1], TEXT("")); } else if (C == TEXT("job")) { if (!S.SetJob(A[1], A[2])) { ++Bad; UE_LOG(LogDSPlay, Error, TEXT("FAIL line %d: %s can't do %s: %s"), At, *A[1], *A[2], *S.WhyNot(A[1], A[2])); } }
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
		else if (A[1] == TEXT("at")) { const FVector2D L = W.Player ? DSData::ToData(W.Player->GetActorLocation()) : FVector2D::ZeroVector; Got = FString::Printf(TEXT("%.1f %.1f"), L.X, L.Y); b = FVector2D::Distance(L, { N(2), N(3) }) < 1.5; }          // expect at <x> <z>
		else if (A[1] == TEXT("doing")) { const ADSPerson* F = W.BodyOf(A[2]); Got = F ? StaticEnum<EDSDo>()->GetNameStringByValue(int64(F->Doing)) : TEXT("not here"); b = Got == A[3]; }          // expect doing <who> <what>
		else if (A[1] == TEXT("nearest")) { const ADSPerson* Z = nullptr; double Zd = 1e9; for (auto& Q : W.People) if (Q->Kind == EDSKind::Dead && !Q->bGone) if (const double D = FVector::Dist2D(Q->GetActorLocation(), W.Player->GetActorLocation()); D < Zd) { Zd = D; Z = Q; } Got = Z ? StaticEnum<EDSDo>()->GetNameStringByValue(int64(Z->Doing)) : TEXT("none"); b = Rest.Contains(Got); }          // expect nearest <what> [or <what>]: the closest infected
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
		if (!(M && (K == EDS::Accept || K == EDS::Interact) && M->Rows.IsValidIndex(M->Index) && M->Rows[M->Index].Text == TEXT("Quit"))) Keys.Add(int32(K)); if (K == EDS::Accept) Move = FVector2D::ZeroVector; else Move = { R.FRandRange(-1, 1), R.FRandRange(-1, 1) };
	}
	// menus get real controller events through Slate, exactly as a pad would send them
	static const TMap<EDS, FKey> Pad = { { EDS::Accept, EKeys::Gamepad_FaceButton_Bottom }, { EDS::Interact, EKeys::Gamepad_FaceButton_Bottom }, { EDS::Back, EKeys::Gamepad_FaceButton_Right }, { EDS::Alt, EKeys::Gamepad_FaceButton_Left }, { EDS::Pack, EKeys::Gamepad_FaceButton_Top }, { EDS::Up, EKeys::Gamepad_DPad_Up }, { EDS::Down, EKeys::Gamepad_DPad_Down }, { EDS::Left, EKeys::Gamepad_DPad_Left }, { EDS::Right, EKeys::Gamepad_DPad_Right }, { EDS::TabNext, EKeys::Gamepad_RightShoulder }, { EDS::TabPrev, EKeys::Gamepad_LeftShoulder }, { EDS::Pause, EKeys::Gamepad_Special_Right }, { EDS::Journal, EKeys::Gamepad_Special_Left }, { EDS::Attack, EKeys::Gamepad_RightTrigger }, { EDS::Aim, EKeys::Gamepad_LeftTrigger }, { EDS::Order, EKeys::Gamepad_RightThumbstick } };
	auto Send = [](const FKey& K, bool bDown) { const FKeyEvent E(K, FModifierKeysState(), 0, false, 0, 0); if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(E); else FSlateApplication::Get().ProcessKeyUpEvent(E); };
	for (auto It = Sent.CreateIterator(); It; ++It) if (!Keys.Contains(*It)) { Send(Pad[EDS(*It)], false); It.RemoveCurrent(); } for (auto It = Game.CreateIterator(); It; ++It) if (!Keys.Contains(*It)) It.RemoveCurrent();
	const bool bMenu = W.Menus.Any(); for (int32 K : Keys) if (bMenu && !Sent.Contains(K) && !Game.Contains(K) && Pad.Contains(EDS(K))) { Sent.Add(K); Send(Pad[EDS(K)], true); }
	W.In.Begin(); if (!bMenu) for (int32 K : Keys) if (!Sent.Contains(K)) { Game.Add(K); W.In.Press(EDS(K)); } W.In.Move = Move; W.In.Aim = Aim; W.In.bPadLost = bUnplug; bUnplug = false;
	if (bFight && W.Player && !W.Player->bGone && !W.Menus.Any())      // aim at the nearest one and swing
	{
		ADSPerson* B = nullptr; double Bd = 1e9; for (auto& Z : W.People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const double D = FVector::Dist2D(Z->GetActorLocation(), W.Player->GetActorLocation()); D < Bd) { Bd = D; B = Z; }
		if (B) { const FVector V = FRotator(0, 45, 0).RotateVector((B->GetActorLocation() - W.Player->GetActorLocation()).GetSafeNormal2D()); W.In.Aim = { V.Y, V.X }; if (Bd < 900) W.In.Press(EDS::Attack); }
	}
	W.Step(Dt); Check(W);
}
#endif
