#pragma once
#include "CoreMinimal.h"
#include "Rules/DSState.h"
class FSocket; class FInternetAddr; class ADSWorld; class ADSPerson;

struct FDSLan { FString Address, Text; double Seen = 0; int32 Players = 1; bool bSame = true; };

/**
 * Playing together, up to four. The host runs the world: clock, stores, building, the dead, loot. Each guest runs only their own body and backpack,
 * asks the host for everything shared, and is told what happened. Plain TCP with small JSON messages, so Linux and Windows can mix.
 * Everything that comes in is treated as possibly wrong: sizes, numbers and ids are checked before use.
 */
class FDSNet
{
public:
	static constexpr int32 Port = 24600, FindPort = 24601, MaxPlayers = 4;
	explicit FDSNet(ADSWorld& World); ~FDSNet();
	bool Host(); void Join(const FString& Address); void Leave(const FString& Why = FString()); void Look(bool bOn); void Tick(float Dt);
	bool On() const { return Mode == EMode::Host || Mode == EMode::Guest; } bool Hosting() const { return Mode == EMode::Host; } bool Guest() const { return Mode == EMode::Guest; } bool Joining() const { return Mode == EMode::Joining; }
	int32 Players() const; bool Taken(const FString& Sid) const; static FString LocalAddresses(); struct FMate { FString Name; double Health; }; TArray<FMate> Mates() const;
	// things that happened here and matter to the others
	static FJson Msg(const TCHAR* Kind); void Tell(const FJson& M); void Ask(const TCHAR* Kind, const FString& Id = FString(), double N = 0, const FDSItems* Items = nullptr, const FVector* At = nullptr);
	void AskRaw(const FJson& M) { if (Guest() && Peers.Num()) { M->SetNumberField(TEXT("a"), AreaN); Send(*Peers[0], M); } }
	void AreaLoaded(); void AreaLeaving(); void Dirty() { StateT = FMath::Min(StateT, 0.1); } void Hit(ADSPerson* Z, double Amount, const FVector& Dir, double Knock); bool HurtOther(ADSPerson* P, double Amount, const FVector& From); void SpotChanged(const FString& Id); void BagAdded(const FString& Id, const FVector& At); bool Busy(const FString& Spot) const;
	void StepRemote(ADSPerson* P, float Dt); TArray<FDSLan> Lan; FString Trouble;
private:
	enum class EMode : uint8 { Off, Host, Joining, Guest };
	struct FPeer { FSocket* S = nullptr; TArray<uint8> In, Out; FString Sid, GivenId; FDSItems Given; double Last = 0; bool bIn = false, bDrop = false; TWeakObjectPtr<ADSPerson> P; };
	void Send(FPeer& P, const FJson& M); bool Pump(FPeer& P, int32 MaxMsg); void FromGuest(FPeer& P, const FString& K, const FJson& M); void FromHost(const FString& K, const FJson& M); void SendArea(FPeer& P, const TCHAR* Kind); void Snapshot(); void SendMe(); void Return(FPeer& P, const FDSItems& Items); void Gift(FPeer& P, TFunctionRef<void()> Do); void Drop(FPeer& P); void Find(float Dt);
	TSharedPtr<FJsonValue> Row(ADSPerson* P); void Apply(ADSPerson* P, const TArray<TSharedPtr<FJsonValue>>& R); ADSPerson* Make(const FString& Sid, bool bDead, const FVector& At); bool TakeState(const FString& Text, FString Sid); FString Free() const;
	ADSWorld& W; EMode Mode = EMode::Off; TArray<TUniquePtr<FPeer>> Peers; FSocket* Listen = nullptr; FSocket* Finder = nullptr; double SnapT = 0, StateT = 0, MeT = 0, FindT = 0, Clock = 0, JoinT = 0; int32 NextId = 0, AreaN = 0; FString LastState, LastMe; TSet<FString> Others; TMap<int32, TWeakObjectPtr<ADSPerson>> Known; int32 MyPort = Port;
};
