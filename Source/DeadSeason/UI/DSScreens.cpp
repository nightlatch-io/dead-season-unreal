// What is on each screen. Every one is a list of rows, so all of them work the same way with a controller, keys or a mouse.
#include "HAL/PlatformMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSUpdate.h"
#include "World/DSWorld.h"
using namespace DSData;

static FDSRow Row(const FString& T, TFunction<void()> Do, const FString& Right = FString(), const FString& Help = FString(), bool bOn = true) { FDSRow R; R.Text = T; R.Do = MoveTemp(Do); R.Right = Right; R.Help = Help; R.bOn = bOn; return R; }
static FDSRow Info(const FString& T, const FString& Right = FString(), const FString& Help = FString()) { return Row(T, [] {}, Right, Help); }
static FString CostText(const FDSState& S, const FDSItems& C) { TArray<FString> P; for (const auto& I : C) P.Add(FString::Printf(TEXT("%s %d/%d"), *ItemName(I.Key), S.Count(I.Key), I.Value)); return FString::Join(P, TEXT(", ")); }
static FString About(const FString& Id) { const FJson D = Item(Id); FString T = Str(D, TEXT("desc")); return T.Len() > 95 ? T.Left(92) + TEXT("...") : T; }

void ADSWorld::OpenNote(const FString& T, const FString& B) { FDSMenu M; M.Name = TEXT("note"); M.Title = T; M.Body = B; Say(B, true); M.Rows = { Row(TEXT("Continue"), [this] { Menus.Close(); }) }; Menus.Open(M); }
void ADSWorld::OpenTitle()
{
	FDSMenu M; M.Name = TEXT("title"); M.bCanBack = false;
	M.Fill = [this](FDSMenu& X)
	{
		const auto L = Game->Saves(); const FDSSave* Best = nullptr; for (const auto& V : L) if (V.bGood && !Best) Best = &V;
		if (Best) { const FString Slot = Best->Slot; X.Rows.Add(Row(TEXT("Continue"), [this, Slot] { LoadGame(Slot); }, FString(), Best->Text)); }
		if (FDSUpdate::Get().Ready()) X.Rows.Add(Row(TEXT("Restart to update"), [] { FDSUpdate::Get().Restart(); }));
		X.Rows.Add(Row(TEXT("New game"), [this] { OpenNewGame(); })); X.Rows.Add(Row(TEXT("Load game"), [this] { OpenSlots(false); }, FString(), Best ? TEXT("") : TEXT("No saved games yet."), Best != nullptr)); X.Rows.Add(Row(TEXT("Join a friend"), [this] { OpenJoin(); }, FString(), TEXT("Play in someone else's homestead."))); X.Rows.Add(Row(TEXT("Options"), [this] { OpenOptions(); })); X.Rows.Add(Row(TEXT("Mods"), [this] { OpenMods(); }, DSData::Mods().Loaded.Num() ? FString::FromInt(DSData::Mods().Loaded.Num()) : FString())); X.Rows.Add(Row(TEXT("Credits"), [this] { OpenCredits(); }));
		X.Rows.Add(Row(TEXT("Quit"), [this] { UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false); }));
	}; Menus.Open(M);
}
void ADSWorld::OpenJoin()
{
	FDSMenu M; M.Name = TEXT("join"); M.Title = TEXT("Join a friend"); Net->Trouble.Empty(); Net->Look(true); M.OnBack = [this] { Net->Look(false); if (Net->Joining()) Net->Leave(); };
	M.Fill = [this](FDSMenu& X)
	{
		X.Body = !Net->Trouble.IsEmpty() ? Net->Trouble : Net->Lan.Num() ? FString() : FString(TEXT("Looking for games on your network. Your friend picks \"Open to friends\" in their pause menu."));
		for (const FDSLan& L : Net->Lan) { const FString A = L.Address; X.Rows.Add(Row(L.Text, [this, A] { Net->Join(A); }, FString::Printf(TEXT("%d of %d"), L.Players, FDSNet::MaxPlayers), L.bSame ? A : FString(TEXT("They have a different version of the game.")), L.bSame && L.Players < FDSNet::MaxPlayers)); }
		X.Rows.Add(Row(TEXT("Enter an address"), [this] { OpenAddress(); }, FString(), TEXT("For a friend who isn't on your network."))); X.Rows.Add(Row(TEXT("Back"), [this] { Menus.Close(); }));
	}; Menus.Open(M);
}
void ADSWorld::OpenAddress()
{
	static int32 N[4] = { 192, 168, 1, 1 }; static bool bRead = false; if (!bRead) { bRead = true; TArray<FString> P; Game->Opt.LastHost.ParseIntoArray(P, TEXT(".")); if (P.Num() == 4) for (int32 I = 0; I < 4; ++I) N[I] = FMath::Clamp(FCString::Atoi(*P[I]), 0, 255); }
	FDSMenu M; M.Name = TEXT("address"); M.Title = TEXT("Your friend's address"); M.AltText = TEXT("Add 10");
	M.OnAlt = [this] { if (FDSMenu* X = Menus.Top(); X && X->Index < 4) N[X->Index] = (N[X->Index] + 10) % 256; };
	M.Fill = [this](FDSMenu& X)
	{
		X.Body = Net->Trouble.IsEmpty() ? FString::Printf(TEXT("%d.%d.%d.%d"), N[0], N[1], N[2], N[3]) : Net->Trouble; static const TCHAR* L[] = { TEXT("First number"), TEXT("Second number"), TEXT("Third number"), TEXT("Last number") };
		for (int32 I = 0; I < 4; ++I) { FDSRow R; R.Text = L[I]; R.Right = FString::FromInt(N[I]); R.Help = TEXT("Left and right change it."); R.Slide = [this, I](int32 D) { Net->Trouble.Empty(); N[I] = (N[I] + D + 256) % 256; }; X.Rows.Add(R); }
		X.Rows.Add(Row(TEXT("Join"), [this] { const FString A = FString::Printf(TEXT("%d.%d.%d.%d"), N[0], N[1], N[2], N[3]); Game->Opt.LastHost = A; Game->SaveOptions(); Net->Join(A); })); X.Rows.Add(Row(TEXT("Back"), [this] { Menus.Close(); }));
	}; Menus.Open(M);
}
void ADSWorld::OpenMods()
{
	FDSMenu M; M.Name = TEXT("mods"); M.Title = TEXT("Mods");
	M.Fill = [this](FDSMenu& X)
	{
		const DSData::FMods& Md = DSData::Mods(); X.Body = Md.Loaded.Num() ? TEXT("Loaded: ") + FString::Join(Md.Loaded, TEXT(", ")) : TEXT("No mods loaded.");
		if (Md.Problems.Num()) { X.Body += FString::Printf(TEXT("\n\n%d problems:"), Md.Problems.Num()); for (int32 I = 0; I < FMath::Min(6, Md.Problems.Num()); ++I) X.Body += TEXT("\n") + Md.Problems[I].Left(140); }
		X.Rows.Add(Row(TEXT("Load again"), [this] { DSData::Reload(); Toast(FString::Printf(TEXT("Mods loaded: %d."), DSData::Mods().Loaded.Num())); }, FString(), TEXT("Reads the mod folders again.")));
		X.Rows.Add(Row(TEXT("Open the mods folder"), [this] { const FString F = DSData::ModFolders().Last(); IFileManager::Get().MakeDirectory(*F, true); if (!FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))) FPlatformProcess::ExploreFolder(*F); }, FString(), TEXT("Each folder inside is one mod.")));
		X.Rows.Add(Row(TEXT("Done"), [this] { Menus.Close(); }));
	}; Menus.Open(M);
}
void ADSWorld::OpenCredits() { OpenNote(TEXT("Credits"), TEXT("Dead Season, by Robert Forget.\n\nModels and textures: Poly Haven (CC0).\nPeople and clothes: MakeHuman community (CC0).\nSounds and music: made for this game.\nNarration: a generated voice, Kokoro-82M (Apache 2.0).\nLettering: IM Fell DW Pica SC by Igino Marini, Alegreya Sans by Juan Pablo del Peral (SIL Open Font License).\nAnimations and engine: Epic Games. Dead Season uses Unreal Engine. Unreal is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.")); }
void ADSWorld::OpenNewGame()
{
	FDSMenu M; M.Name = TEXT("new"); M.Title = TEXT("Who will you be?");
	M.Fill = [this](FDSMenu& X) { for (const FJson& P : List(TEXT("survivors"))) if (Flag(P, TEXT("starting"))) { const FString Id = Str(P, TEXT("id")); const FJson T = Obj(P, TEXT("trait")); X.Rows.Add(Row(Str(P, TEXT("name")), [this, Id] { NewGame(Id); }, Str(T, TEXT("name")), Str(T, TEXT("desc")))); } }; Menus.Open(M);
}
void ADSWorld::OpenPause()
{
	FDSMenu M; M.Name = TEXT("pause"); M.Title = TEXT("Paused"); M.Rows = { Row(TEXT("Resume"), [this] { Menus.Close(); }), Row(TEXT("Save game"), [this] { OpenSlots(true); }), Row(TEXT("Load game"), [this] { OpenSlots(false); }), Row(TEXT("Tasks"), [this] { OpenJournal(); }), Row(TEXT("Options"), [this] { OpenOptions(); }), Row(TEXT("Quit to title"), [this] { if (!Game->Save(TEXT("auto"))) { Toast(TEXT("Couldn't save. Check the disk space."), TEXT("danger")); return; } Title(); }, FString(), TEXT("Your game is saved first.")) }; if (Guide) M.Rows.Insert(Row(TEXT("Skip tutorial"), [this] { if (Guide) Guide->Leave(); Menus.Close(); }), 1);
	if (Net->Guest()) { M.Title = TEXT("Playing with friends"); M.Rows = { M.Rows[0], Row(TEXT("Tasks"), [this] { OpenJournal(); }), Row(TEXT("Options"), [this] { OpenOptions(); }), Row(TEXT("Leave this game"), [this] { Title(); }, FString(), TEXT("The host keeps the homestead and your supplies.")) }; }
	else { if (Net->Hosting()) M.Title = TEXT("Playing with friends"); M.Rows.Insert(Net->Hosting() ? Row(TEXT("Friends"), [] {}, FString::Printf(TEXT("%d of %d here"), Net->Players(), FDSNet::MaxPlayers), TEXT("They join at ") + FDSNet::LocalAddresses()) : Row(TEXT("Open to friends"), [this] { if (Guide) Guide->Leave(); Menus.Close(); Toast(Net->Host() ? TEXT("Friends can join at ") + FDSNet::LocalAddresses() : Net->Trouble); }, FString(), TEXT("Up to three friends can join from their own computers.")), M.Rows.Num() - 1); }
	Menus.Open(M);
}
void ADSWorld::OpenSlots(bool bSave)
{
	FDSMenu M; M.Name = bSave ? TEXT("save") : TEXT("load"); M.Title = bSave ? TEXT("Save game") : TEXT("Load game");
	M.Fill = [this, bSave](FDSMenu& X) { for (const FDSSave& V : Game->Saves()) { if (bSave && V.Slot == TEXT("auto")) continue; const FString Slot = V.Slot; X.Rows.Add(Row(V.Text, [this, Slot, bSave] { if (!bSave) { LoadGame(Slot); return; } Toast(Game->Save(Slot) ? TEXT("Game saved.") : TEXT("Couldn't save. Check the disk space."), TEXT("info")); }, FString(), bSave && V.bGood ? TEXT("Saving here replaces this game.") : FString(), bSave || V.bGood)); } }; Menus.Open(M);
}
void ADSWorld::OpenOptions()
{
	FDSMenu M; M.Name = TEXT("options"); M.Title = TEXT("Options"); M.OnBack = [this] { Game->SaveOptions(); Game->ApplyOptions(); };
	M.Fill = [this](FDSMenu& X)
	{
		auto Num2 = [&](const TCHAR* N, int32& V, int32 A, int32 B, int32 St, const FString& Show) { FDSRow R; R.Text = N; R.Right = Show; int32* P = &V; R.Slide = [P, A, B, St](int32 D) { *P = FMath::Clamp(*P + D * St, A, B); }; X.Rows.Add(R); };
		auto Yes = [&](const TCHAR* N, bool& V, const TCHAR* Help = TEXT("")) { FDSRow R; R.Text = N; R.Right = V ? TEXT("On") : TEXT("Off"); R.Help = Help; bool* P = &V; R.Slide = [P](int32) { *P = !*P; }; X.Rows.Add(R); };
		FDSOptions& O = Game->Opt; const TCHAR* Q[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Best") }; Num2(TEXT("Sound"), O.Volume, 0, 100, 10, FString::Printf(TEXT("%d%%"), O.Volume)); Num2(TEXT("Music"), O.Music, 0, 100, 10, FString::Printf(TEXT("%d%%"), O.Music)); Num2(TEXT("Graphics"), O.Quality, 0, 3, 1, Q[O.Quality]); Num2(TEXT("Frame rate limit"), O.MaxFps, 30, 240, 30, FString::FromInt(O.MaxFps)); Yes(TEXT("Full screen"), O.bFullscreen); Yes(TEXT("Camera shake"), O.bShake); Yes(TEXT("Aim assist"), O.bAssist, TEXT("With a controller, aim leans toward the nearest infected.")); Yes(TEXT("Rumble"), O.bRumble); Yes(TEXT("Narration"), O.bVoice, TEXT("Reads notes, places and warnings aloud.")); Yes(TEXT("Updates"), O.bUpdate, TEXT("Gets new versions from GitHub by itself. They start after a restart.")); Yes(TEXT("Tutorial"), O.bGuide, TEXT("Shows the basics when you start a new game."));
		X.Rows.Add(Row(TEXT("Done"), [this] { Menus.Close(); }));
	}; Menus.Open(M);
}
void ADSWorld::OpenJournal()
{
	FDSMenu M; M.Name = TEXT("journal"); M.Title = TEXT("Tasks"); M.bWide = true; M.Tabs = { TEXT("To do"), TEXT("Done") };
	M.Fill = [this](FDSMenu& X)
	{
		X.Body.Empty(); for (const auto& Q : S().Quests) if (Q.Value.bDone == (X.Tab == 1)) { const FJson D = Entry(TEXT("quests"), Q.Key); const auto Ob = Objs(D, TEXT("objectives")); const FString T = Str(D, TEXT("title")), Desc = Str(D, TEXT("desc")); FDSRow R = Row(T, [this, T, Desc] { OpenNote(T, Desc); }, X.Tab ? TEXT("Done") : TEXT("")); if (!X.Tab) for (int32 I = 0; I < Ob.Num(); ++I) { const int32 N = int32(Num(Ob[I], TEXT("count"), 1)), Pg = Q.Value.Progress.IsValidIndex(I) ? Q.Value.Progress[I] : 0; if (Pg < N) { R.Help = Str(Ob[I], TEXT("text")); R.Right = N > 1 ? FString::Printf(TEXT("%d/%d"), Pg, N) : FString(); break; } } X.Rows.Add(R); }
		if (!X.Rows.Num()) X.Body = X.Tab ? TEXT("Nothing finished yet.") : TEXT("Nothing left to do.");
	}; Menus.Open(M);
}
static FString Detail(const FDSStack& I, int32 Day) { const FJson W = Weapon(I.Id); TArray<FString> P; if (Has(W, TEXT("ammo"))) P.Add(FString::Printf(TEXT("%d loaded"), I.Rounds)); if (Num(W, TEXT("durability"), -1) > 0) P.Add(FString::Printf(TEXT("%d%% good"), FMath::CeilToInt32(I.Condition() * 100))); if (I.Expires) P.Add(I.Expires - Day <= 1 ? FString(TEXT("rots tomorrow")) : FString::Printf(TEXT("%d days left"), I.Expires - Day)); if (I.Count > 1 || !P.Num()) P.Insert(FString::FromInt(I.Count), 0); return FString::Join(P, TEXT(", ")); }
static FString Load(const FDSState& S, const FString& Sid) { return FString::Printf(TEXT("Carrying %s of %s"), *FDSState::WeightText(S.PackWeight(Sid)), *FDSState::WeightText(S.Capacity(Sid))); }
void ADSWorld::OpenPack()
{
	FDSMenu M; M.Name = TEXT("pack"); M.bWide = true; M.Tabs = { TEXT("Pack"), TEXT("Weapons"), TEXT("You") }; M.AltText = TEXT("Put on quick button");
	M.OnAlt = [this] { FDSMenu* X = Menus.Top(); FDSSurvivor* P = Me(); if (!P) return; if (X->Tab == 1) { if (S().Unequip(Player->Id, X->Index)) Rearm(); return; } if (X->Tab || !P->Pack.All.IsValidIndex(X->Index)) return; const FString Id = P->Pack.All[X->Index].Id; if (!FDSState::Usable(Id)) { Toast(TEXT("Only food, drink and medicine go there.")); return; } P->Quick = P->Quick == Id ? FString() : Id; };
	M.Fill = [this](FDSMenu& X)
	{
		FDSSurvivor* P = Me(); if (!P) return; const FString Sid = Player->Id; X.Title = FDSState::FullName(Sid); X.Body.Empty(); P->Pack.Sort();
		if (X.Tab == 0)
		{
			X.Body = Load(S(), Sid); if (!P->Pack.Num()) X.Body += TEXT("\nYour pack is empty.");
			for (int32 I = 0; I < P->Pack.Num(); ++I) { const FDSStack& It = P->Pack.All[I]; const FString Fx = FDSState::Effects(It.Id); X.Rows.Add(Row(ItemName(It.Id) + (P->Quick == It.Id ? TEXT("  (quick)") : TEXT("")), [this, I, Sid] { FDSSurvivor* Q = Me(); if (!Q || !Q->Pack.All.IsValidIndex(I)) return; const FDSStack St = Q->Pack.All[I]; if (St.Weapon() ? S().Equip(Sid, I) : S().UseItem(Sid, St.Id)) { Play(TEXT("use")); if (St.Weapon()) Rearm(); } }, Detail(It, S().Day), Fx.IsEmpty() ? About(It.Id) : Fx)); }
		}
		else if (X.Tab == 1) for (int32 I = 0; I < P->Weapons.Num(); ++I) { const FDSStack& It = P->Weapons[I]; X.Rows.Add(Row(ItemName(It.Id) + (P->Equipped == I ? TEXT("  (in hand)") : TEXT("")), [this, I] { FDSSurvivor* Q = Me(); Q->Equipped = I; Q->bGearSet = true; Rearm(); }, Detail(It, S().Day), FString::Printf(TEXT("Damage %d. "), int32(Num(Weapon(It.Id), TEXT("damage")))) + Str(Weapon(It.Id), TEXT("desc")))); }
		else { auto St = [&](const TCHAR* N, double V) { X.Rows.Add(Info(N, FString::Printf(TEXT("%d"), FMath::RoundToInt32(V)))); }; const auto A = S().Ails(Sid); X.Body = FString::Join(A, TEXT(", ")); St(TEXT("Health"), P->Hp); St(TEXT("Food"), P->Hunger); St(TEXT("Water"), P->Thirst); St(TEXT("Rest"), 100 - P->Fatigue); St(TEXT("Warmth"), P->Warmth); St(TEXT("Morale"), P->Morale); }
	}; Menus.Open(M);
}
void ADSWorld::OpenLoot(int32 I)
{
	if (!Area->Spots.IsValidIndex(I)) return; const FString Id = Area->Spots[I].Id; LootId = Id; FDSMenu M; M.Name = TEXT("loot"); M.Title = TEXT("Found"); M.AltText = TEXT("Take all");
	auto Find = [this, Id] { return Area->Spots.FindByPredicate([&](const FDSSpot& P) { return P.Id == Id; }); };
	auto Take = [this, Find](int32 K) { FDSSpot* P = Find(); if (!P || !Player || !P->Items.All.IsValidIndex(K)) return false; FDSStack St = P->Items.All[K]; const int32 Got = S().Give(Player->Id, P->Items, K, St.Count); if (!Got) { Toast(TEXT("That won't fit in your pack."), TEXT("warn")); return false; } if (Net->Guest()) { St.Count = Got; FDSStore One; One.Add(St); Net->Ask(TEXT("took"), P->Id, 0, &One); } Play(TEXT("pickup")); Rearm(); return true; };
	auto All = [this, Find, Take] { FDSSpot* P = Find(); if (!P) return; for (int32 K = P->Items.Num() - 1; K >= 0; --K) Take(K); if (!P->Items.Num()) Menus.Close(); };
	M.Fill = [this, Find, Take, All](FDSMenu& X) { FDSSpot* P = Find(); if (!P) return; X.Body = Load(S(), Player->Id); if (P->Items.Num()) X.Rows.Add(Row(TEXT("Take everything"), All)); for (int32 K = 0; K < P->Items.Num(); ++K) { const FDSStack& It = P->Items.All[K]; const FString Fx = FDSState::Effects(It.Id); X.Rows.Add(Row(ItemName(It.Id), [this, Take, Find, K] { Take(K); FDSSpot* Q = Find(); if (Q && !Q->Items.Num()) Menus.Close(); }, Detail(It, S().Day), Fx.IsEmpty() ? About(It.Id) : Fx)); } };
	M.OnAlt = All; M.OnBack = [this, Find] { LootId.Empty(); FDSSpot* P = Find(); if (!P) return; const FDSStore Rest = P->Items; if (Net->Guest()) { Net->Ask(TEXT("left"), P->Id); P->bHasItems = Rest.Num() > 0; P->Items = FDSStore(); return; } LeaveLoot(P->Id, Rest); };
	Menus.Open(M);
}
void ADSWorld::OpenStash()
{
	FDSMenu M; M.Name = TEXT("stash"); M.Title = TEXT("Homestead stash"); M.bWide = true; M.Tabs = { TEXT("Take"), TEXT("Put away") }; M.AltText = TEXT("Take 1 / put all away");
	auto Put = [this](int32 I, int32 N) { FDSSurvivor* P = Me(); if (!P || !P->Pack.All.IsValidIndex(I)) return; FDSStore One; One.Add(P->Pack.TakeAt(I, N)); if (Net->Guest()) Net->Ask(TEXT("put"), FString(), 0, &One); else { S().Add(One); Net->Dirty(); } Play(TEXT("pickup")); };
	auto Get = [this](int32 I, int32 N) { if (!S().Stash.All.IsValidIndex(I)) return; const FString K = S().Stash.All[I].Id; if (Net->Guest()) { Net->Ask(TEXT("take"), K, N); return; } if (S().Give(Player->Id, S().Stash, I, N)) { Play(TEXT("pickup")); Rearm(); Net->Dirty(); } else Toast(TEXT("That won't fit in your pack."), TEXT("warn")); };
	M.OnAlt = [this, Put, Get] { FDSMenu* X = Menus.Top(); if (X->Tab) for (int32 I = Me()->Pack.Num() - 1; I >= 0; --I) Put(I, 9999); else Get(X->Index, 1); };
	M.Fill = [this, Put, Get](FDSMenu& X)
	{
		X.Body = Load(S(), Player->Id); FDSStore& L = X.Tab ? Me()->Pack : S().Stash; L.Sort(); if (!L.Num()) X.Body += X.Tab ? TEXT("\nYour pack is empty.") : TEXT("\nThe stash is empty.");
		for (int32 I = 0; I < L.Num(); ++I) { const FDSStack& It = L.All[I]; const bool bPut = X.Tab == 1, bAmmo = Str(Item(It.Id), TEXT("category")) == TEXT("ammo"); const FString Fx = FDSState::Effects(It.Id); X.Rows.Add(Row(ItemName(It.Id), [Put, Get, I, bPut, bAmmo] { if (bPut) Put(I, 9999); else Get(I, bAmmo ? 12 : 5); }, Detail(It, S().Day), Fx.IsEmpty() ? About(It.Id) : Fx)); }
	}; Menus.Open(M);
}
void ADSWorld::OpenTravel()
{
	FDSMenu M; M.Name = TEXT("travel"); M.Title = TEXT("Where to?");
	M.Fill = [this](FDSMenu& X)
	{
		TArray<FJson> L = List(TEXT("areas")).FilterByPredicate([](const FJson& A) { return Str(A, TEXT("kind")) == TEXT("district"); }); L.StableSort([this](const FJson& A, const FJson& B) { const bool a = S().AreaUnlocked(A), b = S().AreaUnlocked(B); return a != b ? a : Num(A, TEXT("travel_minutes")) < Num(B, TEXT("travel_minutes")); });
		for (const FJson& A : L) { const FString Id = Str(A, TEXT("id")); const bool bOpen = S().AreaUnlocked(A); X.Rows.Add(Row(Str(A, TEXT("name")), [this, Id] { Menus.CloseAll(); PendingArea = Id; }, S().Area(Id).bReclaimed ? FString(TEXT("Reclaimed")) : FString::Printf(TEXT("%d min"), int32(Num(A, TEXT("travel_minutes"), 40))), bOpen ? Str(A, TEXT("desc")) : FString(TEXT("You don't know the way yet.")), bOpen)); }
	}; Menus.Open(M);
}
void ADSWorld::OpenPlans()
{
	FDSMenu M; M.Name = TEXT("plans"); M.Title = TEXT("Planning table"); M.bWide = true; M.Tabs = { TEXT("Build"), TEXT("People"), TEXT("Make"), TEXT("Homestead") };
	M.Fill = [this](FDSMenu& X)
	{
		X.Body.Empty();
		if (X.Tab == 0)
		{
			X.Body = S().HordeText().IsEmpty() ? FString() : TEXT("Next horde: ") + S().HordeText(); if (const FString W = S().WallWarning(); !W.IsEmpty()) X.Body += TEXT("\n") + W;
			TArray<FJson> L = List(TEXT("buildings")); L.StableSort([](const FJson& A, const FJson& B) { return (Str(A, TEXT("id")) == TEXT("palisade")) > (Str(B, TEXT("id")) == TEXT("palisade")); });
			for (const FJson& B : L)
			{
				const FString Id = Str(B, TEXT("id")); const FDSBuilding St = S().Buildings.FindRef(Id); const FJson Now2 = S().LevelDef(Id, St.Level), Next = S().LevelDef(Id, St.Level + 1); const FString Name = Str(Now2, TEXT("name"), Id);
				if (St.Target > St.Level) { X.Rows.Add(Info(Str(Next, TEXT("name")), FString::Printf(TEXT("%d of %d h"), int32(St.Progress), int32(St.Hours)), TEXT("Being built."))); continue; } if (!Next) { X.Rows.Add(Info(Name, TEXT("Finished"))); continue; }
				const FDSItems C = Counts(Next, TEXT("cost")); const bool bOpen = S().Unlock(Id), bPay = S().CanAfford(C); X.Rows.Add(Row(Name + TEXT("  >  ") + Str(Next, TEXT("name")), [this, Id] { if (Net->Guest()) Net->Ask(TEXT("build"), Id); else S().StartBuild(Id); Play(TEXT("hammer")); }, FString::Printf(TEXT("%d h"), int32(Num(Next, TEXT("hours"), 1))), bOpen ? CostText(S(), C) : S().UnlockText(Id), bOpen && bPay));
			}
		}
		else if (X.Tab == 1)
		{
			TArray<TPair<FString, FString>> Jobs; for (const FJson& Jb : List(TEXT("jobs"))) Jobs.Emplace(Str(Jb, TEXT("id")), Str(Jb, TEXT("name")));
			X.Body = FString::Printf(TEXT("%d people, %d beds"), S().Living().Num(), S().Beds()); for (const FString& Id : S().Living()) { const FDSSurvivor& P = S().Roster[Id]; FDSRow R; R.Text = FDSState::FullName(Id); const FJson T = Obj(Entry(TEXT("survivors"), Id), TEXT("trait")); R.Help = Str(T, TEXT("name")) + TEXT(": ") + Str(T, TEXT("desc")); if (Id == Player->Id) { R.Right = TEXT("You"); R.Do = [] {}; } else if (Net->Taken(Id)) { R.Right = TEXT("A friend"); R.Do = [] {}; } else { int32 J = Jobs.IndexOfByPredicate([&](const auto& Jb) { return Jb.Key == P.Job; }); J = FMath::Max(0, J); R.Right = Jobs[J].Value; if (const FString Ex = S().Expect(Id, P.Job); !Ex.IsEmpty()) R.Help = Ex + TEXT(". ") + R.Help; R.Slide = [this, Id, J, Jobs](int32 D) { const int32 N = Jobs.Num(); if (Net->Guest()) { FJson Q = FDSNet::Msg(TEXT("job")); Q->SetStringField(TEXT("id"), Id); Q->SetStringField(TEXT("job"), Jobs[(J + D + N - 1) % (N - 1)].Key); Net->AskRaw(Q); return; } for (int32 K = 1; K <= N; ++K) { const FString Want = Jobs[(J + D * K + N * K) % N].Key; if (S().WhyNot(Id, Want).IsEmpty()) { S().SetJob(Id, Want); break; } } if (S().Roster[Id].Job == TEXT("expedition") && !People.ContainsByPredicate([&](const TObjectPtr<ADSPerson>& Q) { return Q->Id == Id; })) { ADSPerson* F = GetWorld()->SpawnActor<ADSPerson>(Area->Grid.Nearest(Player->GetActorLocation() + FVector(-200, 0, 0)), FRotator::ZeroRotator); F->Setup(EDSKind::Friend, Id); F->Slot = FVector2D(-1.6, S().Followers().Num() > 1 ? 1.8 : -1.8); People.Add(F); } }; } X.Rows.Add(R); }
		}
		else if (X.Tab == 2) for (const FDSRecipe& R : S().Recipes()) { const FString Id = R.Item; const bool bTier = S().Bonus(TEXT("craft_tier")) >= R.Tier; X.Rows.Add(Row(ItemName(Id), [this, Id] { if (Net->Guest()) { Net->Ask(TEXT("craft"), Id); return; } if (S().Craft(Id, Player->Id)) Play(TEXT("hammer")); }, FString::Printf(TEXT("makes %d"), R.Gives), bTier ? CostText(S(), R.Needs) : FString(TEXT("Needs a better workshop.")), bTier && S().CanAfford(R.Needs))); }
		else { X.Rows.Add(Info(TEXT("Wall"), S().MaxWallHp() > 0 ? FString::Printf(TEXT("%d%%"), int32(100 * S().WallHp() / S().MaxWallHp())) : FString(TEXT("None")))); X.Rows.Add(Info(TEXT("Food"), FString::FromInt(S().CountCategory(TEXT("food"))), FString::Printf(TEXT("%d people eat each dawn."), S().Living().Num()))); X.Rows.Add(Info(TEXT("Water"), FString::FromInt(S().CountCategory(TEXT("drink"))))); X.Rows.Add(Info(TEXT("Firewood"), FString::FromInt(S().Count(TEXT("firewood"))))); X.Rows.Add(Info(TEXT("Defense against next horde"), FString::Printf(TEXT("%d vs %d"), int32(S().Defense() + S().Barricade()), int32(S().RaidThreat() * 3)))); const int32 Wi = S().DaysUntilWinter(); X.Rows.Add(Info(TEXT("Winter"), Wi ? FString::Printf(TEXT("in %d days"), Wi) : FString(TEXT("Now")))); }
	}; Menus.Open(M);
}
void ADSWorld::OpenDeath()
{
	FDSMenu M; M.Name = TEXT("death"); M.Title = FDSState::FullName(Player->Id) + TEXT(" is dead"); M.bCanBack = false; const auto L = S().Living(); M.Body = L.Num() ? TEXT("The homestead goes on. Who carries on?") : FString::Printf(TEXT("Nobody is left. The homestead stood for %d days, and %d of the dead were put down."), S().Day, S().Kills);
	M.Fill = [this](FDSMenu& X) { for (const FString& Id : S().Living()) if (!Net->Taken(Id)) X.Rows.Add(Row(FDSState::FullName(Id), [this, Id] { PlayAs(Id); }, Str(Obj(Entry(TEXT("survivors"), Id), TEXT("trait")), TEXT("name")))); if (!Net->Guest()) X.Rows.Add(Row(TEXT("Load game"), [this] { OpenSlots(false); })); X.Rows.Add(Row(TEXT("Quit to title"), [this] { Title(); })); }; Menus.Open(M);
}
