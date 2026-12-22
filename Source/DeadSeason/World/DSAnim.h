#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "World/DSStrike.h"
#include "DSAnim.generated.h"

class UAnimSequence;

/** One playing clip. */
struct FDSClip { const UAnimSequence* Seq = nullptr; double Time = 0; float Rate = 1, Weight = 0; bool bLoop = true; };

USTRUCT()
struct FDSAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()
	FDSAnimProxy() = default;
	FDSAnimProxy(UAnimInstance* I) : FAnimInstanceProxy(I) {}
	virtual void PreUpdate(UAnimInstance* I, float Dt) override;
	virtual bool Evaluate(FPoseContext& Out) override;
	FDSClip Base, Old, Over; bool bUpperOnly = true; FDSStrike Strike;
private:
	void Blend(FPoseContext& Out);
};

/** Small animation player in code: a looping body clip that cross-fades, and a one-shot action on top (whole body or from the waist up). */
UCLASS(Transient)
class UDSAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	/** Loop this clip, fading from whatever plays now. */
	void Loop(const UAnimSequence* Seq, float Rate = 1);
	/** Play once over the loop. Length 0 keeps the clip's own speed. bHold stays on the last frame (death). */
	void Act(const UAnimSequence* Seq, float Length = 0, bool bUpperOnly = true, bool bHold = false);
	/** Keep the arms in this pose over whatever the legs do, until told otherwise with nullptr. */
	void Upper(const UAnimSequence* Seq);
	/** Swing what is held. Length in seconds. */
	void Strike(EDSStyle Style, float Length, bool bBack); void Hitch(float Secs) { Pause = Secs; } void Drop() { if (Hit.Style != EDSStyle::None) HitLen = -1; }
	FDSStrike Hit;
	bool Acting() const { return Over.Seq != nullptr; }
	static const UAnimSequence* Clip(const TCHAR* Name);       // from /Game/Anims
protected:
	virtual void NativeUpdateAnimation(float Dt) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FDSAnimProxy(this); }
	friend struct FDSAnimProxy;
	FDSClip Base, Old, Over; bool bUpper = true, bHoldEnd = false; float HitLen = 0, Pause = 0;
};
