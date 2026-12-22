#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/DSData.h"
#include "StateTreeInstanceData.h"
#include "DSPerson.generated.h"

class UDSAnim; class USkeletalMeshComponent; class UStaticMeshComponent; class USpotLightComponent; class UPointLightComponent; class ADSArea; enum class EDSStyle : uint8; class UMaterialInstanceDynamic;
enum class EDSKind : uint8 { Player, Friend, Dead };
enum class EDSDo : uint8;

/** A body in the world: the player, a survivor or one of the infected. Holds looks and movement; ADSWorld decides what they do. */
UCLASS()
class ADSPerson : public AActor
{
	GENERATED_BODY()
public:
	ADSPerson();
	void Setup(EDSKind K, const FString& InId, float InScale = 1);
	void Hold(const FString& Weapon);
	/** Slide along anything solid; the ground is flat. Speed in m/s. */
	void Move(const FVector2D& Dir, double Speed, float Dt, ADSArea* Area);
	void Face(const FVector& Dir, float Dt, double Rate = 12);
	void Animate(float Dt, bool bAiming); void Swing(float Length); void Fire(); void Reload(float Length); void Flinch(bool bHard, const FVector& Way = FVector::ZeroVector); void Dash(); void Die(const FVector& Dir); void Freeze(bool b); void Fall();
	FVector Chest() const { return GetActorLocation() + FVector(0, 0, 120 * Size); } FVector Hand() const; FVector Muzzle() const; EDSStyle Style() const; float Contact() const; void Hitch(float Secs); void StopSwing();
	FString Id, Weapon; EDSKind Kind = EDSKind::Player; FJson Data; float Size = 1; bool bGone = false; double DeadFor = 0;
	FVector2D Vel = FVector2D::ZeroVector, Knock = FVector2D::ZeroVector; double Cooldown = 0; bool bLight = false;
	// what an infected has in mind
	EDSDo Doing = EDSDo(0); double Hp = 60, MaxHp = 60, T = 0, Lost = 0, Stuck = 0, SpecialCd = 0, SpecialT = -1, GroanT = 5, PathT = 0, BlockedT = 0, MeleeAt = -1, PlanT = 0; bool bRaid = false, bLeaving = false, bFar = false; FVector Goal = FVector::ZeroVector, Home = FVector::ZeroVector, RaidSpot = FVector::ZeroVector; FVector2D Rush = FVector2D::ZeroVector;
	bool bHeard = false, bStruck = false; double StrikeT = -1, StrikeLen = 1; FVector SeenAt = FVector::ZeroVector, Ring = FVector::ZeroVector;
	// and what one of the living does
	int32 Phase = 0, PostGen = -1; double PhaseT = 0, BeatT = 0, HitT = 0, ScareT = 0, NoWayT = 0, PostT = 0, LookT = 0; bool bStay = false, bWalking = false, bPost = false, bUp = false, bSettle = false, bAwake = false; FTransform Post; FString PostKey, Load; FVector Gaze = FVector::ForwardVector; TWeakObjectPtr<ADSPerson> Order;
	/** Something held in both arms (from work.json), and lying down. */
	void Carry(const FString& What); void Lie(bool b); bool Lying() const { return bLying; }
	UPROPERTY() FStateTreeInstanceData Brain;
	// someone moved by another computer
	bool bRemote = false, bLeft = false; int32 NetId = 0, Acts = 0, ActKind = 0, SeenActs = -1; FVector WantAt = FVector::ZeroVector; FVector2D WantVel = FVector2D::ZeroVector; double WantYaw = 0, WantAge = 0;
	TWeakObjectPtr<ADSPerson> Target; TArray<FVector> Path; FVector PathTo = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body; UPROPERTY() TObjectPtr<UStaticMeshComponent> Item; UPROPERTY() TObjectPtr<UStaticMeshComponent> Arms; UPROPERTY() TObjectPtr<USpotLightComponent> Torch; UPROPERTY() TObjectPtr<UPointLightComponent> Lantern;
	UDSAnim* Anim() const;
private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins; float Flash = 0; FVector FallDir = FVector::ZeroVector; bool bLying = false, bLimp = false, bRested = false, bBackhand = false; double SwungAt = -9; FVector Barrel = FVector::ZeroVector; bool bLongGun = false, bGun = false;
};
