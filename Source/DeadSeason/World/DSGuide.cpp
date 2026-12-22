#include "World/DSGuide.h"
#include "World/DSGame.h"
#include "World/DSWorld.h"
using namespace DSData;

FDSGuide::FDSGuide(ADSWorld& World) : W(World) { Show(Walk); }
FVector FDSGuide::Place(double X, double Z) const { return W.Area->Grid.Nearest(ToWorld({ X, Z })); }
int32 FDSGuide::Carried() const { int32 N = 0; if (const FDSSurvivor* M = W.S().Roster.Find(W.S().Player)) N = M->Pack.Total(); return N; }
FString FDSGuide::Title() const
{
	static const TCHAR* N[] = { TEXT("Walk"), TEXT("Look around"), TEXT("The camera"), TEXT("Run"), TEXT("Go to the light"), TEXT("Search"), TEXT("Your pack"), TEXT("Use something"), TEXT("Take the weapon"), TEXT("Close the pack"), TEXT("Swing"), TEXT("Dodge"), TEXT("Listen"), TEXT("A walker"), TEXT("Search the bag"), TEXT("That's the basics") };
	return Step >= 0 && Step < Count ? N[Step] : TEXT("");
}
FString FDSGuide::Text(bool P) const
{
	auto K = [P](EDS A) { return FDSInput::Prompt(A, P); };
	switch (Step)
	{
	case Walk: return P ? TEXT("Use the left stick.") : TEXT("Use W, A, S and D.");
	case Look: return P ? TEXT("Aim with the right stick.") : TEXT("Aim with the mouse.");
	case Zoom: return P ? TEXT("Zoom with D-pad up and down.") : TEXT("Zoom with the mouse wheel.");
	case Run: return FString::Printf(TEXT("Press %s while walking. It uses stamina."), *K(EDS::Sprint));
	case Go: return TEXT("Something is lit up by the field.");
	case Search: return FString::Printf(TEXT("Stand by the bag and press %s. Take what's inside."), *K(EDS::Interact));
	case Pack: return FString::Printf(TEXT("Open it with %s."), *K(EDS::Pack));
	case Use: return FString::Printf(TEXT("Pick the water or food and press %s."), *K(EDS::Accept));
	case Weapons: return FString::Printf(TEXT("Press %s for Weapons, pick the %s and press %s."), *K(EDS::TabNext), *ItemName(Gift).ToLower(), *K(EDS::Accept));
	case ClosePack: return FString::Printf(TEXT("Press %s."), *K(EDS::Back));
	case Swing: return FString::Printf(TEXT("Attack with %s. Try it a few times."), *K(EDS::Attack));
	case Dodge: return FString::Printf(TEXT("Press %s to dodge out of reach."), *K(EDS::Dodge));
	case Listen: return TEXT("Something is moving out on the road.");
	case Walker: return FString::Printf(TEXT("Let it come, then attack with %s. Dodge with %s."), *K(EDS::Attack), *K(EDS::Dodge));
	case Loot: return FString::Printf(TEXT("It dropped something. Press %s next to it."), *K(EDS::Interact));
	case End: return FString::Printf(TEXT("Your next task is always shown here. %s lists them all."), *K(EDS::Journal));
	default: return FString();
	}
}
void FDSGuide::Show(int32 I)
{
	Step = I; T = DoneT = Acc = 0; bDone = bOpened = false; Mark = FVector::ZeroVector; W.Area->Marker(nullptr); Was = W.Player->GetActorLocation(); if (I >= Count) { Leave(); return; }
	const FDSSurvivor* M = W.S().Roster.Find(W.S().Player); auto Owns = [M](const FString& G) { return M && M->Weapons.ContainsByPredicate([&](const FDSStack& X) { return X.Id == G; }); };
	if (I == Go) Mark = Place(7, 15);
	else if (I == Search)
	{
		for (const TCHAR* G : { TEXT("baseball_bat"), TEXT("lead_pipe"), TEXT("kitchen_knife"), TEXT("machete") }) if (M && !Owns(G)) { Gift = G; break; }
		FDSItems Items; Items.Add(TEXT("bottled_water"), 1); Items.Add(TEXT("canned_beans"), 1); Items.Add(TEXT("bandage"), 2); if (!Gift.IsEmpty()) Items.Add(Gift, 1);
		const int32 S = W.Area->AddBag(Place(7.8, 15.6), Items, TEXT("drop_guide_1")); Mark = W.Area->Spots[S].Pos;
	}
	else if (I == Use) Had = Carried();
	else if (I == Weapons && (Gift.IsEmpty() || !M || !Owns(Gift))) { Done(); T = 9; DoneT = 9; }
	else if (I == Listen) { const FVector2D At = ToData(Was); Mark = Place(At.X * 0.6, FMath::Max(At.Y + 15, 32.0)); Dead = W.Spawn(TEXT("walker"), Mark); DeadAt = Mark; W.Say(TEXT("Something's out there. On the road."), true); }
	else if (I == Walker) Mark = DeadAt;
	else if (I == Loot) { FDSItems Items; Items.Add(TEXT("canned_beans"), 1); Items.Add(TEXT("bandage"), 1); Items.Add(TEXT("cloth"), 2); const int32 S = W.Area->AddBag(W.Area->Grid.Nearest(DeadAt), Items, TEXT("drop_guide_2")); Mark = W.Area->Spots[S].Pos; }
	if (!Mark.IsZero()) W.Area->Marker(&Mark);
}
void FDSGuide::Done() { if (bDone) return; bDone = true; DoneT = 0; W.Play(TEXT("ui_accept")); }
void FDSGuide::Leave() { if (bOver) return; bOver = true; if (W.Area) W.Area->Marker(nullptr); W.Game->Opt.bGuide = false; W.Game->SaveOptions(); }
void FDSGuide::Tick(float Dt)
{
	if (bOver || !W.Player || W.Player->bGone) { if (!bOver) Leave(); return; }
	const FDSMenu* M = W.Menus.Top(); const bool bMenu = M != nullptr, bPack = bMenu && M->Name == TEXT("pack"), bLoot = bMenu && M->Name == TEXT("loot"); if (bMenu && !bPack && !bLoot) return;
	T += Dt; if (bDone) { if ((DoneT += Dt) > 1.1 && T > 2.2) Show(Step + 1); return; }
	const FDSInput& In = W.In; const FVector P = W.Player->GetActorLocation(); const FDSSurvivor* Me = W.S().Roster.Find(W.S().Player); const bool bBag = W.Area->Spots.ContainsByPredicate([this](const FDSSpot& S) { return S.Id == (Step == Search ? TEXT("drop_guide_1") : TEXT("drop_guide_2")); });
	if (Step == Listen || Step == Walker) if (ADSPerson* Z = Dead.Get(); Z && !Z->bGone) { DeadAt = Z->GetActorLocation(); W.Area->Marker(&DeadAt); if (Z->Mind <= EDSMind::Investigate) { Z->Mind = EDSMind::Investigate; Z->Goal = W.Area->Grid.Nearest(P); Z->T = 0; } }
	switch (Step)
	{
	case Walk: Acc += FVector::Dist2D(P, Was); Was = P; if (Acc > 800) Done(); break;
	case Look: if (!bMenu) Acc += In.Aim.Size() > 0.5 ? Dt : !In.bPad && In.bMouseMoved ? Dt * 1.5 : 0; if (Acc > 1) Done(); break;
	case Zoom: if (!bMenu) Acc += In.Hit(EDS::ZoomIn) || In.Hit(EDS::ZoomOut); if (Acc >= 2) Done(); break;
	case Run: if (!bMenu && W.Player->Vel.Size() > 5.5) Acc += Dt; if (Acc > 1.5) Done(); break;
	case Go: if (FVector::Dist2D(P, Mark) < 280) Done(); break;
	case Search: bOpened |= bLoot; if (!bMenu && (bOpened || !bBag)) Done(); break;
	case Pack: if (bPack) Done(); break;
	case Use: { const int32 N = Carried(); if (N < Had) Done(); else Had = N; break; }
	case Weapons: if (Me && Me->Weapons.IsValidIndex(Me->Equipped) && Me->Weapons[Me->Equipped].Id == Gift) Done(); break;
	case ClosePack: if (!bMenu) Done(); break;
	case Swing: if (!bMenu) Acc += In.Hit(EDS::Attack); if (Acc >= 3) Done(); break;
	case Dodge: if (!bMenu) Acc += In.Hit(EDS::Dodge); if (Acc >= 2) Done(); break;
	case Listen: if (T > 4.5) Done(); break;
	case Walker:
		if (const ADSPerson* Z = Dead.Get(); !Z || Z->bGone) Done();
		return;                                                     // the walker is the one thing that has to be dealt with
	case Loot: bOpened |= bLoot; if (!bMenu && (bOpened || !bBag)) Done(); break;
	case End: if (T > 7) Done(); break;
	}
	if (!bDone && T > 60) Done();                                   // never stuck
}
