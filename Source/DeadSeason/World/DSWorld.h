#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UI/DSMenus.h"
#include "World/DSArea.h"
#include "World/DSInput.h"
#include "World/DSPerson.h"
#include "DSWorld.generated.h"

class UDSWorkplaces; class UStateTree; enum class EDSAsk : uint8; enum class EDSDo : uint8;
class UDSGame; class ACameraActor; class UDirectionalLightComponent; class USkyLightComponent; class UExponentialHeightFogComponent; class UPostProcessComponent; class UMaterialInstanceDynamic; class UAudioComponent;

struct FDSToast { FString Text, Kind; double Until = 0; };
/** What to do next for a task, and where that is, if it is anywhere here. */
struct FDSGoal { FString Quest, Text; int32 Have = 0, Need = 1; bool bAt = false; FVector At = FVector::ZeroVector; };
struct FDSNoise { FVector Pos; double Radius, Until; };
struct FDSBit { UStaticMeshComponent* C = nullptr; FVector Vel = FVector::ZeroVector; double Life = 0, Max = 1; bool bFalls = true; };

/** Runs the place you're in: who is there, what they do, and what the player does to it. */
UCLASS()
class ADSWorld : public AGameModeBase
{
	GENERATED_BODY()
public:
	ADSWorld(); virtual void BeginPlay() override; virtual void EndPlay(const EEndPlayReason::Type R) override; virtual void Tick(float Dt) override;
	/** One step of everything; tests call it with their own input. */
	void Step(float Dt);
	void Title(); void NewGame(const FString& Survivor); bool LoadGame(const FString& Slot); void LoadArea(const FString& Id); void Travel(const FString& Id); void Sleep(); void PlayAs(const FString& Sid);
	ADSPerson* Spawn(const FString& Enemy, const FVector& P, bool bRaid = false); void StartRaid(); int32 Alive(bool bRaidOnly = false) const;
	void Hurt(ADSPerson* Z, double Amount, const FVector& Dir, double Knock); void HurtPerson(ADSPerson* P, double Amount, const FVector& From); void Noise(const FVector& P, double R);
	void Use(int32 Spot); void OpenLoot(int32 Spot); void Toast(const FString& T, const FString& Kind = TEXT("info")); void Banner(const FString& T, const FString& Sub, double Secs); void Play(const TCHAR* Name, const FVector* At = nullptr, float Vol = 1);
	// screens
	void OpenTitle(); void OpenPause(); void OpenPack(); void OpenJournal(); void OpenPlans(); void OpenStash(); void OpenTravel(); void OpenOptions(); void OpenSlots(bool bSave); void OpenDeath(); void OpenNote(const FString& T, const FString& Body); void OpenNewGame(); void OpenCredits(); void OpenMods();
	// pop-outs and what they do
	void OpenConfirm(const FString& T, const FString& Body, const FString& Yes, TFunction<void()> Do); void OpenAmount(const FString& T, const FString& Icon, int32 Max, const FString& Verb, TFunction<void(int32)> Do); void OpenItem(const FDSStack& What); void OpenGive(const FDSStack& What, bool bAtHand); void OpenGear(const FString& Id); void OpenJobs(const FString& Id); void OpenWho(const FString& Job);
	bool GiveJob(const FString& Id, const FString& Job); void PutAway(const FDSStack& What, int32 N); void DropFrom(const FDSStack& What, int32 N); void RearmFriend(const FString& Id); TArray<FString> Nearby() const;
	FDSState& S() const; FJson AreaDef() const { return Area ? Area->Def : nullptr; } bool Home() const; bool WallUp() const;
	UPROPERTY() TObjectPtr<UDSGame> Game; UPROPERTY() TObjectPtr<ADSArea> Area; UPROPERTY() TObjectPtr<ADSPerson> Player; UPROPERTY() TArray<TObjectPtr<ADSPerson>> People; UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<class UDSLayer> Layer; FDSInput In; FDSMenus Menus; TArray<FDSToast> Toasts; FString BannerText, BannerSub; double BannerUntil = 0, Now = 0; int32 NearSpot = -1; double Stamina = 100, SearchT = -1, SearchLen = 1; bool bHoldSearch = false, bTitle = true, bNearFire = false, bRaid = false; int32 RaidLeft = 0; float FadeIn = 1, HitFlash = 0; double ReloadT = 0, ReloadLen = 1;
	TSharedPtr<class FDSNet> Net; void OpenJoin(); void OpenAddress(); void LeaveLoot(const FString& Id, const FDSStore& Left); bool LootOpen(const FString& Id) const; void DropBag(const FVector& At, const FDSStore& Items); void FellTree(int32 I, const FVector& From); void BurnNest(int32 I); void RescueAt(int32 I, bool bNote);
	TSharedPtr<class FDSGuide> Guide; void StartGuide(); void Say(const FString& T, bool bCut = false);      // reads recorded lines aloud, silent for the rest
	FDSGoal GoalOf(const FString& Quest) const, Goal() const; FVector Through(const FVector& To) const;          // round by the gate when the wall is between
	// minds (AI/DSMinds.cpp), called by the State Trees
	bool Is(ADSPerson* P, EDSAsk A) const; void Begin(ADSPerson* P, EDSDo D); bool Act(ADSPerson* P, EDSDo D, float Dt); void Finish(ADSPerson* P, EDSDo D);
	void Alert(ADSPerson* Z, const FVector& At); ADSPerson* BodyOf(const FString& Id) const; FString DoingText(const FString& Id) const; void Tell(const FString& Id, bool bStay); void OpenTalk(const FString& Id); TWeakObjectPtr<ADSPerson> NearFolk;
	FVector AimDir = FVector::ForwardVector; bool bGod = false;
private:
	friend class FDSPlay; FString SwungWith; double WindT = 0;
	friend class FDSNet; FString LootId; bool Asleep() const { return Menus.Any(); }
	TSharedPtr<class FDSPlay> Script; TArray<FDSNoise> Noises; TArray<FDSBit> Bits; UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BitParts; UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BitMats;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun; UPROPERTY() TObjectPtr<USkyLightComponent> Sky; UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog; UPROPERTY() TObjectPtr<UPostProcessComponent> Post; TSharedPtr<class SWidget> Screen; UPROPERTY() TObjectPtr<class UMaterialParameterCollection> Weather;
	double RaidT = 0, GuardT = 0, SpawnT = 9, NeedsT = 0, FlowT = 0, DodgeT = 0, SafeT = 0, StillT = 0, StepT = 0, Dist = 18, Shake = 0, DeadT = 0, Pressure = 1, SkyT = 0, SearchFx = 0; bool bRun = false, bFlowOk = false; FVector DodgeDir, CamAt = FVector::ZeroVector, LeaveTo; TMap<FString, double> NestT; int32 SearchSpot = -1, Drops = 0; FString PendingArea; FDelegateHandle H[9];
	UPROPERTY() TMap<FString, TObjectPtr<UAudioComponent>> Beds; void StepSound(float Dt);
	UPROPERTY() TObjectPtr<UAudioComponent> Voice; TArray<FString> VoiceQ; void StepVoice();
	UPROPERTY() TObjectPtr<UStateTree> InfectedMind; UPROPERTY() TObjectPtr<UStateTree> SurvivorMind; UPROPERTY() TObjectPtr<UDSWorkplaces> Works; int32 WorkGen = 0; double FolkT = 0; FVector Lead = FVector::ForwardVector;
	void Think(ADSPerson* P, float Dt); void Sense(ADSPerson* Z, float Dt); bool Notices(const ADSPerson* Z, const ADSPerson* X, double Sight) const; double Pace(const ADSPerson* Z) const; bool Stalk(ADSPerson* Z, const FVector& To, double Speed, float Dt); bool ActDead(ADSPerson* Z, EDSDo D, float Dt);
	ADSPerson* Arrive(const FString& Id, const FVector& At, bool bSettle); void StepFolk(bool bNow); void LayWork(); void Watchful(ADSPerson* P); bool GoTo(ADSPerson* P, const FVector& To, double Speed, float Dt); bool TakePost(ADSPerson* P, const FString& Place, const FString& Act); bool AtPost(ADSPerson* P, double Speed, float Dt, bool bOnto = false);
	bool ActFriend(ADSPerson* P, EDSDo D, float Dt); bool ActRest(ADSPerson* P, bool bIndoors, double Speed, float Dt); bool ActWork(ADSPerson* P, double Speed, float Dt); void CallOut();
	void StepPlayer(float Dt); void StepNeeds(float Dt); bool BodyDue(const ADSPerson* P) const; void StepFriend(ADSPerson* P, float Dt); void StepDead(ADSPerson* Z, float Dt); void StepWorld(float Dt); void StepCamera(float Dt); void StepSky(float Dt, bool bNow); void StepBits(float Dt);
	void Swing(); void Shoot(); void MeleeLands(); void StartReload(); void FinishReload(); void Cycle(int32 D); void Wear(); void Rearm(); void LoseGear(ADSPerson* P); void QuickUse(); void CancelSearch(); void FinishSearch(); void Chop(double Range, double Arc, const FJson& W); FVector Assist(const FVector& Dir, double Cone, double Range) const;
	bool Route(const ADSPerson* Z, const FVector& To, FVector& Out) const; bool WalkTo(ADSPerson* P, const FVector& To, double Speed, float Dt); bool Reach(const ADSPerson* A, const ADSPerson* B) const; void Kill(ADSPerson* Z, const FVector& Dir); void Blast(const FVector& P, double R, double Dmg);
	void Spray(const FVector& P, const FVector& Dir, FLinearColor C, int32 N, bool bGlow); void Tracer(const FVector& A, const FVector& B); void Rumble(float Power, float Secs); FVector Offscreen(double A, double B) const; void ClearPeople(); void Hook(); void Unhook(); void GiveOrDrop(const FDSStore& Items, const FVector& At); void AutoDeposit(); void SetGate(bool bInstant); FDSSurvivor* Me() const;
};
