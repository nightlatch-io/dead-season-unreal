#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/DSData.h"
#include "DSPerson.generated.h"

class UDSAnim; class USkeletalMeshComponent; class UStaticMeshComponent; class USpotLightComponent; class UPointLightComponent; class ADSArea; enum class EDSStyle : uint8; class UMaterialInstanceDynamic;
enum class EDSKind : uint8 { Player, Friend, Dead };
enum class EDSMind : uint8 { Idle, Wander, Investigate, Chase, Attack, Special };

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
	void Animate(float Dt, bool bAiming); void Swing(float Length); void Fire(); void Reload(float Length); void Flinch(bool bHard); void Dash(); void Die(const FVector& Dir); void Freeze(bool b); void Fall();
	FVector Chest() const { return GetActorLocation() + FVector(0, 0, 120 * Size); } FVector Hand() const; FVector Muzzle() const; EDSStyle Style() const; float Contact() const; void Hitch(float Secs); void StopSwing();
	FString Id, Weapon; EDSKind Kind = EDSKind::Player; FJson Data; float Size = 1; bool bGone = false; double DeadFor = 0;
	FVector2D Vel = FVector2D::ZeroVector, Knock = FVector2D::ZeroVector; double Cooldown = 0; bool bLight = false;
	// what an infected has in mind
	EDSMind Mind = EDSMind::Idle; double Hp = 60, MaxHp = 60, T = 0, Lost = 0, Stuck = 0, SpecialCd = 0, SpecialT = 0, GroanT = 5, PathT = 0, BlockedT = 0, MeleeAt = -1, PlanT = 0; bool bRaid = false, bLeaving = false, bFar = false; FVector Goal = FVector::ZeroVector, Home = FVector::ZeroVector, RaidSpot = FVector::ZeroVector; FVector2D Rush = FVector2D::ZeroVector;
	// someone moved by another computer
	bool bRemote = false, bLeft = false; int32 NetId = 0, Acts = 0, ActKind = 0, SeenActs = -1; FVector WantAt = FVector::ZeroVector; FVector2D WantVel = FVector2D::ZeroVector; double WantYaw = 0, WantAge = 0;
	TWeakObjectPtr<ADSPerson> Target; TArray<FVector> Path; FVector PathTo = FVector::ZeroVector; FVector2D Slot = FVector2D::ZeroVector;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body; UPROPERTY() TObjectPtr<UStaticMeshComponent> Item; UPROPERTY() TObjectPtr<USpotLightComponent> Torch; UPROPERTY() TObjectPtr<UPointLightComponent> Lantern;
	UDSAnim* Anim() const;
private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins; float Flash = 0; FVector FallDir = FVector::ZeroVector; bool bLimp = false, bRested = false, bBackhand = false; double SwungAt = -9; FVector Barrel = FVector::ZeroVector; bool bLongGun = false, bGun = false;
};
