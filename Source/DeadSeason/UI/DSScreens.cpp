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
[[maybe_unused]] static FDSRow Info(const FString& T, const FString& Right = FString(), const FString& Help = FString()) { return Row(T, [] {}, Right, Help); }
[[maybe_unused]] static FString CostText(const FDSState& S, const FDSItems& C) { TArray<FString> P; for (const auto& I : C) P.Add(FString::Printf(TEXT("%s %d/%d"), *ItemName(I.Key), S.Count(I.Key), I.Value)); return FString::Join(P, TEXT(", ")); }
[[maybe_unused]] static FString About(const FString& Id) { const FJson D = Item(Id); FString T = Str(D, TEXT("desc")); return T.Len() > 95 ? T.Left(92) + TEXT("...") : T; }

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
void ADSWorld::OpenCredits() { OpenNote(TEXT("Credits"), TEXT("Dead Season, by Robert Forget.\n\nModels and textures: Poly Haven (CC0).\nPeople and clothes: MakeHuman community (CC0).\nIcons: game-icons.net, by Lorc, Delapouite, Skoll, Sbed, Carl Olsen and Zeromancer (CC BY 3.0), resized.\nSounds and music: made for this game.\nNarration: a generated voice, Kokoro-82M (Apache 2.0).\nLettering: IM Fell DW Pica SC by Igino Marini, Alegreya Sans by Juan Pablo del Peral (SIL Open Font License).\nAnimations and engine: Epic Games. Dead Season uses Unreal Engine. Unreal is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.")); }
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
	M.Fill = [this, bSave](FDSMenu& X) { for (const FDSSave& V : Game->Saves()) { if (bSave && V.Slot == TEXT("auto")) continue; const FString Slot = V.Slot; const bool bFull = V.bGood; X.Rows.Add(Row(V.Text, [this, Slot, bSave, bFull] { if (!bSave) { if (S().bActive && !bTitle) OpenConfirm(TEXT("Load this game?"), TEXT("What you did since the last save is lost."), TEXT("Load"), [this, Slot] { LoadGame(Slot); }); else LoadGame(Slot); return; } auto Go = [this, Slot] { Toast(Game->Save(Slot) ? TEXT("Game saved.") : TEXT("Couldn't save. Check the disk space."), TEXT("info")); }; if (bFull) OpenConfirm(TEXT("Replace this save?"), TEXT("The game saved there is gone after this."), TEXT("Replace"), Go); else Go(); }, FString(), bSave && V.bGood ? TEXT("Saving here replaces this game.") : FString(), bSave || V.bGood)); } }; Menus.Open(M);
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
void ADSWorld::OpenDeath()
{
	FDSMenu M; M.Name = TEXT("death"); M.Title = FDSState::FullName(Player->Id) + TEXT(" is dead"); M.bCanBack = false; const auto L = S().Living(); M.Body = L.Num() ? TEXT("The homestead goes on. Who carries on?") : FString::Printf(TEXT("Nobody is left. The homestead stood for %d days, and %d of the dead were put down."), S().Day, S().Kills);
	M.Fill = [this](FDSMenu& X) { for (const FString& Id : S().Living()) if (!Net->Taken(Id)) X.Rows.Add(Row(FDSState::FullName(Id), [this, Id] { PlayAs(Id); }, Str(Obj(Entry(TEXT("survivors"), Id), TEXT("trait")), TEXT("name")))); if (!Net->Guest()) X.Rows.Add(Row(TEXT("Load game"), [this] { OpenSlots(false); })); X.Rows.Add(Row(TEXT("Quit to title"), [this] { Title(); })); }; Menus.Open(M);
}
