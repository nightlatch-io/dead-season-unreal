#include "World/DSWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Misc/ScopeExit.h"
#include "UI/DSLayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Sound/SoundBase.h"
#include "UI/DSScreen.h"
#include "World/DSGame.h"
#include "World/DSGuide.h"
#include "World/DSNet.h"
#include "World/DSStrike.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "World/DSUpdate.h"
#include "World/DSPlay.h"

using namespace DSData;
static const double Pitch = 46, Yaw = -45, WalkSpeed = 4.3;
static double Rnd(double A, double B) { return A + (B - A) * FMath::FRand(); }
static FVector2D Flat(const FVector& V) { return FVector2D(V.X, V.Y); }
static double D2(const FVector& A, const FVector& B) { return FVector::Dist2D(A, B) / 100; }      // metres
static double SkillOf(const FString& Sid, const TCHAR* K) { return Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("skills")), K, 2); }
static double TraitOf(const FString& Sid, const TCHAR* K) { return Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("trait")), K, 1); }
static double Affinity(const FString& Sid, const FJson& W) { return Num(Obj(Entry(TEXT("survivors"), Sid), TEXT("affinity")), *Str(W, TEXT("class"), TEXT("blunt")), 1); }

ADSWorld::ADSWorld()
{
	PrimaryActorTick.bCanEverTick = true; SetHidden(false);          // game modes are hidden by default, which would also hide the sun and sky
	DefaultPawnClass = nullptr; HUDClass = nullptr;
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun")); Sun->SetMobility(EComponentMobility::Movable); Sun->SetupAttachment(RootComponent); Sun->SetAtmosphereSunLight(true); Sun->DynamicShadowDistanceMovableLight = 6000;
	CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Air"))->SetupAttachment(RootComponent);
	Sky = CreateDefaultSubobject<USkyLightComponent>(TEXT("Sky")); Sky->SetMobility(EComponentMobility::Movable); Sky->SetupAttachment(RootComponent); Sky->bRealTimeCapture = true; Sky->bLowerHemisphereIsBlack = false;
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog")); Fog->SetupAttachment(RootComponent);
	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post")); Post->SetupAttachment(RootComponent); Post->bUnbound = true;
}
FDSState& ADSWorld::S() const { return Game->State; }
FDSSurvivor* ADSWorld::Me() const { return Player ? S().Roster.Find(Player->Id) : nullptr; }
bool ADSWorld::Home() const { return Area && Str(Area->Def, TEXT("kind")) == TEXT("homestead"); }
bool ADSWorld::WallUp() const { return Home() && S().Level(TEXT("palisade")) > 0; }

void ADSWorld::BeginPlay()
{
	Super::BeginPlay(); GAreScreenMessagesEnabled = false; Game = Cast<UDSGame>(GetGameInstance()); if (!Game) { Game = NewObject<UDSGame>(this); Game->State.Rand.GenerateNewSeed(); DSData::Load(); }
	Weather = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Materials/MPC_World.MPC_World")); Camera = GetWorld()->SpawnActor<ACameraActor>(); Camera->GetCameraComponent()->SetFieldOfView(57); Camera->GetCameraComponent()->bConstrainAspectRatio = false; Dist = Game->Opt.Zoom;
	auto& P = Post->Settings; P.bOverride_AutoExposureMethod = P.bOverride_AutoExposureMinBrightness = P.bOverride_AutoExposureMaxBrightness = P.bOverride_AutoExposureBias = true; P.AutoExposureMethod = AEM_Histogram; P.AutoExposureMinBrightness = P.AutoExposureMaxBrightness = 0; P.AutoExposureBias = 0;
	P.bOverride_VignetteIntensity = P.bOverride_FilmGrainIntensity = P.bOverride_ColorSaturation = P.bOverride_ColorContrast = P.bOverride_BloomIntensity = P.bOverride_MotionBlurAmount = true; P.VignetteIntensity = 0.55f; P.FilmGrainIntensity = 0.12f; P.ColorSaturation = FVector4(0.82, 0.82, 0.82, 1); P.ColorContrast = FVector4(1.08, 1.08, 1.08, 1); P.BloomIntensity = 0.45f; P.MotionBlurAmount = 0;
	for (int32 I = 0; I < 90; ++I) { UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this); C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"))); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); C->SetVisibility(false); C->SetMobility(EComponentMobility::Movable); C->RegisterComponent(); auto* M = UMaterialInstanceDynamic::Create(ADSArea::Surface(TEXT("M_Flat")), this); C->SetMaterial(0, M); BitParts.Add(C); BitMats.Add(M); FDSBit B; B.C = C; Bits.Add(B); }
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTarget(Camera); PC->bShowMouseCursor = true; PC->bEnableClickEvents = false; FInputModeGameAndUI Mode; Mode.SetHideCursorDuringCapture(false); PC->SetInputMode(Mode); }
	if (GetWorld()->GetGameViewport()) { Screen = SNew(SDSScreen).World(this); GetWorld()->GetGameViewport()->AddViewportWidgetContent(Screen.ToSharedRef(), 10); }
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController()) { Layer = CreateWidget<UDSLayer>(PC); Layer->AddToViewport(20); }
	Menus.Sound = [this](const TCHAR* N) { Play(*(FString(TEXT("ui_")) + N)); }; Hook(); Net = MakeShared<FDSNet>(*this); Title(); Script = FDSPlay::Make();
}
void ADSWorld::EndPlay(const EEndPlayReason::Type R) { Net.Reset(); Unhook(); if (Screen && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Screen.ToSharedRef()); Screen.Reset(); Super::EndPlay(R); }
void ADSWorld::Hook()
{
	FDSState& G = S(); H[0] = G.Notify.AddLambda([this](const FString& T, const FString& K) { if (bTitle) return; Toast(T, K); if (Net->Hosting() && K != TEXT("loot")) { FJson M = FDSNet::Msg(TEXT("toast")); M->SetStringField(TEXT("t"), T); M->SetStringField(TEXT("k"), K); Net->Tell(M); } });
	H[1] = G.OnDusk.AddLambda([this] { if (bTitle) return; Toast(S().RaidTonight() ? TEXT("Night is close, and a horde is coming.") : TEXT("It will be dark soon."), TEXT("warn")); if (Home() && S().Level(TEXT("palisade")) <= 0) Toast(S().WallWarning(), TEXT("warn")); });
	H[2] = G.OnNightfall.AddLambda([this] { if (bTitle) return; SetGate(false); if (Home()) StartRaid(); else for (const FJson& P : Objs(AreaDef(), TEXT("spawns"))) if (Flag(P, TEXT("night_only"))) for (int32 I = 0; I < int32(Num(P, TEXT("count"), 1)); ++I) { const double A = Rnd(0, 2 * PI), R = FMath::FRand() * Num(P, TEXT("radius"), 5); Spawn(Str(P, TEXT("enemy")), ToWorld(Vec2(P, TEXT("pos")) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R)); } });
	H[3] = G.OnDawn.AddLambda([this](const FDSReport& R) { if (bTitle) return; bRaid = false; RaidLeft = 0; SetGate(false); if (Home()) for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) { Z->bRaid = false; Z->bLeaving = true; Z->Target.Reset(); Z->Mind = EDSMind::Wander; Z->Goal = FVector::ZeroVector; } if (!Home()) return; Game->Save(TEXT("auto")); FString T; for (const FString& Ln : R.Lines) T += Ln + TEXT("\n"); const FString Hd = FString::Printf(TEXT("Dawn, day %d"), R.Day); if (Net->Hosting()) { FJson M = FDSNet::Msg(TEXT("note")); M->SetStringField(TEXT("t"), Hd); M->SetStringField(TEXT("k"), T); Net->Tell(M); } OpenNote(Hd, T); });
	H[4] = G.OnBuildings.AddLambda([this] { if (bTitle || !Home()) return; for (const auto& B : S().Buildings) if (B.Key != TEXT("palisade")) Area->RefreshPlot(B.Key); Area->RefreshWall(); SetGate(true); });
	H[5] = G.OnWall.AddLambda([this] { if (!bTitle && Home()) { Area->RefreshWall(); Area->UpdateRepairs(); } }); H[6] = G.OnSeason.AddLambda([this] { if (!bTitle) Banner(Str(S().Season(), TEXT("name")).ToUpper(), Str(S().Season(), TEXT("desc")), 6); });
	H[7] = G.OnVictory.AddLambda([this] { Banner(TEXT("WRENFIELD STANDS"), TEXT("Every district has been reclaimed. The town is ours again."), 10); });
}
void ADSWorld::Unhook() { if (!Game) return; FDSState& G = S(); G.Notify.Remove(H[0]); G.OnDusk.Remove(H[1]); G.OnNightfall.Remove(H[2]); G.OnDawn.Remove(H[3]); G.OnBuildings.Remove(H[4]); G.OnWall.Remove(H[5]); G.OnSeason.Remove(H[6]); G.OnVictory.Remove(H[7]); }
void ADSWorld::Toast(const FString& T, const FString& K) { if (T.IsEmpty()) return; Say(T); Toasts.RemoveAll([&](const FDSToast& X) { return X.Text == T; }); Toasts.Add({ T, K, Now + FMath::Clamp(2.5 + T.Len() * 0.045, 3.0, 7.0) }); if (Toasts.Num() > 4) Toasts.RemoveAt(0); }
void ADSWorld::Banner(const FString& T, const FString& Sub, double Secs) { if (Net && Net->Hosting()) { FJson M = FDSNet::Msg(TEXT("banner")); M->SetStringField(TEXT("t"), T); M->SetStringField(TEXT("k"), Sub); M->SetNumberField(TEXT("n"), Secs); Net->Tell(M); } BannerText = T; BannerSub = Sub; Say(Sub); BannerUntil = Now + Secs; }
void ADSWorld::Play(const TCHAR* Name, const FVector* At, float Vol)
{
	static TMap<FString, TWeakObjectPtr<USoundBase>> Known; auto* K = Known.Find(Name);
	if (!K) { USoundBase* B = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet); if (B) B->AddToRoot(); K = &Known.Add(Name, B); }
	if (At && Net && Net->Hosting() && Net->Players() > 1) { static const TSet<FString> Carries = { TEXT("bell"), TEXT("hammer"), TEXT("tree_fall"), TEXT("burst"), TEXT("burn"), TEXT("wall_hit"), TEXT("chop") }; if (Carries.Contains(Name)) { FJson M = FDSNet::Msg(TEXT("snd")); M->SetStringField(TEXT("t"), Name); M->SetNumberField(TEXT("x"), At->X); M->SetNumberField(TEXT("y"), At->Y); Net->Tell(M); } }
	if (!K->IsValid() || !Game) return; Vol *= Game->Opt.Volume / 100.f; if (At) Vol *= FMath::Clamp(1.2 - D2(*At, CamAt) / 40, 0.0, 1.0); if (Vol > 0.01f) UGameplayStatics::PlaySound2D(this, K->Get(), Vol, Rnd(0.94f, 1.06f));
}
void ADSWorld::StepSound(float Dt)          // wind, night, rain and music, each fading toward how much it's wanted
{
	const double Day = S().Daylight(), Vol = Game->Opt.Volume / 100.0, Mus = Game->Opt.Music / 100.0; const FString W = S().Weather; const bool bWet = W == TEXT("rain"), bStorm = W == TEXT("blizzard");
	auto Bed = [&](const TCHAR* N, double Want)
	{
		TObjectPtr<UAudioComponent>* C = Beds.Find(N); if (!C) { if (Want <= 0.01) return; USoundBase* B = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet); UAudioComponent* A = NewObject<UAudioComponent>(this); A->bIsUISound = true; A->bAllowSpatialization = false; A->bAutoDestroy = false; A->SetSound(B); A->SetVolumeMultiplier(0.001f); A->RegisterComponent(); C = &Beds.Add(N, A); }
		UAudioComponent* A = *C; if (!A->Sound) return; const float V = FMath::FInterpConstantTo(A->VolumeMultiplier, float(Want), Dt, 0.35f); if (V > 0.005f && !A->IsPlaying()) A->Play(FMath::FRandRange(0.f, 3.f)); else if (V <= 0.005f && A->IsPlaying()) A->Stop(); A->SetVolumeMultiplier(FMath::Max(V, 0.001f));
	};
	Bed(TEXT("wind"), Vol * (bStorm ? 1.0 : 0.25 + 0.2 * Day)); Bed(TEXT("night"), Vol * (1 - Day) * (S().SeasonIndex() == 3 || bWet || bStorm ? 0.0 : 0.55)); Bed(TEXT("rain"), Vol * (bWet ? 0.8 : 0));
	const bool bFight = bRaid && !bTitle; Bed(TEXT("music_title"), bTitle ? Mus * 0.9 : 0); Bed(TEXT("music_raid"), bFight ? Mus * 0.9 : 0); Bed(TEXT("music_day"), !bTitle && !bFight && Day > 0.5 ? Mus * 0.6 : 0); Bed(TEXT("music_night"), !bTitle && !bFight && Day <= 0.5 ? Mus * 0.7 : 0);
}
static FString VoicePath(const FString& T) { const FTCHARToUTF8 U(*T); FMD5 M; M.Update(reinterpret_cast<const uint8*>(U.Get()), U.Length()); uint8 D[16]; M.Final(D); return TEXT("/Game/Voice/V_") + BytesToHex(D, 8).ToLower(); }
void ADSWorld::Say(const FString& T, bool bCut)
{
	if (!Game || !Game->Opt.bVoice || bTitle) return; TArray<FString> L, Q; T.ParseIntoArrayLines(L); for (FString& X : L) { X.TrimStartAndEndInline(); const FString P = VoicePath(X); if (!X.IsEmpty() && !VoiceQ.Contains(P) && FPackageName::DoesPackageExist(P)) Q.Add(P); }
	if (!Q.Num()) return; if (bCut) { VoiceQ.Empty(); if (Voice) Voice->Stop(); } if (VoiceQ.Num() < 3) VoiceQ.Append(Q);
}
void ADSWorld::StepVoice()
{
	if (Voice && Voice->IsPlaying()) { if (bTitle || !Game->Opt.bVoice) { VoiceQ.Empty(); Voice->Stop(); } else return; } if (bTitle) VoiceQ.Empty(); if (!VoiceQ.Num()) return;
	const FString P = VoiceQ[0]; VoiceQ.RemoveAt(0); USoundBase* B = LoadObject<USoundBase>(nullptr, *(P + TEXT(".") + FPackageName::GetShortName(P)), nullptr, LOAD_NoWarn | LOAD_Quiet); if (!B) return;
	if (!Voice) { Voice = NewObject<UAudioComponent>(this); Voice->bIsUISound = true; Voice->bAllowSpatialization = false; Voice->bAutoDestroy = false; Voice->RegisterComponent(); }
	Voice->SetSound(B); Voice->SetVolumeMultiplier(FMath::Max(0.001f, Game->Opt.Volume / 100.f * 1.2f)); Voice->Play();
}
void ADSWorld::StartGuide() { if (Player && Area && Home()) Guide = MakeShared<FDSGuide>(*this); }
void ADSWorld::Rumble(float P, float T) { APlayerController* PC = GetWorld()->GetFirstPlayerController(); if (PC && In.bPad && Game->Opt.bRumble) PC->PlayDynamicForceFeedback(P, T, true, true, true, true); }

// ---------------------------------------------------------------- coming and going
void ADSWorld::ClearPeople() { for (auto& P : People) if (P) P->Destroy(); People.Empty(); Player = nullptr; }
void ADSWorld::Title() { bTitle = true; Net->Leave(); Menus.CloseAll(); S().NewGame(TEXT("sam")); S().bActive = false; S().Minute = 18.6 * 60; for (auto& B : S().Buildings) B.Value.Level = B.Value.Target = 2; S().RestoreWall(); LoadArea(TEXT("homestead")); OpenTitle(); }
void ADSWorld::NewGame(const FString& Sid) { Menus.CloseAll(); S().NewGame(Sid); bTitle = false; LoadArea(TEXT("homestead")); Game->Save(TEXT("auto")); if (!Script && Game->Opt.bGuide) StartGuide(); Banner(TEXT("ASHBY HOLLOW"), TEXT("Build a wall before the dead find us."), 6); }
bool ADSWorld::LoadGame(const FString& Slot) { Net->Leave(); if (!Game->Load(Slot)) { Toast(TEXT("That save can't be loaded."), TEXT("danger")); return false; } Menus.CloseAll(); bTitle = false; const bool bAt = S().bWhere; const FVector2D At = S().Where; LoadArea(S().CurrentArea); if (bAt && Player && FMath::Abs(At.X) < 200 && FMath::Abs(At.Y) < 200) { const FVector P = Area->Grid.Nearest(ToWorld(At)); const FVector Was = Player->GetActorLocation(); Player->SetActorLocation(FVector(P.X, P.Y, Was.Z)); CamAt = Player->GetActorLocation(); for (auto& F : People) if (F->Kind == EDSKind::Friend) F->SetActorLocation(Area->Grid.Nearest(CamAt + FVector(-180, 120, 0))); } return true; }
void ADSWorld::LoadArea(const FString& Id)
{
	FJson D = Entry(TEXT("areas"), Id); if (!D) D = Entry(TEXT("areas"), TEXT("homestead"));
	Net->AreaLeaving(); LootId.Empty(); Guide.Reset(); S().bRaidOn = false; ClearPeople(); if (Area) Area->Destroy(); Noises.Empty(); NestT.Empty(); bRaid = false; RaidLeft = 0; bFlowOk = false; FadeIn = 1; CancelSearch(); DeadT = ReloadT = 0; NearSpot = -1; bRun = false;
	Area = GetWorld()->SpawnActor<ADSArea>(); Area->Build(D, S()); if (!bTitle && !Net->Guest()) for (const auto& G : S().Area(Area->Id).Bags) Area->AddBag(ToWorld(G.Value.Pos), G.Value.Items, G.Key); const FVector At = Area->Grid.Nearest(ToWorld(Vec2(D, TEXT("arrive_at"), Vec2(D, TEXT("player_spawn"))))); CamAt = At;
	if (bTitle) { SetGate(true); StepSky(0, true); CamAt = ToWorld({ 0, 0 }); return; }
	if (!Net->Guest()) S().Visit(Str(D, TEXT("id"))); FDSSurvivor* M = S().Roster.Find(S().Player); if (!M || !M->bAlive) { const auto L = S().Living(); if (const FString* F = L.FindByPredicate([this](const FString& X) { return !Net->Taken(X); })) S().Player = *F; else if (L.Num()) S().Player = L[0]; }
	FActorSpawnParameters Q; Player = GetWorld()->SpawnActor<ADSPerson>(At, FRotator(0, Home() ? 0 : 0, 0), Q); Player->Setup(EDSKind::Player, S().Player); Player->Hold(S().HeldWeapon(S().Player)); People.Add(Player); Stamina = Num(Player->Data, TEXT("stamina"), 100); AimDir = Player->GetActorForwardVector();
	if (Net->Guest()) { SetGate(true); StepSky(0, true); if (Home()) AutoDeposit(); else Banner(Str(D, TEXT("name")).ToUpper(), Str(D, TEXT("desc")), 5); return; }          // the host says who else is here
	int32 K = 0; for (const FString& F : S().Followers()) { ADSPerson* P = GetWorld()->SpawnActor<ADSPerson>(Area->Grid.Nearest(At + FVector(-150, K ? 180 : -180, 0)), FRotator::ZeroRotator, Q); P->Setup(EDSKind::Friend, F); P->Hold(S().HeldWeapon(F)); P->Slot = FVector2D(-1.6, K ? 1.8 : -1.8); People.Add(P); ++K; }
	for (const FJson& P : Objs(D, TEXT("spawns")))
	{
		if (Flag(P, TEXT("night_only")) && !S().IsNight()) continue;
		const int32 N = FMath::RoundToInt32(Num(P, TEXT("count"), 1) * (S().Area(Area->Id).bReclaimed ? 0.25 : 1) * (1 + 0.05 * S().Day));
		for (int32 I = 0; I < N; ++I) { const double A = Rnd(0, 2 * PI), R = FMath::Sqrt(FMath::FRand()) * Num(P, TEXT("radius"), 10); const FVector W = ToWorld(Vec2(P, TEXT("pos")) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R); if (D2(W, At) > 14) Spawn(Str(P, TEXT("enemy")), W); }
	}
	SetGate(true); StepSky(0, true); if (Home()) { AutoDeposit(); if (S().IsNight()) StartRaid(); } else Banner(Str(D, TEXT("name")).ToUpper(), Str(D, TEXT("desc")), 5); Game->Save(TEXT("auto")); Net->AreaLoaded();
}
void ADSWorld::Travel(const FString& Id) { const double M = Id == TEXT("homestead") ? Num(AreaDef(), TEXT("travel_minutes"), 40) : Num(Entry(TEXT("areas"), Id), TEXT("travel_minutes"), 40); Menus.CloseAll(); S().Advance(M); LoadArea(Id); Toast(FString::Printf(TEXT("The road took %d minutes."), int32(M))); }
void ADSWorld::PlayAs(const FString& Sid) { if (Net->Guest()) { Net->Ask(TEXT("playas"), Sid); return; } Menus.CloseAll(); S().Player = Sid; if (FDSSurvivor* M = S().Roster.Find(Sid)) { M->Job = TEXT("idle"); M->Away = 0; } S().Advance(180); LoadArea(TEXT("homestead")); }
void ADSWorld::Sleep()
{
	FDSSurvivor* M = Me(); if (!M) return; if (Net->Guest()) { Toast(TEXT("The host decides when the day ends.")); return; } if (Guide) Guide->Leave(); const bool bNight = S().IsNight() || S().Hour() >= 20;
	if (!bNight && M->Fatigue < 60) { Toast(TEXT("You're not tired enough to sleep yet.")); return; }
	if (bRaid) { Toast(TEXT("You can't sleep with the dead at the walls!"), TEXT("warn")); return; }
	const double Dawn = Num(S().Season(), TEXT("dawn"), 6) * 60 + 5, Mins = bNight ? (S().Minute < Dawn ? Dawn - S().Minute : 1440 - S().Minute + Dawn) : 240;
	if (Net->Hosting()) { FJson Q = FDSNet::Msg(TEXT("slept")); Q->SetNumberField(TEXT("n"), Mins); Net->Tell(Q); Net->Dirty(); }
	for (int32 I = People.Num() - 1; I >= 0; --I) if (People[I]->Kind == EDSKind::Dead) { People[I]->Destroy(); People.RemoveAt(I); }
	bRaid = false; RaidLeft = 0; S().SleepDefenders = 1; S().Rest(Player->Id, Mins / 60); FadeIn = 1; S().Advance(Mins); S().SleepDefenders = 0; StepSky(0, true);
}
void ADSWorld::AutoDeposit()
{
	FDSSurvivor* M = Me(); if (!M) return; FDSStore Out; TMap<FString, int32> Food;
	for (int32 I = M->Pack.Num() - 1; I >= 0; --I)
	{
		const FDSStack& P = M->Pack.All[I]; const FString C = Str(Item(P.Id), TEXT("category")); int32 N = 0;
		if (C == TEXT("material") || C == TEXT("fuel") || C == TEXT("misc") || C == TEXT("weapon")) N = P.Count; else if (C == TEXT("food")) { int32& Kept = Food.FindOrAdd(P.Id); const int32 Keep = FMath::Clamp(3 - Kept, 0, P.Count); Kept += Keep; N = P.Count - Keep; }
		if (N > 0) Out.Add(M->Pack.TakeAt(I, N));
	}
	if (Out.Num()) { if (Net->Guest()) { Net->Ask(TEXT("put"), FString(), 0, &Out); Toast(TEXT("Your haul went into the stash."), TEXT("loot")); } else S().Deposit(Out); }
}
ADSPerson* ADSWorld::Spawn(const FString& E, const FVector& At, bool bRaider)
{
	const FJson D = Entry(TEXT("enemies"), E); if (!D || !Area) return nullptr;
	const FVector P = Area->Grid.Nearest(At, 20); if (!bRaider && WallUp() && S().Wall.Inside(ToData(P))) return nullptr;
	ADSPerson* Z = GetWorld()->SpawnActor<ADSPerson>(P, FRotator(0, Rnd(0, 360), 0)); Z->Setup(EDSKind::Dead, E); Z->Hp = Z->MaxHp = Num(D, TEXT("hp"), 60) * (1 + 0.04 * (S().Day - 1)); Z->Home = P; Z->bRaid = bRaider; Z->GroanT = Rnd(2, 10); Z->T = Rnd(0, 3); People.Add(Z); return Z;
}
int32 ADSWorld::Alive(bool bRaidOnly) const { int32 N = 0; for (const auto& P : People) N += P && P->Kind == EDSKind::Dead && !P->bGone && (!bRaidOnly || P->bRaid); return N; }
void ADSWorld::StartRaid() { if (bRaid || !Home() || !S().RaidTonight() || S().bRaidFought) return; bRaid = true; RaidLeft = FMath::Max(3, FMath::RoundToInt32(S().RaidThreat())); Pressure = S().RaidPressure(); RaidT = 8; GuardT = 3; S().bRaidOn = true; Banner(TEXT("THE HORDE IS HERE"), TEXT("Hold the wall until they break."), 6); Play(TEXT("bell")); SetGate(false); }
void ADSWorld::SetGate(bool bInstant) { if (Home() && WallUp()) if (const bool b = S().GateClosed(bRaid); b != Area->bGateShut || bInstant) { Area->SetGate(b, bInstant); if (!bInstant) Play(TEXT("hammer")); } }

// ---------------------------------------------------------------- hurting
void ADSWorld::Noise(const FVector& P, double R) { if (Net->Guest()) { if (R >= 4) Net->Ask(TEXT("noise"), FString(), R); return; } Noises.Add({ P, R, Now + 1.5 }); }
void ADSWorld::Hurt(ADSPerson* Z, double A, const FVector& Dir, double K)
{
	if (!Z || Z->bGone || Z->Kind != EDSKind::Dead) return; if (Net->Guest()) { Z->Flinch(false); Spray(Z->Chest(), Dir, FLinearColor(0.16f, 0.006f, 0.004f), 5, false); Net->Hit(Z, A, Dir, K); return; }
	Z->Hp -= A; const FVector2D D = Flat(Dir).GetSafeNormal(); Z->Knock = (Z->Knock + D * K * 1.1 / Z->Size).GetClampedToMaxSize(4); Z->bLeaving = false; if (K >= 2.5 && Z->Size < 1.2) { Z->MeleeAt = -1; Z->Cooldown = FMath::Max(Z->Cooldown, 0.45); } Z->Flinch(K >= 3.5 && Z->Size < 1.2 && FMath::RandBool()); Spray(Z->Chest(), Dir, FLinearColor(0.16f, 0.006f, 0.004f), 5, false);
	if (Z->Mind <= EDSMind::Investigate) { Z->Mind = EDSMind::Investigate; Z->Goal = Z->GetActorLocation() - FVector(D * 400, 0); Z->T = 0; }
	if (Z->Hp <= 0) Kill(Z, Dir);
}
void ADSWorld::Kill(ADSPerson* Z, const FVector& Dir)
{
	if (Net->Hosting()) { FJson M = FDSNet::Msg(TEXT("die")); M->SetNumberField(TEXT("n"), Z->NetId); M->SetNumberField(TEXT("x"), Dir.X); M->SetNumberField(TEXT("y"), Dir.Y); Net->Tell(M); }
	Z->Die(Dir); const FVector P = Z->GetActorLocation(); S().Killed(Z->Id); Play(TEXT("zombie_die"), &P); const FString T = Str(Z->Data, TEXT("loot_table"));
	if (!T.IsEmpty() && FMath::FRand() < Num(Z->Data, TEXT("loot_chance"))) if (const FDSStore L = S().RollLoot(T); L.Num()) DropBag(P, L);
	const FJson B = Entry(TEXT("behaviors"), Str(Z->Data, TEXT("behavior"))); if (Flag(B, TEXT("explode_on_death"))) Blast(P, Num(B, TEXT("explode_radius"), 3.5), Num(B, TEXT("explode_damage"), 30));
}
void ADSWorld::Blast(const FVector& P, double R, double Dmg)
{
	Spray(P + FVector(0, 0, 90), FVector::UpVector, FLinearColor(0.12f, 0.16f, 0.02f), 24, false); Play(TEXT("burst"), &P); Shake = FMath::Max(Shake, 0.5);
	for (ADSPerson* X : TArray<ADSPerson*>(ObjectPtrDecay(People))) if (!X->bGone && D2(X->GetActorLocation(), P) < R) { if (X->Kind == EDSKind::Dead) Hurt(X, Dmg * 0.5, X->GetActorLocation() - P, 3); else HurtPerson(X, Dmg, P); }
}
/** What the fallen carried stays with them until somebody fetches it. */
void ADSWorld::LoseGear(ADSPerson* P) { const FDSStore Gear = S().Strip(P->Id); if (!Gear.Num()) return; const FVector At = P->GetActorLocation(); if (Net->Guest()) Net->Ask(TEXT("drop"), FString(), 0, &Gear, &At); else DropBag(At, Gear); }
void ADSWorld::HurtPerson(ADSPerson* P, double A, const FVector& From)
{
	if (P && P->bRemote) { if (!P->bGone) Net->HurtOther(P, A, From); return; } FDSSurvivor* M = P ? S().Roster.Find(P->Id) : nullptr; if (!M || P->bGone || (P == Player && (SafeT > 0 || bGod))) return; if (Guide) A *= 0.4;
	M->Hp -= A; const FVector Away = P->GetActorLocation() - From; P->Flinch(false); P->Knock = Flat(Away).GetSafeNormal() * 4; Spray(P->Chest(), Away, FLinearColor(0.2f, 0.01f, 0.008f), 4, false); Play(TEXT("hurt"), &From);
	if (A >= 6 && M->Hp > 0 && M->Bleed <= 0 && !Guide && FMath::FRand() < 0.16) { M->Bleed = 2.5; if (P == Player) Toast(FString::Printf(TEXT("You're bleeding. Press %s to bandage it."), *FDSInput::Prompt(EDS::Quick, In.bPad)), TEXT("danger")); }
	if (P == Player) { Shake = FMath::Max(Shake, 0.35); HitFlash = 1; Rumble(0.8f, 0.25f); CancelSearch(); }
	if (M->Hp <= 0) { P->Die(Away); LoseGear(P); S().Died(P->Id); if (P == Player) { DeadT = 2.5; Net->Ask(TEXT("died")); } else if (Net->Hosting()) { FJson Q = FDSNet::Msg(TEXT("die")); Q->SetNumberField(TEXT("n"), P->NetId); Net->Tell(Q); } }
}
FVector ADSWorld::Assist(const FVector& Dir, double Cone, double Range) const
{
	FVector Best = FVector::ZeroVector; double Score = 1e9;
	for (const auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) { const FVector To = (Z->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D(); const double D = D2(Z->GetActorLocation(), Player->GetActorLocation()), A = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(To | Dir, -1.0, 1.0))); if (D < Range && D > 0.1 && A < Cone && A + D * 0.5 < Score) { Score = A + D * 0.5; Best = To; } }
	return Best;
}
void ADSWorld::Swing()
{
	const FJson W = Weapon(Player->Weapon); FDSSurvivor* M = Me(); const double Cost = Num(W, TEXT("stamina"), 8); if (Stamina < Cost) { Player->Cooldown = 0.3; return; }
	Stamina -= Cost; const double Rate = Num(W, TEXT("rate"), 1.5) * (M->Fatigue < 80 ? 1 : 0.75) * (0.85 + 0.05 * SkillOf(Player->Id, TEXT("melee"))); Player->Cooldown = 1 / Rate; const EDSStyle St = Player->Style(); const double L = St == EDSStyle::None ? FMath::Min(0.65, 1.0 / Rate) : FMath::Min(double(FDSStrike::Longest(St)), 1.0 / Rate); Player->Swing(float(L)); Player->MeleeAt = L * Player->Contact(); SwungWith = Player->Weapon; WindT = 0.8; Player->SetActorRotation(FRotator(0, AimDir.Rotation().Yaw, 0));
	for (const ADSPerson* Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const FVector To = Z->GetActorLocation() - Player->GetActorLocation(); To.Size2D() > 130 && To.Size2D() < (Num(W, TEXT("range"), 2) + 1.2) * 100 && (To.GetSafeNormal2D() | AimDir) > 0.8) { Player->Knock = Flat(To).GetSafeNormal() * 3.2; break; }          // step into it
	 Play(TEXT("swing")); Noise(Player->GetActorLocation(), Num(W, TEXT("noise"), 2) * 2);
}
void ADSWorld::MeleeLands()
{
	if (SwungWith != Player->Weapon) return; const FJson W = Weapon(Player->Weapon); const double Sk = SkillOf(Player->Id, TEXT("melee")), Dmg = Num(W, TEXT("damage"), 10) * Affinity(Player->Id, W) * (1 + 0.08 * Sk), Range = Num(W, TEXT("range"), 1.8), Arc = Num(W, TEXT("arc"), 90); const FVector F = Player->GetActorForwardVector(); bool bHit = false;
	TArray<ADSPerson*> Near = ObjectPtrDecay(People); const FVector Me0 = Player->GetActorLocation(); Near.Sort([&](const ADSPerson& X, const ADSPerson& Y) { return D2(X.GetActorLocation(), Me0) < D2(Y.GetActorLocation(), Me0); }); const FString Cl = Str(W, TEXT("class")); int32 Left = Cl == TEXT("blade") ? (Arc > 80 ? 2 : 1) : 3; double Dull = 1;
	for (ADSPerson* Z : Near) if (Z->Kind == EDSKind::Dead && !Z->bGone && Left > 0)
	{ const FVector To = Z->GetActorLocation() - Me0; const double Gap = To.Size2D() / 100 - 0.3 * Z->Size; if (Gap > Range + 0.1 || (Gap > 0.45 && FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(To.GetSafeNormal2D() | F, -1.0, 1.0))) > Arc / 2) || !Reach(Player, Z)) continue; --Left; Hurt(Z, Dmg * Dull * (FMath::FRand() > 0.1 ? 1 : 1.8), To, Num(W, TEXT("knockback"), 1)); bHit = true; Dull *= 0.7; }
	if (bHit) { Player->Hitch(Cl == TEXT("heavy") ? 0.08f : 0.05f); Play(TEXT("hit")); Shake = FMath::Max(Shake, 0.15); Rumble(0.35f, 0.1f); Wear(); } else Chop(Range, Arc, W);
}
void ADSWorld::Chop(double Range, double Arc, const FJson& W)
{
	const FString C = Str(W, TEXT("class")); const double Pow = Player->Weapon == TEXT("fists") ? 0 : C == TEXT("heavy") ? 1 : C == TEXT("blade") ? 0.5 : C == TEXT("blunt") ? 0.34 : 0; if (Pow <= 0) return;
	int32 Best = -1; double Bd = 1e9; const FVector P = Player->GetActorLocation();
	for (int32 I = 0; I < Area->Trees.Num(); ++I) { const FDSTree& T = Area->Trees[I]; const double D = D2(T.Pos, P); if (T.Fall >= 0 || D > Range + 0.9 || D >= Bd) continue; if (D > 0.6 && FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((T.Pos - P).GetSafeNormal2D() | Player->GetActorForwardVector(), -1.0, 1.0))) > FMath::Max(Arc, 120.0) / 2) continue; Bd = D; Best = I; }
	if (Best < 0) return;
	FDSTree& T = Area->Trees[Best]; const FVector At = T.Pos; T.Hp -= Pow; Play(TEXT("chop"), &At); Spray(At + FVector(0, 0, 100), P - At, FLinearColor(0.35f, 0.2f, 0.08f), 5, false); Noise(At, 12); Shake = FMath::Max(Shake, 0.12); Wear();
	if (T.Hp > 0.01) { if (!S().Flags.Contains(TEXT("chop_hint"))) { S().Flags.Add(TEXT("chop_hint")); Toast(TEXT("Keep swinging to fell the tree.")); } return; }
	if (Net->Guest()) { Area->Fell(Best, At - P); Play(TEXT("tree_fall"), &At); Net->Ask(TEXT("fell"), T.Key, 0, nullptr, &P); } else FellTree(Best, P); GiveOrDrop(FDSItems{ {TEXT("wood"), 3}, {TEXT("firewood"), 1} }, At + (At - P).GetSafeNormal2D() * 150);
}
void ADSWorld::GiveOrDrop(const FDSStore& Items, const FVector& At)
{
	FDSStore Rest; FString Got; for (const FDSStack& I : Items.All) { const int32 N = S().AddToPack(Player->Id, I); if (N) Got += FString::Printf(TEXT("%s+%d %s"), Got.IsEmpty() ? TEXT("") : TEXT(", "), N, *ItemName(I.Id)); if (N < I.Count) { FDSStack Left = I; Left.Count -= N; Rest.Add(Left); } }
	if (!Got.IsEmpty()) { Toast(Got, TEXT("loot")); Play(TEXT("pickup")); } if (Rest.Num()) { if (Net->Guest()) Net->Ask(TEXT("drop"), FString(), 0, &Rest, &At); else DropBag(Area->Grid.Nearest(At), Rest); Toast(TEXT("Pack full. The rest is in a bag on the ground."), TEXT("warn")); }
}
/** Puts what they chose in their hands, and forgets a reload of what was there. */
void ADSWorld::Rearm() { ReloadT = 0; if (Player && !Player->bGone) Player->Hold(S().HeldWeapon(Player->Id)); }
void ADSWorld::Wear()
{
	const int32 Max = int32(Num(Weapon(Player->Weapon), TEXT("durability"), -1)); FDSStack* G = S().Held(Player->Id); if (Max <= 0 || !G || G->Id != Player->Weapon) return; if (G->Uses < 0) G->Uses = Max; --G->Uses; const FString N = ItemName(G->Id).ToLower();
	if (G->Uses == 10) Toast(FString::Printf(TEXT("Your %s is about to break."), *N), TEXT("warn")); if (G->Uses > 0) return;
	FDSSurvivor* M = Me(); M->Weapons.RemoveAt(int32(G - M->Weapons.GetData())); M->Equipped = FMath::Min(M->Equipped, M->Weapons.Num() - 1); Toast(FString::Printf(TEXT("Your %s broke!"), *N), TEXT("danger")); Rearm();
}
void ADSWorld::Shoot()
{
	const FJson W = Weapon(Player->Weapon); FDSStack* Gun = S().Held(Player->Id); if (!Gun || Gun->Id != Player->Weapon) return; int32& Mag = Gun->Rounds;
	if (Mag <= 0)
	{
		Player->Cooldown = 0.4; Play(TEXT("click")); FDSSurvivor* M = Me(); if (M->Pack.Count(Str(W, TEXT("ammo"))) > 0) { StartReload(); return; }
		int32 K = M->Weapons.IndexOfByPredicate([&](const FDSStack& X) { return X.Rounds > 0; }); if (K < 0) K = M->Weapons.IndexOfByPredicate([](const FDSStack& X) { return !Has(Weapon(X.Id), TEXT("ammo")); });          // never left clicking at them
		M->Equipped = K; M->bGearSet = true; Rearm(); Toast(FString::Printf(TEXT("Out of %s."), *ItemName(Str(W, TEXT("ammo"))).ToLower()), TEXT("warn")); return;
	}
	--Mag; Player->Cooldown = 1 / Num(W, TEXT("rate"), 1); Player->Fire(); const double Af = Affinity(Player->Id, W), Sk = SkillOf(Player->Id, TEXT("shooting")), Spread = Num(W, TEXT("spread"), 2) / FMath::Max(0.5, Af) * (In.Down(EDS::Aim) ? 0.6 : 1) * (1 - 0.06 * Sk), Dmg = Num(W, TEXT("damage"), 30) * Af * (1 + 0.06 * Sk), Range = Num(W, TEXT("range"), 20) * 100;
	Player->SetActorRotation(FRotator(0, AimDir.Rotation().Yaw, 0)); const FVector A = Player->Muzzle(), Body0 = Player->GetActorLocation(); const FString Model = Str(W, TEXT("model"));
	for (int32 P = 0; P < int32(Num(W, TEXT("pellets"), 1)); ++P)
	{
		const FVector Dir = Player->GetActorForwardVector().RotateAngleAxis(Rnd(-Spread, Spread), FVector::UpVector); FVector End = A + Dir * Range; FHitResult Hit; FCollisionQueryParams Q(NAME_None, true, Player); bool bSolid = GetWorld()->LineTraceSingleByObjectType(Hit, Player->GetActorLocation() + FVector(0, 0, 120), End, FCollisionObjectQueryParams(ECC_WorldStatic), Q); if (bSolid) End = Hit.ImpactPoint;
		TArray<TPair<double, ADSPerson*>> Line; const double Len = FVector::Dist2D(A, End); const FVector2D O = Flat(Player->GetActorLocation());
		for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) { const FVector2D R = Flat(Z->GetActorLocation()) - O; const double Al = R | Flat(Dir); if (Al > 0 && Al < Len + 60 && FMath::Abs(FVector2D::CrossProduct(R, Flat(Dir))) < 42 * Z->Size) Line.Emplace(Al, Z.Get()); }
		Line.Sort([](const auto& X, const auto& Y) { return X.Key < Y.Key; }); int32 Pierce = int32(Num(W, TEXT("pierce"), 1)); for (const auto& L : Line) { if (Pierce-- <= 0) break; Hurt(L.Value, Dmg, Dir, Num(W, TEXT("knockback"), 1)); if (Pierce <= 0) { End = Body0 + Dir * L.Key + FVector(0, 0, 120); bSolid = false; } }
		if (bSolid) Spray(End, -Dir, FLinearColor(1, 0.6f, 0.2f), 3, true); Tracer(A, End);
	}
	Play(Model == TEXT("shotgun") ? TEXT("shotgun") : Model == TEXT("crossbow") ? TEXT("bow") : Model == TEXT("rifle") ? TEXT("rifle") : TEXT("gunshot")); if (Model != TEXT("crossbow")) { Spray(A, Player->GetActorForwardVector(), FLinearColor(1, 0.7f, 0.25f), 6, true); Shake = FMath::Max(Shake, 0.25); Rumble(0.6f, 0.15f); } Noise(Player->GetActorLocation(), Num(W, TEXT("noise"), 25));
}
void ADSWorld::StartReload()
{
	const FJson W = Weapon(Player->Weapon); FDSSurvivor* M = Me(); const FString A = Str(W, TEXT("ammo")); if (A.IsEmpty() || ReloadT > 0) return;
	const FDSStack* G = S().Held(Player->Id); if (!G || G->Rounds >= int32(Num(W, TEXT("mag"), 1))) return; if (M->Pack.Count(A) <= 0) { Toast(FString::Printf(TEXT("No %s."), *ItemName(A).ToLower()), TEXT("warn")); return; }
	ReloadT = ReloadLen = Num(W, TEXT("reload"), 2) * TraitOf(Player->Id, TEXT("reload_mult")); Player->Reload(ReloadT); Play(TEXT("reload"));
}
void ADSWorld::FinishReload() { const FJson W = Weapon(Player->Weapon); FDSSurvivor* M = Me(); const FString A = Str(W, TEXT("ammo")); if (A.IsEmpty()) return; FDSStack* G = S().Held(Player->Id); if (!G || G->Id != Player->Weapon) return; G->Rounds += M->Pack.Take(A, int32(Num(W, TEXT("mag"), 1)) - G->Rounds).Total(); }
void ADSWorld::Cycle(int32 D) { FDSSurvivor* M = Me(); if (!M->Weapons.Num() || Player->MeleeAt > 0 || (M->Weapons.Num() < 2 && M->Equipped == 0)) return; M->Equipped = M->Equipped < 0 ? 0 : (M->Equipped + D + M->Weapons.Num()) % M->Weapons.Num(); M->bGearSet = true; Rearm(); Play(TEXT("ui_move")); }
void ADSWorld::QuickUse()
{
	FDSSurvivor* M = Me(); const bool bHurt = M->Bleed > 0 || M->Hp < S().MaxHp(Player->Id) - 0.5;          // the wound first, then whatever is on the button
	if (bHurt && (M->Bleed > 0 || M->Quick.IsEmpty() || !S().WhyNotUse(Player->Id, M->Quick).IsEmpty()) && S().ConsumeBest(Player->Id, TEXT("health"))) { Play(TEXT("use")); return; }
	if (!M->Quick.IsEmpty() && M->Pack.Count(M->Quick) > 0) { const FString N = ItemName(M->Quick); if (S().UseItem(Player->Id, M->Quick)) { Toast(TEXT("Used ") + N.ToLower()); Play(TEXT("use")); } return; }
	Toast(bHurt ? TEXT("No bandages or medicine in your pack.") : TEXT("You're not hurt."), bHurt ? TEXT("warn") : TEXT("info"));
}
void ADSWorld::CancelSearch() { SearchT = -1; SearchSpot = -1; }
void ADSWorld::FinishSearch()
{
	const int32 I = SearchSpot; const bool bBurn = bHoldSearch; CancelSearch(); if (!Area->Spots.IsValidIndex(I)) return; FDSSpot& P = Area->Spots[I];
	if (Net->Guest()) { Net->Ask(bBurn ? TEXT("burn") : TEXT("open"), P.Id); return; }
	if (bBurn) { BurnNest(I); return; }
	P.Items = S().RollLoot(Str(P.Data, TEXT("loot_table"))); P.bUsed = true; S().Area(Area->Id).Looted.Add(P.Id, S().Day); if (!P.Items.Num()) { Toast(TEXT("Nothing useful.")); Net->SpotChanged(P.Id); return; } P.bHasItems = true; P.bUsed = false; Play(TEXT("pickup")); OpenLoot(I);
}
void ADSWorld::Use(int32 I)
{
	if (!Area->Spots.IsValidIndex(I) || !Player) return; FDSSpot P = Area->Spots[I]; FDSSurvivor* M = Me();
	if (P.Type == TEXT("container")) { if (Net->Busy(P.Id)) { Toast(TEXT("Someone is searching that.")); return; } if (P.bHasItems) { if (Net->Guest()) Net->Ask(TEXT("open"), P.Id); else OpenLoot(I); return; } if (P.bUsed) { Toast(TEXT("Already searched.")); return; } SearchSpot = I; SearchT = 0; bHoldSearch = false; SearchLen = 2.2 * TraitOf(Player->Id, TEXT("search_mult")) * (1 - 0.06 * SkillOf(Player->Id, TEXT("scavenging"))); }
	else if (P.Type == TEXT("nest")) { if (!S().NestsActive(Area->Id)) { Toast(TEXT("A nest. The dead inside are still for now.")); return; } SearchSpot = I; SearchT = 0; SearchLen = 5; bHoldSearch = true; }
	else if (P.Type == TEXT("note")) OpenNote(TEXT("A note"), Str(P.Data, TEXT("text"))); else if (P.Type == TEXT("plan_table")) OpenPlans(); else if (P.Type == TEXT("stash")) OpenStash(); else if (P.Type == TEXT("bed")) Sleep(); else if (P.Type == TEXT("travel")) { if (bRaid) Toast(TEXT("The dead are at the wall. You can't leave now."), TEXT("warn")); else if (Home()) OpenTravel(); else if (Net->Guest()) Toast(TEXT("The host decides when to leave.")); else Travel(TEXT("homestead")); }
	else if (P.Type == TEXT("gate")) { if (bRaid) { Toast(TEXT("The dead are at the wall. The gate stays shut."), TEXT("warn")); return; } if (Net->Guest()) { Net->Ask(TEXT("gate")); return; } S().GateManual = Area->bGateShut ? 1 : 0; SetGate(false); }
	else if (P.Type == TEXT("wall_repair")) { const int32 Need = S().WallWood(P.Section), C = FMath::Min(Need, M->Pack.Count(TEXT("wood"))); if (C + S().Count(TEXT("wood")) <= 0) { Toast(TEXT("You need wood to repair the wall."), TEXT("warn")); return; } M->Pack.Take(TEXT("wood"), C); Play(TEXT("hammer")); if (Net->Guest()) { FJson Q = FDSNet::Msg(TEXT("repair")); Q->SetNumberField(TEXT("i"), P.Section); Q->SetNumberField(TEXT("n"), C); Net->AskRaw(Q); } else S().RepairWall(P.Section, C); }
	else if (P.Type == TEXT("rescue")) { if (Net->Guest()) Net->Ask(TEXT("rescue"), P.Id); else RescueAt(I, true); }
}
void ADSWorld::RescueAt(int32 I, bool bNote)
{
	const FDSSpot P = Area->Spots[I]; const FString Sid = Str(P.Data, TEXT("survivor")); const FJson D = Entry(TEXT("survivors"), Sid); Area->RemoveSpot(I); Net->SpotChanged(P.Id); Net->Dirty(); S().Rescue(Sid, Area->Id); Play(TEXT("pickup")); NearSpot = -1;
	if (S().Followers().Contains(Sid)) { ADSPerson* F = GetWorld()->SpawnActor<ADSPerson>(Area->Grid.Nearest(P.Pos), FRotator::ZeroRotator); F->Setup(EDSKind::Friend, Sid); F->Hold(S().HeldWeapon(Sid)); int32 K = 0; for (auto& X : People) K += X->Kind == EDSKind::Friend; F->Slot = FVector2D(-1.6, K ? 1.8 : -1.8); People.Add(F); }
	if (!bNote) return; const FJson T = Obj(D, TEXT("trait")); OpenNote(Str(D, TEXT("name")), Str(D, TEXT("bio")) + TEXT("\n\n") + Str(T, TEXT("name")) + TEXT(": ") + Str(T, TEXT("desc")));
}
void ADSWorld::BurnNest(int32 I)
{
	const FString Nest = Area->Spots[I].Id; const FVector At = Area->Spots[I].Pos; Spray(At + FVector(0, 0, 80), FVector::UpVector, FLinearColor(1, 0.4f, 0.08f), 30, true); Play(TEXT("burn"), &At); Shake = 0.4; Area->RemoveSpot(I); NearSpot = -1; Net->SpotChanged(Nest); S().DestroyNest(Area->Id, Nest); Net->Dirty();
}
void ADSWorld::DropBag(const FVector& At, const FDSStore& Items)
{
	auto& Bags = S().Area(Area->Id).Bags; FString Bag; do Bag = FString::Printf(TEXT("drop_%d"), ++Drops); while (Bags.Contains(Bag)); const FVector P = Area->Grid.Nearest(At);
	if (Bags.Num() >= 60) for (auto It = Bags.CreateIterator(); It; ++It) if (!It->Value.Items.All.ContainsByPredicate([](const FDSStack& X) { return X.Weapon(); })) { It.RemoveCurrent(); break; }          // the oldest scraps go
	Bags.Add(Bag, { ToData(P), Items }); Area->AddBag(P, Items, Bag); Net->BagAdded(Bag, P);
}
void ADSWorld::FellTree(int32 I, const FVector& From) { const FVector At = Area->Trees[I].Pos; if (Area->Trees[I].Fall >= 0) return; Area->Fell(I, At - From); Play(TEXT("tree_fall"), &At); FJson M = FDSNet::Msg(TEXT("fell")); M->SetStringField(TEXT("id"), Area->Trees[I].Key); M->SetNumberField(TEXT("x"), From.X); M->SetNumberField(TEXT("y"), From.Y); Net->Tell(M); }
bool ADSWorld::LootOpen(const FString& Id) const { return !LootId.IsEmpty() && LootId == Id && Menus.Any(); }
/** What stays behind in a container or bag once someone has looked through it. */
void ADSWorld::LeaveLoot(const FString& Id, const FDSStore& Items)
{
	const int32 I = Area ? Area->Spots.IndexOfByPredicate([&](const FDSSpot& P) { return P.Id == Id; }) : -1; if (I < 0) return; FDSSpot& P = Area->Spots[I]; P.Items = Items; const bool bBag = Str(P.Data, TEXT("kind")) == TEXT("bag") && Id.StartsWith(TEXT("drop_")); auto& Left = S().Area(Area->Id).Left;
	if (FDSBag* G = S().Area(Area->Id).Bags.Find(Id)) { if (Items.Num()) G->Items = Items; else S().Area(Area->Id).Bags.Remove(Id); } if (Items.Num()) { P.bHasItems = true; if (!bBag) Left.Add(Id, Items); } else { Left.Remove(Id); P.bHasItems = false; P.bUsed = true; if (bBag) Area->RemoveSpot(I); NearSpot = -1; } Net->SpotChanged(Id); Net->Dirty();
}

// ---------------------------------------------------------------- the task to point at
FVector ADSWorld::Through(const FVector& To) const
{
	if (!Home() || S().MaxWallHp() <= 0 || !Player) return To; const FVector Me = Player->GetActorLocation(), Gate = ToWorld(S().Wall.Gate);
	return S().Wall.Inside(ToData(Me)) != S().Wall.Inside(ToData(To)) && FVector::Dist2D(Me, Gate) > 250 ? Gate : To;          // round by the gate
}
/** The next thing to do for a task, and where. Follows what is actually in the way: the wood first, then the table. */
FDSGoal ADSWorld::GoalOf(const FString& Id) const
{
	FDSGoal G; const FDSQuest* Q = S().Quests.Find(Id); if (!Q || Q->bDone || !Area || !Player) return G; const FVector Mine = Player->GetActorLocation();
	auto Near = [&](TFunctionRef<bool(const FDSSpot&)> Is) { double Best = 1e18; for (const FDSSpot& P : Area->Spots) if (Is(P)) if (const double D = FVector::DistSquared2D(P.Pos, Mine); D < Best) { Best = D; G.At = P.Pos; G.bAt = true; } return G.bAt; };
	auto Kind = [&](const TCHAR* T) { return Near([&](const FDSSpot& P) { return P.Type == T; }); };
	auto Tree = [&] { double Best = 1e18; for (const FDSTree& T : Area->Trees) if (const double D = FVector::DistSquared2D(T.Pos, Mine); T.Fall < 0 && D < Best) { Best = D; G.At = T.Pos; G.bAt = true; } };
	auto Road = [&](const FString& To) { G.Text = Home() ? TEXT("Take the road to ") + Str(Entry(TEXT("areas"), To), TEXT("name"), To) : TEXT("Head back to the road"); Kind(TEXT("travel")); };
	const auto Ob = Objs(Entry(TEXT("quests"), Id), TEXT("objectives")); G.Quest = Id;
	for (int32 I = 0; I < Ob.Num(); ++I)
	{
		const FJson& O = Ob[I]; G.Need = int32(Num(O, TEXT("count"), 1)); G.Have = Q->Progress.IsValidIndex(I) ? Q->Progress[I] : 0; if (G.Have >= G.Need) continue;
		const FString T = Str(O, TEXT("type")), Here = Area->Id; FString Where = Str(O, TEXT("area")); G.Text = Str(O, TEXT("text"));
		if (T == TEXT("build"))
		{
			const FString B = Str(O, TEXT("building")); const FDSBuilding St = S().Buildings.FindRef(B); const FJson Next = S().LevelDef(B, St.Level + 1); const FString N = Str(Next, TEXT("name"), B);
			if (St.Target > St.Level) { G.Text = FString::Printf(TEXT("%s: about %d h to go"), *N, FMath::Max(1, FMath::CeilToInt32((St.Hours - St.Progress) / S().BuildSpeed()))); return G; }
			if (!Home()) { Road(TEXT("homestead")); return G; }
			for (const auto& C : Counts(Next, TEXT("cost"))) if (const int32 Has2 = S().Count(C.Key), Own = Me() ? Me()->Pack.Count(C.Key) : 0; Has2 < C.Value) { if (Has2 + Own >= C.Value) { G.Text = FString::Printf(TEXT("Put your %s in the stash"), *ItemName(C.Key).ToLower()); Kind(TEXT("stash")); return G; } G.Text = FString::Printf(TEXT("Gather %s for the %s"), *ItemName(C.Key).ToLower(), *N); G.Have = S().Count(C.Key); G.Need = C.Value; if (C.Key == TEXT("wood")) Tree(); else Kind(TEXT("travel")); return G; }
			Kind(TEXT("plan_table")); return G;
		}
		if (T == TEXT("recruit"))
		{
			const FString Who = Str(O, TEXT("survivor")); if (Near([&](const FDSSpot& P) { return P.Type == TEXT("rescue") && (Who.IsEmpty() || Str(P.Data, TEXT("survivor")) == Who); })) return G;
			Where = Str(Entry(TEXT("survivors"), Who), TEXT("recruit_area")); if (!Where.IsEmpty() && Where != Here) Road(Where); return G;
		}
		if (T == TEXT("reclaim_all")) { for (const FJson& A : List(TEXT("areas"))) if (Str(A, TEXT("kind")) == TEXT("district") && !S().Area(Str(A, TEXT("id"))).bReclaimed && S().AreaUnlocked(A)) { const FString D = Str(A, TEXT("id")); if (Where.IsEmpty() || D == Here) Where = D; } }
		if (T == TEXT("reclaim") && Where != Here && !Where.IsEmpty() && !S().AreaUnlocked(Entry(TEXT("areas"), Where))) return G;
		if (T == TEXT("reclaim") || T == TEXT("reclaim_all")) { if (Where == Here) Kind(TEXT("nest")); else if (!Where.IsEmpty()) Road(Where); return G; }
		if (T == TEXT("visit")) { if (Where != Here) Road(Where); return G; }
		if (T.StartsWith(TEXT("stash"))) { if (!Home()) return G; if (Str(O, TEXT("item")) == TEXT("firewood") || Str(O, TEXT("item")) == TEXT("wood")) Tree(); else Kind(TEXT("stash")); return G; }
		return G;
	}
	return FDSGoal();
}
FDSGoal ADSWorld::Goal() const
{
	if (FDSGoal T = GoalOf(S().Tracked); !T.Text.IsEmpty()) return T; FDSGoal Best; int32 Score = 99, Order = 0;
	for (const auto& Q : S().Quests) if (!Q.Value.bDone) { const FDSGoal G = GoalOf(Q.Key); if (G.Text.IsEmpty()) continue; const int32 N = (G.bAt ? 0 : 2) + (Flag(Entry(TEXT("quests"), Q.Key), TEXT("main")) ? 3 : 0) + FMath::Min(Order++, 2); if (N < Score) { Score = N; Best = G; } }
	return Best;
}

// ---------------------------------------------------------------- every frame
void ADSWorld::Tick(float Dt) { Super::Tick(Dt); APlayerController* PC = GetWorld()->GetFirstPlayerController(); if (Script) { Script->Tick(*this, Dt); return; } In.Poll(PC, Dt); if (!In.bScripted) Step(FMath::Min(Dt, 0.05f)); }
void ADSWorld::Step(float Dt)
{
	if (Player && !Player->bGone && !bTitle) { S().Where = ToData(Player->GetActorLocation()); S().bWhere = true; } Net->Tick(Dt); Now += Dt; FadeIn = FMath::Max(0.f, FadeIn - Dt * 1.2f); HitFlash = FMath::Max(0.f, HitFlash - Dt * 2); Toasts.RemoveAll([this](const FDSToast& T) { return T.Until < Now; }); const bool bWas = Menus.Any(); ON_SCOPE_EXIT { if (Layer) Layer->Sync(*this); };
	if (bTitle && Now > 2) { static bool bOnce = false; if (!bOnce) { bOnce = true; FDSUpdate::Get().ReachedTitle(); if (!Script || FParse::Param(FCommandLine::Get(), TEXT("TryUpdate"))) FDSUpdate::Get().Start(Game->Opt.bUpdate); } }
	if (!PendingArea.IsEmpty()) { const FString A = PendingArea; PendingArea.Empty(); Travel(A); }
	if (In.bPadLost && !bWas && !bTitle) OpenPause();
	if (bWas) { Menus.Run(); if (Menus.bStale && !(Layer && Layer->Pressed())) Menus.Refresh(); In.SwallowAll(); }
	else if (!bTitle && Player && !Player->bGone) { if (In.Hit(EDS::Pause)) OpenPause(); else if (In.Hit(EDS::Pack)) OpenPack(); else if (In.Hit(EDS::Journal)) OpenJournal(); if (Menus.Any()) In.SwallowAll(); }
	const bool bOn = Net->On(), bGuest = Net->Guest(), bStop = !bOn && (Menus.Any() || bWas); for (auto& P : People) P->Freeze(bStop);
	if (!bStop && !bTitle && Player && Area)
	{
		StepWorld(Dt); if (Player && Player->bGone && bOn && DeadT > 0) while (Menus.Any()) Menus.Close();
		if (!Menus.Any() && Player) { if (Player->bGone) { if (DeadT > 0 && (DeadT -= Dt) <= 0) OpenDeath(); } else if (!bWas) StepPlayer(Dt); } else if (bOn && Player && !Player->bGone) { Player->Cooldown -= Dt; Player->Move(FVector2D::ZeroVector, 0, Dt, Area); Player->Animate(Dt, false); StepNeeds(Dt); }
		if (bOn || !Menus.Any()) for (ADSPerson* P : TArray<ADSPerson*>(ObjectPtrDecay(People))) { if (!IsValid(P)) continue; if (P->bGone) { P->DeadFor += Dt; P->Fall(); continue; } if (P->bRemote) Net->StepRemote(P, Dt); else if (P->Kind == EDSKind::Friend) StepFriend(P, Dt); else if (P->Kind == EDSKind::Dead) StepDead(P, Dt); }
		if (!bGuest) for (int32 I = 0; I < People.Num(); ++I) for (int32 K = I + 1; K < People.Num(); ++K)       // nobody stands inside anybody
		{ ADSPerson *A = People[I], *B = People[K]; if (A->bGone || B->bGone) continue; const FVector2D D = Flat(A->GetActorLocation() - B->GetActorLocation()); const double R = 32 * (A->Size + B->Size), L = D.Size(); if (L > R) continue; const FVector Pu((L > 1 ? D / L : FVector2D(1, 0)) * (R - L) * 0.3, 0); if (A != Player && !A->bRemote && Area->Grid.Open(A->GetActorLocation() + Pu)) A->SetActorLocation(A->GetActorLocation() + Pu); if (B != Player && !B->bRemote && Area->Grid.Open(B->GetActorLocation() - Pu)) B->SetActorLocation(B->GetActorLocation() - Pu); }
		for (int32 I = People.Num() - 1; I >= 0; --I) if (ADSPerson* P = People[I]; P != Player && Player && (P->bLeft || (P->bGone && P->DeadFor > 1 && BodyDue(P)) || (P->bLeaving && D2(P->GetActorLocation(), Player->GetActorLocation()) > 38))) { P->Destroy(); People.RemoveAt(I); }
	}
	if (Guide) { Guide->Tick(Dt); if (Guide->bOver) Guide.Reset(); }
	StepSound(Dt); StepVoice(); StepBits(Dt); StepCamera(Dt); StepSky(Dt, false); if (Area) Area->Tick2(Dt, Camera->GetActorLocation(), Player ? Player->GetActorLocation() : FVector(0, 0, -5000), float(S().Daylight()));
}
/** The dead stay where they fell. Old ones go when nobody is looking, sooner when there are many. */
bool ADSWorld::BodyDue(const ADSPerson* P) const
{
	int32 Older = 0, All = 0; for (const auto& X : People) if (X->bGone && X != Player) { ++All; Older += X->DeadFor > P->DeadFor; } if (P->DeadFor < 150 && !(All > 36 && Older < All - 36)) return false;
	return !P->Body->WasRecentlyRendered(0.5f) || P->DeadFor > 900;
}
void ADSWorld::StepPlayer(float Dt)
{
	FDSSurvivor* M = Me(); const FJson W = Weapon(Player->Weapon); const bool bGun = Has(W, TEXT("ammo")); Player->Cooldown -= Dt; SafeT -= Dt; if (ReloadT > 0 && (ReloadT -= Dt) <= 0) FinishReload(); if (Player->MeleeAt > 0 && (Player->MeleeAt -= Dt) <= 0) MeleeLands();
	const FRotator View(0, Yaw, 0); FVector Dir = View.RotateVector(FVector(In.Move.Y, In.Move.X, 0)); const double Push = FMath::Min(1.0, In.Move.Size()); Dir = Dir.GetSafeNormal2D();
	double Sp = WalkSpeed * Num(Player->Data, TEXT("speed"), 1) * Num(S().Season(), TEXT("move_mult"), 1) * (M->Fatigue > 80 ? 0.82 : 1) * (M->Warmth < 20 ? 0.85 : 1) * (M->Hp < S().MaxHp(Player->Id) * 0.25 ? 0.85 : 1); const bool bAim = In.Down(EDS::Aim) && bGun; if (Player->MeleeAt > 0) Sp *= 0.45;
	if (In.Hit(EDS::Sprint)) bRun = !bRun; StillT = Push < 0.2 ? StillT + Dt : 0; if (StillT > 0.6 || Stamina <= 5) bRun = false; const double Vig = S().Vigor(Player->Id), MaxSt = Num(Player->Data, TEXT("stamina"), 100) * Vig; Sp *= 0.8 + 0.2 * Vig;
	if ((bRun || In.Down(EDS::SprintHold)) && Push > 0.2 && Stamina > 5 && !bAim) { Sp *= 1.6; Stamina -= Dt * 14 * TraitOf(Player->Id, TEXT("sprint_cost_mult")); } else if ((WindT -= Dt) <= 0) Stamina = FMath::Min(MaxSt, Stamina + Dt * (M->Fatigue < 80 ? 18 : 8)); if (bAim) Sp *= 0.55;
	if (SearchT >= 0)
	{
		const FDSSpot* P = Area->Spots.IsValidIndex(SearchSpot) ? &Area->Spots[SearchSpot] : nullptr;
		if (!P || Push > 0.5 || (bHoldSearch && !In.Down(EDS::Interact)) || FVector::Dist2D(P->Pos, Player->GetActorLocation()) > P->Radius + 50) CancelSearch();
		else { Sp = 0; if (bHoldSearch && (SearchFx -= Dt) <= 0) { SearchFx = 0.4; Spray(P->Pos + FVector(Rnd(-80, 80), Rnd(-80, 80), 50), FVector::UpVector, FLinearColor(1, 0.45f, 0.1f), 4, true); } if ((SearchT += Dt) >= SearchLen) { FinishSearch(); if (Menus.Any()) return; } }
	}
	if (DodgeT > 0) { DodgeT -= Dt; Player->Move(Flat(DodgeDir), 10, Dt, Area); }
	else { Player->Move(Flat(Dir), Push < 0.2 ? 0 : Sp * FMath::Max(Push, 0.45), Dt, Area); if (In.Hit(EDS::Dodge) && Stamina >= 20) { Stamina -= 20; DodgeT = 0.22; SafeT = 0.3; DodgeDir = Push > 0.1 ? Dir : Player->GetActorForwardVector(); Player->StopSwing(); Player->Dash(); Play(TEXT("swing"), nullptr, 0.6f); CancelSearch(); } }
	if (In.Aim.Size() > 0.3) AimDir = View.RotateVector(FVector(In.Aim.Y, In.Aim.X, 0)).GetSafeNormal2D();
	else if (!In.bPad && !In.bScripted) { APlayerController* PC = GetWorld()->GetFirstPlayerController(); FVector O, D; if (PC && PC->DeprojectScreenPositionToWorld(In.Mouse.X, In.Mouse.Y, O, D) && D.Z < -0.01) { const FVector G = O + D * ((110 - O.Z) / D.Z) - Player->GetActorLocation(); if (G.Size2D() > 30) AimDir = G.GetSafeNormal2D(); } }
	else if (Push > 0.2) AimDir = Dir;
	if ((In.bPad || In.bScripted) && Game->Opt.bAssist && (In.Down(EDS::Attack) || In.Down(EDS::Aim))) if (const FVector A = Assist(AimDir, bGun ? 14 : 30, Num(W, TEXT("range"), 2) + 1); !A.IsZero()) AimDir = FMath::Lerp(AimDir, A, 0.6).GetSafeNormal2D();
	const bool bFight = In.Down(EDS::Attack) || bAim || Player->Cooldown > -0.4 || In.Aim.Size() > 0.3 || (!In.bPad && Push < 0.2); if (DodgeT <= 0) Player->Face(bFight || Push < 0.2 ? AimDir : Dir, Dt, 16);
	if (In.Down(EDS::Attack) && Player->Cooldown <= 0 && ReloadT <= 0 && SearchT < 0 && DodgeT <= 0) { if (bGun) Shoot(); else Swing(); }
	if (In.Hit(EDS::Reload)) StartReload(); if (In.Hit(EDS::Next)) Cycle(1); if (In.Hit(EDS::Prev)) Cycle(-1); if (In.Hit(EDS::Torch)) { Player->bLight = !Player->bLight; Player->Torch->SetVisibility(Player->bLight); Play(TEXT("click")); } if (In.Hit(EDS::Quick)) QuickUse();
	if (In.Hit(EDS::ZoomIn)) Dist = FMath::Clamp(Dist - 3, 9.0, 33.0); if (In.Hit(EDS::ZoomOut)) Dist = FMath::Clamp(Dist + 3, 9.0, 33.0);
	NearSpot = -1; double Bd = 1e9; for (int32 I = 0; I < Area->Spots.Num(); ++I) { const FDSSpot& P = Area->Spots[I]; const double D = FVector::Dist2D(P.Pos, Player->GetActorLocation()); if (const double Rank = D + (P.Id.StartsWith(TEXT("drop_")) ? 1000 : 0); D < P.Radius && Rank < Bd && !(P.bUsed && P.Type == TEXT("container"))) { Bd = Rank; NearSpot = I; } }
	if (In.Hit(EDS::Interact)) { if (SearchT >= 0) CancelSearch(); else if (NearSpot >= 0) { Use(NearSpot); if (Menus.Any()) { In.SwallowAll(); return; } if (!Player) return; } }
	if (Player->Vel.Size() > 0.5 && (StepT -= Dt * Player->Vel.Size()) <= 0) { StepT = 1.6; Play(TEXT("step"), nullptr, 0.5f); Noise(Player->GetActorLocation(), Sp > 5.5 ? 5 : 2); }
	Player->Lantern->SetIntensity(float((1 - S().Daylight()) * 5)); Player->Animate(Dt, bAim || (bGun && Player->Cooldown > -1.5 && In.Down(EDS::Attack)));
	StepNeeds(Dt);
}
void ADSWorld::StepNeeds(float Dt)
{
	FDSSurvivor* M = Me(); if (!M) return;
	if ((NeedsT += Dt) >= 1) { bNearFire = false; for (const FDSHeat& Hh : Area->Heat) if (FVector::Dist2D(Hh.Pos, Player->GetActorLocation()) < Hh.Radius && !(Hh.bHearth && S().Count(TEXT("firewood")) <= 0)) bNearFire = true; const auto& C = List(TEXT("calendar")); S().TickNeeds(Player->Id, NeedsT * Num(C.Num() ? C[0] : nullptr, TEXT("minutes_per_real_second"), 2) / 60, bNearFire); NeedsT = 0; if (M->Hp <= 0 && M->bAlive) { Player->Die(Player->GetActorForwardVector()); LoseGear(Player); S().Died(Player->Id); DeadT = 2.5; Net->Ask(TEXT("died")); } }
}
bool ADSWorld::Reach(const ADSPerson* A, const ADSPerson* B) const { FHitResult Hit; return A && B && !GetWorld()->LineTraceSingleByObjectType(Hit, A->GetActorLocation() + FVector(0, 0, 110), B->GetActorLocation() + FVector(0, 0, 110), FCollisionObjectQueryParams(ECC_WorldStatic)); }
bool ADSWorld::WalkTo(ADSPerson* P, const FVector& To, double Speed, float Dt)
{
	const FVector A = P->GetActorLocation(); FVector Next = To; P->PathT -= Dt; const bool bPlayer = Player && FVector::Dist2D(To, Player->GetActorLocation()) < 60;
	if (Area->Grid.Sees(A, To)) P->Path.Reset(); else if (bPlayer) { P->Path.Reset(); if (!bFlowOk || !Area->Grid.Next(A, Next)) { P->Move(FVector2D::ZeroVector, 0, Dt, Area); return false; } }
	else { if (P->PathT <= 0 || FVector::Dist2D(P->PathTo, To) > 200) { P->PathT = Rnd(0.8, 1.4); P->PathTo = To; if (!Area->Grid.Path(A, To, P->Path)) { P->Path.Reset(); P->PathT = 2.5; P->Move(FVector2D::ZeroVector, 0, Dt, Area); return false; } } while (P->Path.Num() > 1 && (FVector::Dist2D(P->Path[0], A) < 45 || Area->Grid.Sees(A, P->Path[1]))) P->Path.RemoveAt(0); if (P->Path.Num()) Next = P->Path[0]; else { P->Move(FVector2D::ZeroVector, 0, Dt, Area); return false; } }
	FVector D = (Next - A).GetSafeNormal2D(); if (P->Stuck > 0.6) D = D.RotateAngleAxis(P->GetUniqueID() % 2 ? 60 : -60, FVector::UpVector); P->Face(D, Dt, 8); P->Move(Flat(D), Speed, Dt, Area); return true;
}
void ADSWorld::StepFriend(ADSPerson* P, float Dt)
{
	const FDSSurvivor* M = S().Roster.Find(P->Id); if (!M || !Player) return; if (M->Job != TEXT("expedition")) { P->Destroy(); People.Remove(P); return; }
	P->Hold(S().HeldWeapon(P->Id)); const FJson W = Weapon(P->Weapon); const bool bGun = Has(W, TEXT("ammo")); P->Cooldown -= Dt; ADSPerson* T = nullptr; double Td = bGun ? 12 : 7; for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const double D = D2(Z->GetActorLocation(), P->GetActorLocation()); D < Td && Reach(P, Z)) { Td = D; T = Z; }
	const double Sp = WalkSpeed * Num(P->Data, TEXT("speed"), 1), Range = Num(W, TEXT("range"), 1.8) * (bGun ? 0.7 : 1); P->Lantern->SetIntensity(float((1 - S().Daylight()) * 3));
	if (T)
	{
		const FVector To = T->GetActorLocation() - P->GetActorLocation(); if (Td > Range) WalkTo(P, T->GetActorLocation(), Sp, Dt); else { P->Move(FVector2D::ZeroVector, 0, Dt, Area); P->Face(To, Dt, 14); }
		if (Td <= Range + 0.3 && P->Cooldown <= 0) { const double A = Affinity(P->Id, W); if (bGun) { P->Cooldown = 1.6 / Num(W, TEXT("rate"), 1); P->Fire(); Tracer(P->Hand(), T->Chest()); const FVector At = P->GetActorLocation(); Play(TEXT("gunshot"), &At); Noise(At, Num(W, TEXT("noise"), 25)); Hurt(T, Num(W, TEXT("damage"), 30) * A * 0.8 * FMath::Max(1.0, Num(W, TEXT("pellets"), 1) * 0.6), To, 1); } else { P->Cooldown = 1.1 / Num(W, TEXT("rate"), 1.4); P->Swing(0.5f); P->Target = T; P->MeleeAt = 0.18; } }
	}
	else { const FVector G = Player->GetActorLocation() + FRotator(0, Player->GetActorRotation().Yaw, 0).RotateVector(FVector(P->Slot * 100, 0)), Goal = Area->Grid.Nearest(G); const double D = D2(Goal, P->GetActorLocation()); if (D2(P->GetActorLocation(), Player->GetActorLocation()) > 30) P->SetActorLocation(Goal); else if (D > 1) WalkTo(P, Goal, Sp * (D > 6 ? 1.4 : 1), Dt); else P->Move(FVector2D::ZeroVector, 0, Dt, Area); }
	if (P->MeleeAt > 0 && (P->MeleeAt -= Dt) <= 0) if (ADSPerson* X = P->Target.Get(); X && D2(X->GetActorLocation(), P->GetActorLocation()) < Num(W, TEXT("range"), 1.8) + 0.6) { const FVector At = X->GetActorLocation(); Hurt(X, Num(W, TEXT("damage"), 10) * Affinity(P->Id, W) * (1 + 0.08 * SkillOf(P->Id, TEXT("melee"))), At - P->GetActorLocation(), Num(W, TEXT("knockback"), 1)); Play(TEXT("hit"), &At); }
	P->Animate(Dt, bGun && T != nullptr);
}
/** Where to walk to get there; false when the wall is in the way. Only a horde uses breaches. */
bool ADSWorld::Route(const ADSPerson* Z, const FVector& To, FVector& Out) const
{
	Out = To; if (!WallUp()) return true; const FDSWallLine& W = S().Wall; const FVector2D F = ToData(Z->GetActorLocation()); const bool bIn = W.Inside(F); if (bIn || bIn == W.Inside(ToData(To))) return true; if (!Z->bRaid) return false; if (!Area->bGateShut) return true;
	int32 Best = -1; double Bd = 1e9; for (int32 I = 0; I < W.Sections.Num(); ++I) if (S().Broken(I)) if (const double D = FVector2D::Distance(F, W.SectionPoint(I)); D < Bd) { Bd = D; Best = I; }
	if (Best < 0) return false; const FVector2D P = W.SectionPoint(Best), O = W.Outward(Best); Out = Bd > 2.6 ? ToWorld(P + O * 2) : ToWorld(P - O * 3); return true;
}
FVector ADSWorld::RaidGoal(const ADSPerson* Z) const { const FVector C = Area->Grid.Nearest(ToWorld(S().Wall.Center), 20); FVector V; return Route(Z, C, V) || Z->RaidSpot.IsZero() ? C : Z->RaidSpot; }
void ADSWorld::TryWall(ADSPerson* Z)
{
	if (!Z->bRaid || !bRaid || Z->Cooldown > 0 || !WallUp()) return; const FVector2D P = ToData(Z->GetActorLocation()); if (S().Wall.Inside(P) || S().Wall.Distance(P) > 2.6 || (Z->Stuck < 0.8 && D2(Z->GetActorLocation(), Z->RaidSpot) > 1.6)) return;
	Z->Cooldown = 1 / FMath::Max(0.2, Num(Z->Data, TEXT("attack_rate"), 0.8)); Z->Swing(0.6f); const FVector At = Z->GetActorLocation(); Play(TEXT("wall_hit"), &At); S().DamageWall(S().Wall.SectionAt(P), Num(Z->Data, TEXT("damage"), 10) * 0.8 / FMath::Max(1.0, S().MaxWallHp() * 6) * Pressure, Pressure > 1);
}
void ADSWorld::StepDead(ADSPerson* Z, float Dt)
{
	const FJson D = Z->Data, B = Entry(TEXT("behaviors"), Str(D, TEXT("behavior"))); const FVector P = Z->GetActorLocation(); const bool bNight = S().IsNight(); Z->T += Dt; Z->Cooldown -= Dt; Z->SpecialCd -= Dt; if ((Z->GroanT -= Dt) <= 0) { Z->GroanT = Rnd(5, 14); Play(TEXT("groan"), &P, 0.7f); }
	const double Sp = Num(D, TEXT("speed"), 1.7) * (bNight ? Num(D, TEXT("night_speed_mult"), 1.3) : 1) * Num(S().Season(), TEXT("move_mult"), 1), Rate = FMath::Max(0.2, Num(D, TEXT("attack_rate"), 0.8)), Range = Num(D, TEXT("attack_range"), 1.3); FVector Way;
	if ((Z->PlanT -= Dt) <= 0 && Z->Mind != EDSMind::Special)
	{
		Z->PlanT = 0.15; ADSPerson* Best = nullptr; double Bd = 1e9; const double Sight = Num(D, TEXT("sight"), 12) * (bNight ? 0.75 : 1), Ambush = Num(B, TEXT("ambush_range"));
		if (!Z->bLeaving) for (auto& X : People) if (X->Kind != EDSKind::Dead && !X->bGone) { const double L = D2(X->GetActorLocation(), P), See = Ambush > 0 && Z->Mind == EDSMind::Idle ? Ambush : Sight * (X->bLight ? 1.4 : 1); if (L < See && L < Bd && Route(Z, X->GetActorLocation(), Way)) { Bd = L; Best = X; } }
		if (Best) { if (Z->Target != Best && Z->Mind != EDSMind::Chase) Play(TEXT("groan"), &P); Z->Target = Best; Z->Lost = 0; if (Z->Mind != EDSMind::Attack) Z->Mind = EDSMind::Chase; }
		else if (Z->Mind == EDSMind::Chase) { Z->Lost += 0.15; ADSPerson* X = Z->Target.Get(); if (Z->Lost > Num(B, TEXT("give_up_time"), 8) || !X || X->bGone || !Route(Z, X->GetActorLocation(), Way)) { Z->Mind = EDSMind::Wander; Z->Target.Reset(); Z->Goal = P; Z->T = 0; } }
		if (Z->Mind <= EDSMind::Wander && Flag(B, TEXT("investigate"), true) && !Z->bLeaving) { double Sc = 0; for (const FDSNoise& N : Noises) if (const double V = N.Radius * Num(D, TEXT("hearing"), 1) - D2(N.Pos, P); N.Until > Now && V > Sc) { Sc = V; Z->Goal = Area->Grid.Nearest(N.Pos); Z->Mind = EDSMind::Investigate; Z->T = 0; } }
		if (Z->bLeaving && Z->Mind <= EDSMind::Investigate) { const FVector C = ToWorld(S().Wall.Center); Z->Mind = EDSMind::Wander; Z->Goal = Area->Grid.Nearest(C + (P - C).GetSafeNormal2D() * 5000, 20); Z->T = 0; }
		if (Z->bRaid && Z->Mind <= EDSMind::Investigate) { Z->Mind = EDSMind::Investigate; Z->Goal = RaidGoal(Z); }
	}
	auto Stand = [&] { Z->Move(FVector2D::ZeroVector, 0, Dt, Area); };
	auto Go = [&](const FVector& To, double V) { if (!Route(Z, To, Way)) { Z->BlockedT += Dt; if (Z->bRaid && !Z->RaidSpot.IsZero()) { WalkTo(Z, Z->RaidSpot, V, Dt); return; } Stand(); if (Z->BlockedT > 1.2) { Z->BlockedT = 0; Z->Target.Reset(); const FVector C = ToWorld(S().Wall.Center); Z->Goal = Z->Home = Area->Grid.Nearest(P + (P - C).GetSafeNormal2D().RotateAngleAxis(Rnd(-45, 45), FVector::UpVector) * 1000, 20); Z->Mind = EDSMind::Wander; Z->T = 0; } return; } Z->BlockedT = 0; WalkTo(Z, Way, V, Dt); };
	switch (Z->Mind)
	{
	case EDSMind::Idle: Stand(); if (Z->T > 5 && Num(B, TEXT("wander_radius"), 8) > 0) { Z->Mind = EDSMind::Wander; Z->T = Rnd(0, 2); const double A = Rnd(0, 2 * PI); Z->Goal = Area->Grid.Nearest(Z->Home + FVector(FMath::Cos(A), FMath::Sin(A), 0) * FMath::FRand() * Num(B, TEXT("wander_radius"), 8) * 100); } break;
	case EDSMind::Wander: Go(Z->Goal, Sp * (Z->bLeaving ? 0.8 : 0.45)); if (!Z->bLeaving && (D2(Z->Goal, P) < 1.2 || Z->T > 10)) { Z->Mind = EDSMind::Idle; Z->T = Rnd(0, 3); } break;
	case EDSMind::Investigate: Go(Z->Goal, Sp * 0.8); if (!Z->bRaid && (D2(Z->Goal, P) < 2 || Z->T > 20)) { Z->Mind = EDSMind::Wander; Z->Home = Z->Goal = P; Z->T = 0; } TryWall(Z); break;
	case EDSMind::Chase:
	{
		ADSPerson* X = Z->Target.Get(); if (!X || X->bGone) { Z->Mind = EDSMind::Wander; Z->Goal = P; Z->T = 0; Stand(); break; } const double L = D2(X->GetActorLocation(), P); const bool bNear = L < 8 && Reach(Z, X);
		if (L <= Range + 0.2 && bNear && Z->Cooldown <= 0) { Z->Mind = EDSMind::Attack; Z->T = 0; Z->Swing(float(0.6 / FMath::Max(0.4, Rate)) + 0.25f); Stand(); break; }
		const bool bLunge = Flag(B, TEXT("lunge")), bCharge = Flag(B, TEXT("charge")); if (bNear && Z->SpecialCd <= 0 && ((bLunge && L < Num(B, TEXT("lunge_range"), 4) && L > 1.5) || (bCharge && L < Num(B, TEXT("charge_range"), 7) && L > 3))) { Z->Mind = EDSMind::Special; Z->SpecialT = bLunge ? 0.35 : 0.8; Z->SpecialCd = Num(B, bLunge ? TEXT("lunge_cooldown") : TEXT("charge_cooldown"), 4); Z->Rush = Flat(X->GetActorLocation() - P).GetSafeNormal() * Num(B, bLunge ? TEXT("lunge_speed") : TEXT("charge_speed"), 8); Play(TEXT("groan"), &P); break; }
		if (L > Range * 0.75) Go(X->GetActorLocation(), Sp); else { Stand(); Z->Face(X->GetActorLocation() - P, Dt); } TryWall(Z); break;
	}
	case EDSMind::Attack: { ADSPerson* X = Z->Target.Get(); Stand(); if (X) Z->Face(X->GetActorLocation() - P, Dt); if (Z->T >= 0.35 && Z->Cooldown <= 0) { Z->Cooldown = 1 / Rate; if (X && !X->bGone && D2(X->GetActorLocation(), P) <= Range + 0.6 && Reach(Z, X)) HurtPerson(X, Num(D, TEXT("damage"), 10) * (1 + 0.03 * S().Day), P); } if (Z->T > 0.7) Z->Mind = EDSMind::Chase; break; }
	case EDSMind::Special: { const FVector2D V = Z->Rush; Z->Move(V.GetSafeNormal(), V.Size(), Dt, Area); ADSPerson* X = Z->Target.Get(); const bool bCharge = Flag(B, TEXT("charge")); if ((Z->SpecialT -= Dt) <= 0) Z->Mind = EDSMind::Chase; else if (X && !X->bGone && Z->Cooldown <= 0 && D2(X->GetActorLocation(), P) < 1.4 && Reach(Z, X)) { Z->Cooldown = 1.2; HurtPerson(X, Num(D, TEXT("damage"), 10) * (bCharge ? 1.5 : 1) * (1 + 0.03 * S().Day), P); if (bCharge) X->Knock = V.GetSafeNormal() * 8; } break; }
	}
	if (!Z->bRaid && WallUp() && !S().Wall.Inside(ToData(P)) && S().Wall.Inside(ToData(Z->GetActorLocation()))) Z->SetActorLocation(P);          // the ordinary dead never get in
	Z->Animate(Dt, false);
}
FVector ADSWorld::Offscreen(double A, double B) const { const FVector2D Hs = Area->HalfSize() * 100; for (int32 I = 0; I < 14; ++I) { const double T = Rnd(0, 2 * PI); const FVector P = Player->GetActorLocation() + FVector(FMath::Cos(T), FMath::Sin(T), 0) * Rnd(A, B) * 100; if (FMath::Abs(P.X) < Hs.Y - 200 && FMath::Abs(P.Y) < Hs.X - 200) return P; } return FVector::ZeroVector; }
void ADSWorld::StepWorld(float Dt)
{
	if (Net->Guest()) return;          // the host keeps the clock
	const auto& C = List(TEXT("calendar")); S().Advance(Guide ? 0 : Dt * Num(C.Num() ? C[0] : nullptr, TEXT("minutes_per_real_second"), 2)); if ((Menus.Any() && !Net->On()) || !Player) return; Noises.RemoveAll([this](const FDSNoise& N) { return N.Until < Now; });
	if ((FlowT -= Dt) <= 0) { FlowT = 0.3; if (Alive() > 0) { Area->Grid.Flow(Player->GetActorLocation()); bFlowOk = true; } } const bool bNight = S().IsNight();
	if (!Home())
	{
		const FJson N = Obj(AreaDef(), TEXT("night_spawns")); if (bNight && N && (SpawnT -= Dt) <= 0) { SpawnT = Num(N, TEXT("interval"), 8) * (S().Area(Area->Id).bReclaimed ? 2 : 1); if (Alive() < int32(Num(N, TEXT("max_alive"), 30))) if (const FVector P = Offscreen(26, 36); !P.IsZero()) if (ADSPerson* Z = Spawn(S().Weighted(Obj(N, TEXT("types"))), P)) { Z->Mind = EDSMind::Investigate; Z->Goal = Player->GetActorLocation(); Z->T = 0; } }
		if (S().NestsActive(Area->Id)) for (const FDSSpot& P : TArray<FDSSpot>(Area->Spots)) if (P.Type == TEXT("nest") && People.ContainsByPredicate([&](const auto& X) { return X && !X->bGone && (X == Player || X->bRemote) && X->Kind != EDSKind::Dead && D2(P.Pos, X->GetActorLocation()) < 35; })) { double& T = NestT.FindOrAdd(P.Id, 5); if ((T -= Dt) > 0) continue; T = Num(P.Data, TEXT("interval"), 20) * (bNight ? 0.6 : 1); if (Alive() < 40) if (ADSPerson* Z = Spawn(S().Weighted(Obj(P.Data, TEXT("spawn"))), P.Pos + FVector(Rnd(-200, 200), Rnd(-200, 200), 0))) { Z->Mind = EDSMind::Investigate; Z->Goal = Player->GetActorLocation(); Z->T = 0; } }
	}
	if (!bRaid) return;
	if (RaidLeft > 0 && (RaidT -= Dt) <= 0)
	{
		RaidT = 22; const int32 Wave = FMath::Min(RaidLeft, FMath::RandRange(3, 6)); RaidLeft -= Wave; const FJson N = Obj(AreaDef(), TEXT("night_raid")); const double A0 = Rnd(0, 2 * PI); const FDSWallLine& W = S().Wall;
		for (int32 I = 0; I < Wave; ++I)
		{
			const double A = A0 + Rnd(-0.5, 0.5); const FVector P = ToWorld(W.Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Num(N, TEXT("radius"), 44)); ADSPerson* Z = Spawn(S().Weighted(Obj(N, TEXT("types"))), P, true); if (!Z || !WallUp()) continue;
			TArray<TPair<double, int32>> Near; for (int32 K = 0; K < W.Sections.Num(); ++K) Near.Emplace(FVector2D::Distance(ToData(P), W.SectionPoint(K)), K); Near.Sort([](const auto& X, const auto& Y) { return X.Key < Y.Key; }); const int32 K = Near[FMath::RandRange(0, FMath::Min(2, Near.Num() - 1))].Value; Z->RaidSpot = Area->Grid.Nearest(ToWorld(W.SectionPoint(K, Rnd(0.25, 0.75)) + W.Outward(K) * 1.3), 8);
		}
		Toast(TEXT("The dead are at the walls!"), TEXT("danger")); Play(TEXT("bell"), &CamAt); if (Net->Hosting()) { FJson M = FDSNet::Msg(TEXT("toast")); M->SetStringField(TEXT("t"), TEXT("The dead are at the walls!")); M->SetStringField(TEXT("k"), TEXT("danger")); Net->Tell(M); }
	}
	const int32 Guards = FMath::Min(S().CountJob(TEXT("guard")), int32(S().Bonus(TEXT("guard_slots"))));
	if (Guards > 0 && (GuardT -= Dt) <= 0) { GuardT = 4.0 / Guards; for (const FJson& P : Objs(AreaDef(), TEXT("plots"))) if (Str(P, TEXT("building")) == TEXT("watchtower")) { const FVector T = ToWorld(Vec2(P, TEXT("pos")), 6); ADSPerson* Best = nullptr; double Bd = 40; for (auto& Z : People) if (Z->Kind == EDSKind::Dead && !Z->bGone) if (const double D = D2(Z->GetActorLocation(), T); D < Bd) { Bd = D; Best = Z; } if (Best) { Tracer(T, Best->Chest()); Play(TEXT("rifle"), &T); Hurt(Best, 45, Best->GetActorLocation() - T, 1.5); } } }
	if (RaidLeft <= 0 && Alive(true) == 0) { bRaid = S().bRaidOn = false; S().bRaidFought = true; Banner(TEXT("THE WALLS HELD"), TEXT("The raid is broken. Rest while you can."), 5); SetGate(false); Game->Save(TEXT("auto")); }
}

// ---------------------------------------------------------------- looks
void ADSWorld::Spray(const FVector& P, const FVector& Dir, FLinearColor C, int32 N, bool bGlow)
{
	for (int32 I = 0; I < Bits.Num() && N > 0; ++I) if (Bits[I].Life <= 0) { FDSBit& B = Bits[I]; --N; B.Life = B.Max = Rnd(0.25, bGlow ? 0.4 : 0.7); B.bFalls = true; B.Vel = (Dir.GetSafeNormal() + FMath::VRand() * 0.7) * Rnd(120, 420) + FVector(0, 0, 120); B.C->SetWorldLocationAndRotation(P, FRotator::ZeroRotator); B.C->SetWorldScale3D(FVector(Rnd(0.03, bGlow ? 0.05 : 0.09))); BitMats[I]->SetVectorParameterValue(TEXT("Color"), C); BitMats[I]->SetScalarParameterValue(TEXT("Glow"), bGlow ? 25 : 0); BitMats[I]->SetScalarParameterValue(TEXT("Rough"), 0.25f); B.C->SetVisibility(true); }
}
void ADSWorld::Tracer(const FVector& A, const FVector& E) { for (int32 I = 0; I < Bits.Num(); ++I) if (Bits[I].Life <= 0) { FDSBit& B = Bits[I]; B.Life = B.Max = 0.07; B.bFalls = false; B.Vel = FVector::ZeroVector; B.C->SetWorldLocationAndRotation((A + E) / 2, (E - A).Rotation()); B.C->SetWorldScale3D(FVector((E - A).Size() / 100, 0.015, 0.015)); BitMats[I]->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, 0.75f, 0.4f)); BitMats[I]->SetScalarParameterValue(TEXT("Glow"), 12); B.C->SetVisibility(true); return; } }
void ADSWorld::StepBits(float Dt) { for (FDSBit& B : Bits) if (B.Life > 0) { if ((B.Life -= Dt) <= 0) { B.C->SetVisibility(false); continue; } if (!B.bFalls) continue; B.Vel.Z -= 980 * Dt; FVector P = B.C->GetComponentLocation() + B.Vel * Dt; if (P.Z < 2) { P.Z = 2; B.Vel = FVector::ZeroVector; } B.C->SetWorldLocation(P); } }
void ADSWorld::StepCamera(float Dt)
{
	if (bTitle) { const FRotator R(-24, Yaw + 20 + 6 * FMath::Sin(Now * 0.05), 0); Camera->SetActorLocationAndRotation(ToWorld({ 0, -2 }, 2) - R.Vector() * 3400, R); return; }
	if (Player) CamAt = FMath::VInterpTo(CamAt, Player->GetActorLocation() + FVector(0, 0, 80), Dt, FVector::Dist2D(CamAt, Player->GetActorLocation()) > 1500 ? 0 : 6); static double Z = 18; Z = FMath::FInterpTo(Z, Dist, Dt, 5); Shake = FMath::Max(0.0, Shake - Dt * 2.5);
	const FRotator R(-Pitch, Yaw, 0); const double K = Game->Opt.bShake ? Shake * 30 : 0; Camera->SetActorLocationAndRotation(CamAt - R.Vector() * Z * 100 + FRotationMatrix(R).GetScaledAxis(EAxis::Y) * Rnd(-K, K) + FVector(0, 0, Rnd(-K, K)), R);
}
void ADSWorld::StepSky(float Dt, bool bNow)
{
	if (!bNow && (SkyT -= Dt) > 0) return; SkyT = 0.1; FDSState& G = S(); const FJson Q = G.Season(); const double Dawn = Num(Q, TEXT("dawn"), 6), Dusk = Num(Q, TEXT("dusk"), 19), Hr = G.Hour(), Day = G.Daylight(); const FString W = G.Weather; const double Dull = W == TEXT("clear") ? 1 : W == TEXT("overcast") ? 0.68 : W == TEXT("fog") ? 0.6 : 0.52;
	const double F = FMath::Clamp((Hr - Dawn) / (Dusk - Dawn), 0.0, 1.0), Up = FMath::Sin(F * PI); const bool bSun = Hr > Dawn - 0.5 && Hr < Dusk + 0.5; const double Low = 1 - FMath::Clamp(Up * 2.2, 0.0, 1.0);
	Sun->SetWorldRotation(bSun ? FRotator(-FMath::Lerp(9.0, 52.0, Up), -150 + F * 120, 0) : FRotator(-48, 35, 0)); Sun->SetLightColor(bSun ? FMath::Lerp(FLinearColor(1, 0.93f, 0.82f), FLinearColor(1, 0.66f, 0.42f), float(Low)) : FLinearColor(0.42f, 0.58f, 1)); Sun->SetIntensity(float(bSun ? FMath::Max(0.12, 0.6 + 4.6 * Day * Dull) : 0.75 * (0.5 + Dull / 2))); Sun->SetLightSourceAngle(W == TEXT("clear") ? 0.6f : 4);
	Sky->SetIntensity(float(FMath::Lerp(3.2, 1.25, Day))); Fog->SetFogDensity(float(0.006 + Num(Q, TEXT("fog"), 0.03) * 0.25 * (W == TEXT("fog") ? 5 : W == TEXT("blizzard") ? 6 : W == TEXT("snow") || W == TEXT("rain") ? 2 : 1))); Fog->SetFogHeightFalloff(0.35f); Fog->SetFogMaxOpacity(0.85f); Fog->SetFogInscatteringColor(FMath::Lerp(FLinearColor(0.004f, 0.007f, 0.014f), FLinearColor(0.12f, 0.13f, 0.14f), float(Day)));
	Post->Settings.AutoExposureBias = float(FMath::Lerp(1.3, 0.35, Day));
	if (Weather) UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, TEXT("Snow"), float(FMath::Max(Num(Q, TEXT("snow")), W == TEXT("snow") ? 0.6 : 0.0)));
}
