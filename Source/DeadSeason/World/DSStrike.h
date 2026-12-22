#pragma once
#include "CoreMinimal.h"
struct FPoseContext; struct FReferenceSkeleton;

/** How a weapon is swung. Both hands stay on long handles; the hips and shoulders lead the arms, and the hit lands when the weapon arrives. */
enum class EDSStyle : uint8 { None, OneHand, Bat, Overhead, Thrust };

struct FDSStrike
{
	EDSStyle Style = EDSStyle::None; float Phase = 0, Weight = 0; bool bBack = false;      // bBack: the return swing, from the other side
	bool bArmed = false, bGun = false; float Aim = 0;                                       // fingers close round whatever is held; Aim levels a gun
	static float Contact(EDSStyle S); static float Longest(EDSStyle S);
	void Pose(FPoseContext& Out) const;
};

/** Where a hand grips, measured from the skeleton itself so every body holds things properly. Component space of the rest pose, and the same turned into the hand's own space. */
struct FDSGrip { bool bOk = false; FVector Along, Fingers, Palm; FQuat Hand; FVector Local(const FVector& V) const { return Hand.UnrotateVector(V); } };
FDSGrip DSGripOf(const FReferenceSkeleton& Ref, bool bLeft);
