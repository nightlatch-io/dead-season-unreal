#include "World/DSNet.h"
#include "Common/TcpSocketBuilder.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "World/DSGame.h"
#include "World/DSUpdate.h"
#include "World/DSWorld.h"
DEFINE_LOG_CATEGORY_STATIC(LogDSNet, Log, All);
using namespace DSData;
static ISocketSubsystem* Sub() { return ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM); }
static double Safe(double V, double A, double B) { return FMath::IsFinite(V) ? FMath::Clamp(V, A, B) : A; }
static FDSStore Goods(const FJson& M, const TCHAR* K) { return FDSStore::From(M, K); }


FDSNet::FDSNet(ADSWorld& World) : W(World) { FParse::Value(FCommandLine::Get(), TEXT("NetPort="), MyPort); }
FDSNet::~FDSNet() { Look(false); for (auto& P : Peers) if (P->S) { P->S->Close(); Sub()->DestroySocket(P->S); } if (Listen) { Listen->Close(); Sub()->DestroySocket(Listen); } }
FJson FDSNet::Msg(const TCHAR* K) { FJson M = MakeShared<FJsonObject>(); M->SetStringField(TEXT("m"), K); return M; }
int32 FDSNet::Players() const { if (Guest()) return 1 + Others.Num(); int32 N = 1; for (const auto& P : Peers) N += P->bIn; return N; }
bool FDSNet::Taken(const FString& Sid) const { if (Guest()) return Others.Contains(Sid); return Peers.ContainsByPredicate([&](const auto& P) { return P->bIn && P->Sid == Sid; }); }
FString FDSNet::Free() const { for (const FString& Id : W.S().Living()) if (Id != W.S().Player && !Taken(Id)) return Id; return FString(); }
TArray<FDSNet::FMate> FDSNet::Mates() const { TArray<FMate> O; if (On()) for (const auto& P : W.S().Roster) if (P.Key != W.S().Player && Taken(P.Key)) O.Add({ FDSState::FullName(P.Key), P.Value.bAlive ? P.Value.Hp / FMath::Max(1.0, W.S().MaxHp(P.Key)) : 0 }); return O; }
FString FDSNet::LocalAddresses()
{
	TArray<TSharedPtr<FInternetAddr>> A; FString O; if (!Sub()->GetLocalAdapterAddresses(A)) return O; int32 N = 0;
	for (const auto& X : A) { const FString T = X->ToString(false); if (T.StartsWith(TEXT("127.")) || T.StartsWith(TEXT("169.254.")) || T.StartsWith(TEXT("172.17.")) || T.Contains(TEXT(":")) || N >= 2) continue; O += (N++ ? TEXT(" or ") : TEXT("")) + T; } return O;
}
bool FDSNet::Host()
{
	if (Mode != EMode::Off) return Hosting(); Listen = FTcpSocketBuilder(TEXT("DSHost")).AsNonBlocking().AsReusable().BoundToEndpoint(FIPv4Endpoint(FIPv4Address::Any, MyPort)).Listening(4).Build();
	if (!Listen) { Trouble = TEXT("Can't open the game to others. Is another copy already hosting?"); return false; } Mode = EMode::Host; AreaN = 1; StateT = SnapT = 0; UE_LOG(LogDSNet, Display, TEXT("Hosting on port %d"), MyPort); return true;
}
void FDSNet::Join(const FString& Address)
{
	Leave(); FString Ip = Address, P; int32 Pt = MyPort; if (Address.Split(TEXT(":"), &Ip, &P)) Pt = FMath::Clamp(FCString::Atoi(*P), 1, 65535); FIPv4Address A; if (!FIPv4Address::Parse(Ip.TrimStartAndEnd(), A)) { Trouble = TEXT("That isn't an address."); return; }
	FSocket* S = FTcpSocketBuilder(TEXT("DSJoin")).AsNonBlocking().Build(); if (!S) { Trouble = TEXT("Can't use the network."); return; } S->SetNoDelay(true); const TSharedRef<FInternetAddr> To = FIPv4Endpoint(A, uint16(Pt)).ToInternetAddr(); S->Connect(*To);
	auto Q = MakeUnique<FPeer>(); Q->S = S; Q->Last = Clock; Peers.Add(MoveTemp(Q)); Mode = EMode::Joining; JoinT = 0; Trouble = TEXT("Connecting..."); FJson M = Msg(TEXT("hello")); M->SetStringField(TEXT("version"), FDSUpdate::Version()); M->SetStringField(TEXT("data"), Fingerprint()); Send(*Peers[0], M);
}
void FDSNet::Leave(const FString& Why)
{
	const bool bGuest = Guest(); for (auto& P : Peers) { if (P->S) { int32 N = 0; if (P->Out.Num()) P->S->Send(P->Out.GetData(), P->Out.Num(), N); P->S->Close(); Sub()->DestroySocket(P->S); } if (Hosting()) { if (!P->GivenId.IsEmpty()) Return(*P); if (ADSPerson* B = P->P.Get()) { W.People.Remove(B); B->Destroy(); } } }
	Peers.Empty(); if (Listen) { Listen->Close(); Sub()->DestroySocket(Listen); Listen = nullptr; } Mode = EMode::Off; Known.Empty(); Others.Empty(); LastState.Empty(); LastMe.Empty(); W.Game->bGuest = false; if (!Why.IsEmpty()) Trouble = Why; if (bGuest && !W.bTitle) { W.Title(); if (!Why.IsEmpty()) W.Toast(Why, TEXT("warn")); }
}
void FDSNet::Send(FPeer& P, const FJson& M)
{
	if (!P.S || P.bDrop) return; FString T; FJsonSerializer::Serialize(M.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&T)); const FTCHARToUTF8 U(*T); const uint32 N = uint32(U.Length()); if (P.Out.Num() + int64(N) > (8 << 20)) { P.bDrop = true; return; }
	const uint8 H[4] = { uint8(N), uint8(N >> 8), uint8(N >> 16), uint8(N >> 24) }; P.Out.Append(H, 4); P.Out.Append(reinterpret_cast<const uint8*>(U.Get()), N);
}
void FDSNet::Tell(const FJson& M) { if (Hosting()) for (auto& P : Peers) if (P->bIn) Send(*P, M); }
void FDSNet::Ask(const TCHAR* K, const FString& Id, double N, const FDSStore* Items, const FVector* At) { if (!Guest() || !Peers.Num()) return; FJson M = Msg(K); M->SetNumberField(TEXT("a"), AreaN); if (!Id.IsEmpty()) M->SetStringField(TEXT("id"), Id); if (N) M->SetNumberField(TEXT("n"), N); if (Items) M->SetArrayField(TEXT("items"), Items->Json()); if (At) { M->SetNumberField(TEXT("x"), At->X); M->SetNumberField(TEXT("y"), At->Y); } Send(*Peers[0], M); }
bool FDSNet::Pump(FPeer& P, int32 MaxMsg)          // false when the connection is over
{
	if (P.bDrop || !P.S) return false; uint32 Wait = 0; static uint8 B[65536];
	for (int32 I = 0; I < 64; ++I) { int32 N = 0; if (!P.S->Recv(B, sizeof(B), N)) { if (Sub()->GetLastErrorCode() == SE_EWOULDBLOCK || Joining()) break; return false; } if (N <= 0) break; P.In.Append(B, N); P.Last = Clock; if (P.In.Num() > MaxMsg + 65536) break; }
	int32 At = 0; for (int32 I = 0; I < 200 && P.In.Num() - At >= 4; ++I)
	{
		const uint8* D = P.In.GetData() + At; const uint32 N = D[0] | D[1] << 8 | D[2] << 16 | uint32(D[3]) << 24; if (N == 0 || N > uint32(MaxMsg)) return false; if (uint32(P.In.Num() - At - 4) < N) break;
		const FUTF8ToTCHAR U(reinterpret_cast<const ANSICHAR*>(D + 4), N); const FString T(U.Length(), U.Get()); At += 4 + N; FJson M; if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T), M) || !M) return false; const FString K = Str(M, TEXT("m"));
		if (Hosting()) FromGuest(P, K, M); else { FromHost(K, M); if (!Peers.Num() || Peers[0].Get() != &P) return true; } if (P.bDrop) return false;
	}
	if (At) P.In.RemoveAt(0, At, EAllowShrinking::No);
	while (P.Out.Num()) { int32 N = 0; if (!P.S->Send(P.Out.GetData(), FMath::Min(P.Out.Num(), 262144), N)) { const ESocketErrors E = Sub()->GetLastErrorCode(); if (E == SE_EWOULDBLOCK || E == SE_ENOTCONN || Joining()) break; return false; } if (N <= 0) break; P.Out.RemoveAt(0, N, EAllowShrinking::No); }
	return true;
}
void FDSNet::Drop(FPeer& P)
{
	const FString Name = P.bIn ? FDSState::FullName(P.Sid) : FString(); if (!P.GivenId.IsEmpty()) Return(P); if (ADSPerson* B = P.P.Get()) { W.People.Remove(B); B->Destroy(); } if (P.S) { P.S->Close(); Sub()->DestroySocket(P.S); P.S = nullptr; } if (P.bIn) { P.bIn = false; W.Toast(FString::Printf(TEXT("%s is on their own again."), *Name)); Dirty(); }
}
void FDSNet::Tick(float Dt)
{
	Clock += Dt; Find(Dt); if (Mode == EMode::Off) return;
	if (Hosting())
	{
		bool bNew = false; if (Listen && Listen->HasPendingConnection(bNew) && bNew) if (FSocket* S = Listen->Accept(TEXT("DSGuest"))) { S->SetNonBlocking(true); S->SetNoDelay(true); if (Peers.Num() >= MaxPlayers + 2) { S->Close(); Sub()->DestroySocket(S); } else { auto Q = MakeUnique<FPeer>(); Q->S = S; Q->Last = Clock; Peers.Add(MoveTemp(Q)); } }
		if ((SnapT -= Dt) <= 0) { SnapT = 1.0 / 15; Snapshot(); }
		if ((StateT -= Dt) <= 0 && Players() > 1) { StateT = 2; FDSState& G = W.S(); const double M = G.Minute, L = G.WeatherHoursLeft; G.Minute = 0; G.WeatherHoursLeft = 0; FString T = G.ToJson(); G.Minute = M; G.WeatherHoursLeft = L; if (T != LastState) { LastState = T; FJson O = Msg(TEXT("state")); O->SetStringField(TEXT("s"), T); TArray<TSharedPtr<FJsonValue>> Who; Who.Add(MakeShared<FJsonValueString>(G.Player)); for (const auto& P : Peers) if (P->bIn) Who.Add(MakeShared<FJsonValueString>(P->Sid)); O->SetArrayField(TEXT("who"), Who); Tell(O); } }
		for (int32 I = Peers.Num() - 1; I >= 0; --I) { FPeer& P = *Peers[I]; if (!Pump(P, 65536) || Clock - P.Last > (P.bIn ? 25 : 8)) { Drop(P); Peers.RemoveAt(I); } }
		return;
	}
	if (Joining() && (JoinT += Dt) > 10) return Leave(TEXT("Nobody answered at that address.")); if (Guest()) SendMe();
	if (!Peers.Num() || !Pump(*Peers[0], 8 << 20) || (Guest() && Clock - Peers[0]->Last > 25)) { if (Mode != EMode::Off) Leave(Guest() ? TEXT("The host has left.") : TEXT("The connection didn't work.")); }
}
// ---------------------------------------------------------------- bodies
TSharedPtr<FJsonValue> FDSNet::Row(ADSPerson* P)
{
	if (!P->NetId) P->NetId = ++NextId; TArray<TSharedPtr<FJsonValue>> R; auto N = [&](double V) { R.Add(MakeShared<FJsonValueNumber>(V)); }; const FVector L = P->GetActorLocation();
	N(P->NetId); R.Add(MakeShared<FJsonValueString>(P->Id)); N(P->Kind == EDSKind::Dead); N(FMath::RoundToInt32(L.X)); N(FMath::RoundToInt32(L.Y)); N(FMath::RoundToInt32(P->GetActorRotation().Yaw)); N(FMath::RoundToInt32(P->Vel.X * 100)); N(FMath::RoundToInt32(P->Vel.Y * 100)); N(P->Acts); N(P->ActKind); N(P->bLight); R.Add(MakeShared<FJsonValueString>(P->Weapon)); R.Add(MakeShared<FJsonValueString>(P->Load)); N(P->Lying()); N(FMath::RoundToInt32(L.Z)); return MakeShared<FJsonValueArray>(R);
}
ADSPerson* FDSNet::Make(const FString& Sid, bool bDead, const FVector& At)
{
	if (!Entry(bDead ? TEXT("enemies") : TEXT("survivors"), Sid) || W.People.Num() > 120) return nullptr; ADSPerson* P = W.GetWorld()->SpawnActor<ADSPerson>(At, FRotator::ZeroRotator); P->Setup(bDead ? EDSKind::Dead : EDSKind::Friend, Sid); P->bRemote = true; P->WantAt = At; W.People.Add(P); return P;
}
void FDSNet::Apply(ADSPerson* P, const TArray<TSharedPtr<FJsonValue>>& R)
{
	auto N = [&](int32 I) { double V = 0; R[I]->TryGetNumber(V); return Safe(V, -1e6, 1e6); }; const FVector2D Hs = W.Area->HalfSize() * 100; P->WantAt = FVector(FMath::Clamp(N(3), -Hs.Y, Hs.Y), FMath::Clamp(N(4), -Hs.X, Hs.X), R.Num() > 14 ? FMath::Clamp(N(14), 0.0, 600.0) : 0); P->WantYaw = N(5); P->WantVel = FVector2D(N(6), N(7)).GetClampedToMaxSize(2500) / 100; P->WantAge = 0;
	if (P->Kind != EDSKind::Dead) { FString We; R[11]->TryGetString(We); if (We != P->Weapon && Weapon(We)) P->Hold(We); if (R.Num() > 14) { FString Lo; R[12]->TryGetString(Lo); P->Carry(Lo); P->Lie(N(13) > 0); } if (const bool b = N(10) > 0; b != P->bLight) { P->bLight = b; if (P->Torch) P->Torch->SetVisibility(b); } }
	const int32 A = int32(N(8)), K = int32(N(9)); if (A == P->SeenActs) return; const bool bFirst = P->SeenActs < 0; P->SeenActs = A; if (bFirst) return; const FVector At = P->GetActorLocation();
	if (K == 1) { P->Swing(0.5f); W.Play(P->Kind == EDSKind::Dead ? TEXT("groan") : TEXT("swing"), &At, 0.6f); } else if (K == 2) { P->Fire(); const FString M = Str(Weapon(P->Weapon), TEXT("model")); W.Play(M == TEXT("shotgun") ? TEXT("shotgun") : M == TEXT("crossbow") ? TEXT("bow") : M == TEXT("rifle") ? TEXT("rifle") : TEXT("gunshot"), &At); W.Tracer(P->Hand(), P->Hand() + P->GetActorForwardVector() * 900); } else if (K == 3) P->Reload(2); else if (K == 4) P->Dash();
}
void FDSNet::StepRemote(ADSPerson* P, float Dt)
{
	P->WantAge += Dt; const FVector A = P->GetActorLocation(), To = P->WantAt + FVector(P->WantVel * 100 * FMath::Min(P->WantAge, 0.2), 0); P->SetActorLocation(FVector::Dist2D(A, To) > 600 ? To : FMath::VInterpTo(A, To, Dt, 14)); P->SetActorRotation(FRotator(0, FMath::RInterpTo(P->GetActorRotation(), FRotator(0, P->WantYaw, 0), Dt, 14).Yaw, 0)); P->Vel = P->WantVel;
	if (P->Kind != EDSKind::Dead) P->Lantern->SetIntensity(float((1 - W.S().Daylight()) * 4)); P->Animate(Dt, false); if (Guest() && P->WantAge > 1.5) P->bLeft = true;
}
void FDSNet::Snapshot()
{
	if (Players() < 2 || W.bTitle) return; FJson M = Msg(TEXT("s")); FDSState& G = W.S(); M->SetNumberField(TEXT("a"), AreaN); M->SetNumberField(TEXT("t"), G.Minute); M->SetNumberField(TEXT("raid"), W.bRaid); M->SetNumberField(TEXT("gate"), W.Area && W.Area->bGateShut); TArray<TSharedPtr<FJsonValue>> L; for (auto& P : W.People) if (P && !P->bGone) L.Add(Row(P)); M->SetArrayField(TEXT("p"), L); Tell(M);
}
void FDSNet::SendMe()
{
	SnapT -= W.GetWorld()->GetDeltaSeconds(); MeT -= W.GetWorld()->GetDeltaSeconds(); if (SnapT <= 0 && W.Player && !W.bTitle) { SnapT = 1.0 / 15; FJson M = Msg(TEXT("p")); M->SetNumberField(TEXT("a"), AreaN); M->SetArrayField(TEXT("p"), Row(W.Player)->AsArray()); Send(*Peers[0], M); }
	if (MeT <= 0) { MeT = 0.5; if (const FDSSurvivor* S = W.S().Roster.Find(W.S().Player); S && S->bAlive) { FJson M = Msg(TEXT("me")); M->SetObjectField(TEXT("s"), FDSState::PersonJson(*S)); FString T; FJsonSerializer::Serialize(M.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&T)); if (T != LastMe) { LastMe = T; Send(*Peers[0], M); } } }
}
// ---------------------------------------------------------------- the host's side
void FDSNet::SendArea(FPeer& P, const TCHAR* K)
{
	if (const FDSSurvivor* S = W.S().Roster.Find(P.Sid); !S || !S->bAlive) if (const FString Next = Free(); !Next.IsEmpty())          // moving on while they were dead: they carry on as somebody else
	{
		P.Sid = Next; W.S().SetJob(Next, TEXT("idle")); for (int32 I = W.People.Num() - 1; I >= 0; --I) if (W.People[I]->Id == Next && W.People[I]->Kind == EDSKind::Friend) { W.People[I]->Destroy(); W.People.RemoveAt(I); }
	}
	FJson M = Msg(K); M->SetNumberField(TEXT("a"), AreaN); M->SetStringField(TEXT("sid"), P.Sid); M->SetStringField(TEXT("s"), W.S().ToJson()); FJson Bags = MakeShared<FJsonObject>(); for (const FDSSpot& S : W.Area->Spots) if (S.Id.StartsWith(TEXT("drop_"))) Bags->SetStringField(S.Id, FString::Printf(TEXT("%d,%d"), int32(S.Pos.X), int32(S.Pos.Y))); M->SetObjectField(TEXT("bags"), Bags);
	TArray<TSharedPtr<FJsonValue>> Who; Who.Add(MakeShared<FJsonValueString>(W.S().Player)); for (const auto& X : Peers) if (X->bIn) Who.Add(MakeShared<FJsonValueString>(X->Sid)); M->SetArrayField(TEXT("who"), Who); Send(P, M);
}
void FDSNet::AreaLeaving() { if (Hosting()) for (auto& P : Peers) { if (!P->GivenId.IsEmpty()) Return(*P); P->P.Reset(); } Known.Empty(); }
void FDSNet::AreaLoaded() { if (!Hosting()) return; ++AreaN; for (auto& P : Peers) if (P->bIn) SendArea(*P, TEXT("area")); }
bool FDSNet::Busy(const FString& Id) const { return Peers.ContainsByPredicate([&](const auto& P) { return P->GivenId == Id; }); }
void FDSNet::Return(FPeer& P) { const FString Id = P.GivenId; P.GivenId.Empty(); const FDSStore Back = P.Given; P.Given = FDSStore(); W.LeaveLoot(Id, Back); }          // what they told us they took is already gone from it
/** Runs something that pays a survivor out of the stores, but sends the goods to the guest, who keeps their own backpack. */
void FDSNet::Gift(FPeer& P, TFunctionRef<void()> Do)
{
	FDSState& G = W.S(); FDSSurvivor* S = G.Roster.Find(P.Sid); if (!S) return; const FDSSurvivor Was = *S; const FDSStore Had = G.Strip(P.Sid); *S = Was; Do(); S = G.Roster.Find(P.Sid);
	FDSStore Got = G.Strip(P.Sid); Got.Subtract(Had); *S = Was; Dirty(); if (!Got.Num()) return; FJson M = Msg(TEXT("give")); M->SetArrayField(TEXT("items"), Got.Json()); Send(P, M);
}
bool FDSNet::HurtOther(ADSPerson* P, double A, const FVector& From) { if (!Hosting() || !P || !P->bRemote) return false; for (auto& Q : Peers) if (Q->P.Get() == P) { FJson M = Msg(TEXT("hurt")); M->SetNumberField(TEXT("n"), A); M->SetNumberField(TEXT("x"), From.X); M->SetNumberField(TEXT("y"), From.Y); Send(*Q, M); P->Flinch(false); } return true; }
void FDSNet::SpotChanged(const FString& Id) { if (!Hosting()) return; const FDSSpot* S = W.Area->Spots.FindByPredicate([&](const FDSSpot& X) { return X.Id == Id; }); FJson M = Msg(TEXT("spot")); M->SetStringField(TEXT("id"), Id); M->SetNumberField(TEXT("n"), !S ? 0 : S->bUsed ? 1 : S->bHasItems ? 2 : 3); Tell(M); }
void FDSNet::BagAdded(const FString& Id, const FVector& At) { if (!Hosting()) return; FJson M = Msg(TEXT("bag")); M->SetStringField(TEXT("id"), Id); M->SetNumberField(TEXT("x"), At.X); M->SetNumberField(TEXT("y"), At.Y); Tell(M); }
void FDSNet::FromGuest(FPeer& P, const FString& K, const FJson& M)
{
	FDSState& G = W.S(); const FString Id = Str(M, TEXT("id")).Left(80); const double N = Safe(Num(M, TEXT("n")), -1e5, 1e5); const FVector At(Safe(Num(M, TEXT("x")), -1e5, 1e5), Safe(Num(M, TEXT("y")), -1e5, 1e5), 0);
	if (!P.bIn)
	{
		auto No = [&](const TCHAR* Why) { FJson R = Msg(TEXT("no")); R->SetStringField(TEXT("why"), Why); Send(P, R); int32 S = 0; P.S->Send(P.Out.GetData(), P.Out.Num(), S); P.bDrop = true; }; if (K != TEXT("hello")) { P.bDrop = true; return; }
		if (Str(M, TEXT("version")) != FDSUpdate::Version()) return No(TEXT("The host has a different version of the game.")); if (Str(M, TEXT("data")) != Fingerprint()) return No(TEXT("The host has different mods.")); if (W.bTitle || !G.bActive || !W.Area) return No(TEXT("The host isn't in a game yet.")); if (Players() >= MaxPlayers) return No(TEXT("That game is full.")); const FString Sid = Free(); if (Sid.IsEmpty()) return No(TEXT("There's nobody free to play in that game."));
		P.Sid = Sid; P.bIn = true; G.SetJob(Sid, TEXT("idle")); if (ADSPerson* F = nullptr; W.People.ContainsByPredicate([&](const auto& X) { if (X->Id == Sid && X->Kind == EDSKind::Friend) { F = X; return true; } return false; })) { W.People.Remove(F); F->Destroy(); } SendArea(P, TEXT("area")); W.Toast(FString::Printf(TEXT("A friend plays as %s."), *FDSState::FullName(Sid))); UE_LOG(LogDSNet, Display, TEXT("%s joined"), *Sid); Dirty(); return;
	}
	if (K == TEXT("me")) { FDSSurvivor S = FDSState::PersonFrom(Obj(M, TEXT("s"))); FDSSurvivor* Q = G.Roster.Find(P.Sid); if (!Q || !Q->bAlive) return; S.Job = Q->Job; S.bAlive = true; S.Hp = Safe(S.Hp, 1, 1000); for (double* V : { &S.Hunger, &S.Thirst, &S.Fatigue, &S.Warmth, &S.Morale }) *V = Safe(*V, 0, 100); S.Bleed = Safe(S.Bleed, 0, 100); S.Sick = Safe(S.Sick, 0, 200); S.Away = 0; *Q = S; return; }
	if (K == TEXT("put")) { if (const FDSStore I = Goods(M, TEXT("items")); I.Num()) { G.Add(I); Dirty(); } return; }          // may arrive just after the area changed
	if (int32(Num(M, TEXT("a"))) != AreaN || W.bTitle || !W.Area) return;                                                                                              // about a place we've left
	if (K == TEXT("p")) { const TArray<TSharedPtr<FJsonValue>>* R; if (!M->TryGetArrayField(TEXT("p"), R) || R->Num() < 12) return; ADSPerson* B = P.P.Get(); const FDSSurvivor* S = G.Roster.Find(P.Sid); if (!S || !S->bAlive) return; if (!B) { double X = 0, Y = 0; (*R)[3]->TryGetNumber(X); (*R)[4]->TryGetNumber(Y); B = Make(P.Sid, false, FVector(Safe(X, -1e5, 1e5), Safe(Y, -1e5, 1e5), 0)); P.P = B; } if (B) Apply(B, *R); return; }
	if (K == TEXT("hit")) { for (auto& Z : W.People) if (Z->NetId == int32(N) && Z->Kind == EDSKind::Dead && !Z->bGone) { W.Hurt(Z, Safe(Num(M, TEXT("d")), 0, 400), FVector(Safe(Num(M, TEXT("x")), -1e5, 1e5), Safe(Num(M, TEXT("y")), -1e5, 1e5), 0), Safe(Num(M, TEXT("k")), 0, 10)); break; } return; }
	if (K == TEXT("noise")) { W.Noise(P.P.IsValid() ? P.P->GetActorLocation() : At, FMath::Clamp(N, 0.0, 60.0)); return; }
	if (K == TEXT("died")) { G.Strip(P.Sid); G.Died(P.Sid); if (ADSPerson* B = P.P.Get()) { B->Die(FVector::ForwardVector); FJson D = Msg(TEXT("die")); D->SetNumberField(TEXT("n"), B->NetId); Tell(D); } P.P.Reset(); Dirty(); return; }
	if (K == TEXT("playas")) { const FDSSurvivor* S = G.Roster.Find(P.Sid); if ((S && S->bAlive) || !G.Living().Contains(Id) || Id == G.Player || Taken(Id)) return; P.Sid = Id; G.SetJob(Id, TEXT("idle")); for (int32 I = W.People.Num() - 1; I >= 0; --I) if (W.People[I]->Id == Id && W.People[I]->Kind == EDSKind::Friend) { W.People[I]->Destroy(); W.People.RemoveAt(I); } SendArea(P, TEXT("area")); Dirty(); return; }
	const int32 Sp = W.Area->Spots.IndexOfByPredicate([&](const FDSSpot& X) { return X.Id == Id; });
	if (K == TEXT("open"))
	{
		if (Sp < 0 || !P.GivenId.IsEmpty()) return; FDSSpot& S = W.Area->Spots[Sp]; if (S.Type != TEXT("container")) return; auto Say = [&](const TCHAR* T) { FJson R = Msg(TEXT("toast")); R->SetStringField(TEXT("t"), T); Send(P, R); }; if (Busy(Id) || W.LootOpen(Id)) return Say(TEXT("Someone is searching that.")); if (S.bUsed) { SpotChanged(Id); return Say(TEXT("Already searched.")); }
		if (!S.bHasItems) { S.Items = G.RollLoot(Str(S.Data, TEXT("loot_table"))); G.Area(W.Area->Id).Looted.Add(Id, G.Day); Dirty(); if (!S.Items.Num()) { S.bUsed = true; SpotChanged(Id); return Say(TEXT("Nothing useful.")); } S.bHasItems = true; } P.GivenId = Id; P.Given = S.Items; FJson R = Msg(TEXT("loot")); R->SetStringField(TEXT("id"), Id); R->SetArrayField(TEXT("items"), S.Items.Json()); Send(P, R); return;
	}
	if (K == TEXT("took")) { if (P.GivenId == Id && !Id.IsEmpty()) for (const FDSStack& X : Goods(M, TEXT("items")).All) { FDSStore One; One.Add(X); P.Given.Subtract(One); } return; }
	if (K == TEXT("left")) { if (P.GivenId == Id && !Id.IsEmpty()) Return(P); return; }
	if (K == TEXT("drop")) { if (const FDSStore I = Goods(M, TEXT("items")); I.Num()) W.DropBag(At, I); return; }
	if (K == TEXT("fell")) { const int32 T = W.Area->Trees.IndexOfByPredicate([&](const FDSTree& X) { return X.Key == Id; }); if (T >= 0) W.FellTree(T, At); return; }
	if (K == TEXT("burn")) { if (Sp >= 0 && W.Area->Spots[Sp].Type == TEXT("nest") && G.NestsActive(W.Area->Id)) W.BurnNest(Sp); return; }
	if (K == TEXT("rescue")) { if (Sp >= 0 && W.Area->Spots[Sp].Type == TEXT("rescue")) W.RescueAt(Sp, false); return; }
	if (K == TEXT("order")) { W.Tell(Id, N > 0); return; }
	if (!W.Home()) return;
	if (K == TEXT("take")) Gift(P, [&] { G.TakeFromStash(P.Sid, Id, FMath::Clamp(int32(N), 1, 100)); }); else if (K == TEXT("craft")) Gift(P, [&] { G.Craft(Id, P.Sid); }); else if (K == TEXT("build")) { if (Entry(TEXT("buildings"), Id) && G.Unlock(Id)) G.StartBuild(Id); Dirty(); }
	else if (K == TEXT("job")) { const FString J = Str(M, TEXT("job")); if (FDSState::JobDef(J) && J != TEXT("expedition") && Id != G.Player && !Taken(Id)) { G.SetJob(Id, J); Dirty(); } }
	else if (K == TEXT("repair")) { const int32 I = int32(Num(M, TEXT("i"), -1)); if (G.WallDamage.IsValidIndex(I)) { G.RepairWall(I, FMath::Clamp(int32(N), 0, 200)); Dirty(); } } else if (K == TEXT("gate") && !W.bRaid) { G.GateManual = W.Area->bGateShut ? 1 : 0; W.SetGate(false); }
}
// ---------------------------------------------------------------- the guest's side
void FDSNet::Hit(ADSPerson* Z, double A, const FVector& Dir, double Kn) { if (!Peers.Num()) return; FJson M = Msg(TEXT("hit")); M->SetNumberField(TEXT("a"), AreaN); M->SetNumberField(TEXT("n"), Z->NetId); M->SetNumberField(TEXT("d"), A); M->SetNumberField(TEXT("x"), Dir.X); M->SetNumberField(TEXT("y"), Dir.Y); M->SetNumberField(TEXT("k"), Kn); Send(*Peers[0], M); }
bool FDSNet::TakeState(const FString& Text, const FString Sid)          // everything the host says, except our own body and backpack
{
	FDSState& G = W.S(); const bool bSame = Guest() && G.Player == Sid && G.Roster.Contains(Sid); const FDSSurvivor Mine = bSame ? G.Roster[Sid] : FDSSurvivor(); const double Mn = G.Minute; if (!G.FromJson(Text) || !G.Roster.Contains(Sid)) return false; G.Player = Sid; if (bSame) { const double Mo = G.Roster[Sid].Morale; const bool bAlive = Mine.bAlive; G.Roster[Sid] = Mine; G.Roster[Sid].Morale = Mo; G.Roster[Sid].bAlive = bAlive; G.Minute = Mn; } return true;
}
void FDSNet::FromHost(const FString& K, const FJson& M)
{
	FDSState& G = W.S(); const FString Id = Str(M, TEXT("id")); const double N = Num(M, TEXT("n")); const FVector At(Safe(Num(M, TEXT("x")), -1e5, 1e5), Safe(Num(M, TEXT("y")), -1e5, 1e5), 0); auto Who = [&] { Others.Empty(); for (const FString& S : Strs(M, TEXT("who"))) if (S != G.Player) Others.Add(S); };
	if (K == TEXT("no")) { Leave(Str(M, TEXT("why")).Left(120)); return; }
	if (K == TEXT("area"))
	{
		const bool bFirst = Joining(); const FString Sid = Str(M, TEXT("sid")); if (!TakeState(Str(M, TEXT("s")), Sid)) { Leave(TEXT("The host's game can't be read.")); return; } Mode = EMode::Guest; W.Game->bGuest = true; Trouble.Empty(); Look(false); AreaN = int32(Num(M, TEXT("a"))); Who(); W.Menus.CloseAll(); W.bTitle = false; Known.Empty(); W.LoadArea(G.CurrentArea);
		if (const FJson B = Obj(M, TEXT("bags"))) for (const auto& P : B->Values) { FString X, Y, V; if (P.Value->TryGetString(V) && V.Split(TEXT(","), &X, &Y)) W.Area->AddBag(FVector(FCString::Atod(*X), FCString::Atod(*Y), 0), {}, FString(*P.Key)); } if (bFirst) W.Toast(FString::Printf(TEXT("You play as %s."), *FDSState::FullName(Sid))); return;
	}
	if (!Guest() || !W.Area) return;
	if (K == TEXT("s"))
	{
		if (int32(Num(M, TEXT("a"))) != AreaN) return; G.Minute = Safe(Num(M, TEXT("t")), 0, 1439.9); W.bRaid = Num(M, TEXT("raid")) > 0; if (const bool b = Num(M, TEXT("gate")) > 0; b != W.Area->bGateShut) { W.Area->SetGate(b, false); W.Play(TEXT("hammer")); }
		const TArray<TSharedPtr<FJsonValue>>* L; if (!M->TryGetArrayField(TEXT("p"), L)) return; for (const auto& V : *L) { const TArray<TSharedPtr<FJsonValue>>* R; if (!V->TryGetArray(R) || R->Num() < 12) continue; double I = 0, D = 0, X = 0, Y = 0; FString S; (*R)[0]->TryGetNumber(I); (*R)[1]->TryGetString(S); (*R)[2]->TryGetNumber(D); (*R)[3]->TryGetNumber(X); (*R)[4]->TryGetNumber(Y); if (!D && S == G.Player) continue; ADSPerson* P = Known.FindRef(int32(I)).Get(); if (!P) { P = Make(S, D > 0, FVector(Safe(X, -1e5, 1e5), Safe(Y, -1e5, 1e5), 0)); if (!P) continue; P->NetId = int32(I); Known.Add(int32(I), P); } if (!P->bGone) Apply(P, *R); }
	}
	else if (K == TEXT("state")) { TMap<FString, int32> Was; for (const auto& B : G.Buildings) Was.Add(B.Key, B.Value.Level * 100 + B.Value.Target); const TArray<double> Wall = G.WallDamage; const int32 Se = G.SeasonIndex(); if (!TakeState(Str(M, TEXT("s")), G.Player)) return; Who(); bool bB = false; for (const auto& B : G.Buildings) bB |= Was.FindRef(B.Key) != B.Value.Level * 100 + B.Value.Target; if (bB) G.OnBuildings.Broadcast(); else if (Wall != G.WallDamage) G.OnWall.Broadcast(); if (Se != G.SeasonIndex()) G.OnSeason.Broadcast(); W.Menus.bStale = true; }
	else if (K == TEXT("die")) { if (ADSPerson* P = Known.FindRef(int32(N)).Get(); P && !P->bGone) { P->Die(At); const FVector L = P->GetActorLocation(); if (P->Kind == EDSKind::Dead) W.Play(TEXT("zombie_die"), &L); } }
	else if (K == TEXT("hurt")) { if (W.Player) W.HurtPerson(W.Player, Safe(N, 0, 500), At); }
	else if (K == TEXT("give")) { if (FDSSurvivor* S = G.Roster.Find(G.Player)) { for (const FDSStack& I : Goods(M, TEXT("items")).All) { FDSStack Rest = I; Rest.Count -= G.AddToPack(G.Player, I); S->Pack.Add(Rest); const FJson D = Item(I.Id); if (Num(D, TEXT("capacity")) > Num(Item(S->Backpack), TEXT("capacity")) || Num(D, TEXT("insulation")) > Num(Item(S->Coat), TEXT("insulation"))) G.Wear(G.Player, I.Id); } } if (W.Player) W.Player->Hold(G.HeldWeapon(G.Player)); W.Play(TEXT("pickup")); W.Menus.bStale = true; }
	else if (K == TEXT("loot")) { const int32 I = W.Area->Spots.IndexOfByPredicate([&](const FDSSpot& X) { return X.Id == Id; }); const FDSStore Got = Goods(M, TEXT("items")); if (I < 0 || W.Menus.Any() || !W.Player || W.Player->bGone) { Ask(TEXT("left"), Id, 0, &Got); return; } W.Area->Spots[I].Items = Got; W.Area->Spots[I].bHasItems = true; W.Play(TEXT("pickup")); W.OpenLoot(I); }
	else if (K == TEXT("spot")) { const int32 I = W.Area->Spots.IndexOfByPredicate([&](const FDSSpot& X) { return X.Id == Id; }); if (I < 0) return; if (N < 1) { W.Area->RemoveSpot(I); W.NearSpot = -1; W.CancelSearch(); } else { W.Area->Spots[I].bUsed = N == 1; W.Area->Spots[I].bHasItems = N == 2; } }
	else if (K == TEXT("bag")) { if (!W.Area->Spots.ContainsByPredicate([&](const FDSSpot& X) { return X.Id == Id; }) && W.Area->Spots.Num() < 600) W.Area->AddBag(At, {}, Id); }
	else if (K == TEXT("fell")) { const int32 T = W.Area->Trees.IndexOfByPredicate([&](const FDSTree& X) { return X.Key == Id; }); if (T >= 0) { const FVector L = W.Area->Trees[T].Pos; W.Area->Fell(T, L - At); W.Play(TEXT("tree_fall"), &L); } }
	else if (K == TEXT("snd")) { const FString S = Str(M, TEXT("t")); bool bOk = S.Len() > 0 && S.Len() < 24; for (TCHAR C : S) bOk &= (C >= 'a' && C <= 'z') || C == '_'; if (bOk) W.Play(*S, &At); }
	else if (K == TEXT("toast")) W.Toast(Str(M, TEXT("t")).Left(200), Str(M, TEXT("k")).Left(20)); else if (K == TEXT("banner")) W.Banner(Str(M, TEXT("t")).Left(80), Str(M, TEXT("k")).Left(200), Safe(N, 1, 12)); else if (K == TEXT("note")) W.OpenNote(Str(M, TEXT("t")).Left(80), Str(M, TEXT("k")).Left(3000));
	else if (K == TEXT("slept")) { if (FDSSurvivor* S = G.Roster.Find(G.Player); S && S->bAlive) { G.Rest(G.Player, Safe(N, 0, 1440) / 60); } W.FadeIn = 1; }
}
// ---------------------------------------------------------------- finding games on the same network
void FDSNet::Look(bool bOn)
{
	if (Finder) { Finder->Close(); Sub()->DestroySocket(Finder); Finder = nullptr; } if (!bOn) return; Lan.Empty(); FSocket* S = Sub()->CreateSocket(NAME_DGram, TEXT("DSFind"), FNetworkProtocolTypes::IPv4); if (!S) return; S->SetReuseAddr(true); S->SetNonBlocking(true); const TSharedRef<FInternetAddr> A = FIPv4Endpoint(FIPv4Address::Any, FindPort).ToInternetAddr(); if (!S->Bind(*A)) { S->Close(); Sub()->DestroySocket(S); return; } Finder = S;
}
void FDSNet::Find(float Dt)
{
	if (Hosting()) { if ((FindT -= Dt) > 0) return; FindT = 1.5; if (!Finder) { FSocket* S = Sub()->CreateSocket(NAME_DGram, TEXT("DSShout"), FNetworkProtocolTypes::IPv4); if (!S) return; S->SetNonBlocking(true); S->SetBroadcast(true); Finder = S; } const FString T = FString::Printf(TEXT("DEADSEASON|1|%d|%d|%d|%s"), MyPort, Players(), W.S().Day, *FDSUpdate::Version()); const FTCHARToUTF8 U(*T); int32 N = 0; Finder->SendTo(reinterpret_cast<const uint8*>(U.Get()), U.Length(), N, *FIPv4Endpoint(FIPv4Address(255, 255, 255, 255), FindPort).ToInternetAddr()); return; }
	if (!Finder) return; const TSharedRef<FInternetAddr> From = Sub()->CreateInternetAddr(FNetworkProtocolTypes::IPv4); uint8 B[256]; int32 N = 0; bool bNew = false;
	for (int32 I = 0; I < 20 && Finder->RecvFrom(B, sizeof(B), N, *From) && N > 0; ++I) { const FUTF8ToTCHAR U(reinterpret_cast<const ANSICHAR*>(B), N); TArray<FString> P; FString(U.Length(), U.Get()).ParseIntoArray(P, TEXT("|"), false); if (P.Num() != 6 || P[0] != TEXT("DEADSEASON") || P[1] != TEXT("1")) continue; const FString A = FString::Printf(TEXT("%s:%d"), *From->ToString(false), FMath::Clamp(FCString::Atoi(*P[2]), 1, 65535)); FDSLan* L = Lan.FindByPredicate([&](const FDSLan& X) { return X.Address == A; }); if (!L) { if (Lan.Num() >= 20) continue; L = &Lan.AddDefaulted_GetRef(); L->Address = A; bNew = true; } const int32 Pl = FMath::Clamp(FCString::Atoi(*P[3]), 1, 9); bNew |= Pl != L->Players; L->Seen = Clock; L->Players = Pl; L->bSame = P[5] == FDSUpdate::Version(); L->Text = FString::Printf(TEXT("Day %d"), FMath::Clamp(FCString::Atoi(*P[4]), 1, 99999)); }
	bNew |= Lan.RemoveAll([this](const FDSLan& L) { return Clock - L.Seen > 5; }) > 0; if (bNew && W.Menus.Top() && W.Menus.Top()->Name == TEXT("join")) W.Menus.bStale = true;
}
