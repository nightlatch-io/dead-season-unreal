#include "World/DSGame.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString UDSGame::TestFolder;
FString UDSGame::Folder() { return TestFolder.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Games") : TestFolder; }
bool UDSGame::WriteSafely(const FString& Path, const FString& Text)       // a crash or full disk mid-save must never cost the old save
{
	const FString Tmp = Path + TEXT(".tmp"); FString Back;
	return FFileHelper::SaveStringToFile(Text, *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && FFileHelper::LoadFileToString(Back, *Tmp) && Back == Text && IFileManager::Get().Move(*Path, *Tmp, true, true);
}
void UDSGame::Init()
{
	Super::Init(); FParse::Value(FCommandLine::Get(), TEXT("DSSaves="), TestFolder); FString T; FJson O; DSData::Load();
	if (FFileHelper::LoadFileToString(T, *(Folder() / TEXT("options.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T), O) && O)
	{
		auto N = [&](const TCHAR* K, int32 D, int32 A, int32 B) { return FMath::Clamp(int32(DSData::Num(O, K, D)), A, B); };
		Opt.Volume = N(TEXT("volume"), 80, 0, 100); Opt.Music = N(TEXT("music"), 60, 0, 100); Opt.Quality = N(TEXT("quality"), 2, 0, 3); Opt.MaxFps = N(TEXT("max_fps"), 60, 30, 240); Opt.Zoom = N(TEXT("zoom"), 18, 9, 33);
		Opt.bFullscreen = DSData::Flag(O, TEXT("fullscreen"), true); Opt.bShake = DSData::Flag(O, TEXT("shake"), true); Opt.bAssist = DSData::Flag(O, TEXT("assist"), true); Opt.bRumble = DSData::Flag(O, TEXT("rumble"), true); Opt.bVoice = DSData::Flag(O, TEXT("narration"), true); Opt.bGuide = DSData::Flag(O, TEXT("tutorial"), true); Opt.bUpdate = DSData::Flag(O, TEXT("updates"), true); Opt.LastHost = DSData::Str(O, TEXT("last_host")).Left(40);
	}
	else if (GRHIDeviceIsIntegrated) { Opt.Quality = 0; Opt.MaxFps = 30; }      // built-in graphics: start on Low, the player can raise it
	ApplyOptions();
}
void UDSGame::SaveOptions() const
{
	FJson O = MakeShared<FJsonObject>(); O->SetNumberField(TEXT("volume"), Opt.Volume); O->SetNumberField(TEXT("music"), Opt.Music); O->SetNumberField(TEXT("quality"), Opt.Quality); O->SetNumberField(TEXT("max_fps"), Opt.MaxFps); O->SetNumberField(TEXT("zoom"), Opt.Zoom);
	O->SetBoolField(TEXT("fullscreen"), Opt.bFullscreen); O->SetBoolField(TEXT("shake"), Opt.bShake); O->SetBoolField(TEXT("assist"), Opt.bAssist); O->SetBoolField(TEXT("rumble"), Opt.bRumble); O->SetBoolField(TEXT("narration"), Opt.bVoice); O->SetBoolField(TEXT("tutorial"), Opt.bGuide); O->SetBoolField(TEXT("updates"), Opt.bUpdate); O->SetStringField(TEXT("last_host"), Opt.LastHost); FString T; FJsonSerializer::Serialize(O.ToSharedRef(), TJsonWriterFactory<>::Create(&T)); WriteSafely(Folder() / TEXT("options.json"), T);
}
void UDSGame::ApplyOptions()
{
	if (!GEngine || GIsEditor || FApp::IsUnattended()) return;
	UGameUserSettings* G = GEngine->GetGameUserSettings(); if (!G) return;
	G->SetOverallScalabilityLevel(Opt.Quality); G->SetFrameRateLimit(Opt.MaxFps); G->SetVSyncEnabled(false); G->SetFullscreenMode(Opt.bFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed); G->SetScreenResolution(Opt.bFullscreen ? G->GetDesktopResolution() : FIntPoint(1600, 900)); G->ApplySettings(false);
}
bool UDSGame::Save(const FString& Slot) { return State.bActive && !bGuest && WriteSafely(Folder() / Slot + TEXT(".json"), State.ToJson()); }
bool UDSGame::Load(const FString& Slot) { FString T; return FFileHelper::LoadFileToString(T, *(Folder() / Slot + TEXT(".json"))) && State.FromJson(T); }
TArray<FDSSave> UDSGame::Saves() const
{
	TArray<FDSSave> Out;
	for (const TCHAR* S : { TEXT("auto"), TEXT("slot1"), TEXT("slot2"), TEXT("slot3") })
	{
		FDSSave V; V.Slot = S; FString T; FJson O; const FString Name = V.Slot == TEXT("auto") ? TEXT("Autosave") : TEXT("Slot ") + V.Slot.Right(1); const FString P = Folder() / V.Slot + TEXT(".json");
		if (!FFileHelper::LoadFileToString(T, *P, FFileHelper::EHashOptions::None, FILEREAD_Silent)) V.Text = Name + TEXT(": empty");
		else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T), O) || !O || !DSData::Obj(O, TEXT("roster"))) V.Text = Name + TEXT(": damaged, can't be loaded");
		else { V.bGood = true; const FDateTime W = IFileManager::Get().GetTimeStamp(*P) + (FDateTime::Now() - FDateTime::UtcNow()); V.Text = FString::Printf(TEXT("%s: Day %d, %s (%s)"), *Name, int32(DSData::Num(O, TEXT("day"))), *FDSState::FullName(DSData::Str(O, TEXT("player"))), *FString::Printf(TEXT("%d/%d, %d:%02d %s"), W.GetMonth(), W.GetDay(), W.GetHour12(), W.GetMinute(), W.IsAfternoon() ? TEXT("PM") : TEXT("AM"))); }
		Out.Add(V);
	}
	return Out;
}
