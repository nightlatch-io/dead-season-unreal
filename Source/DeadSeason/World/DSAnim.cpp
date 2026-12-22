#include "World/DSAnim.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "AnimationRuntime.h"

void FDSAnimProxy::PreUpdate(UAnimInstance* I, float Dt)
{
	FAnimInstanceProxy::PreUpdate(I, Dt);
	const UDSAnim* A = CastChecked<UDSAnim>(I);
	Base = A->Base; Old = A->Old; Over = A->Over; bUpperOnly = A->bUpper;
}
static void Sample(const FDSClip& C, FPoseContext& P)
{
	FAnimationPoseData D(P);
	C.Seq->GetAnimationPose(D, FAnimExtractContext(C.Time, false, {}, C.bLoop));
}
bool FDSAnimProxy::Evaluate(FPoseContext& Out)
{
	if (!Base.Seq) { Out.ResetToRefPose(); return true; }
	FPoseContext A(Out); Sample(Base, A);
	if (Old.Seq && Base.Weight < 1)
	{
		FPoseContext B(Out), M(Out); Sample(Old, B);
		const FAnimationPoseData DA(A), DB(B); FAnimationPoseData DM(M);
		FAnimationRuntime::BlendTwoPosesTogether(DA, DB, Base.Weight, DM);
		A = M;
	}
	if (!Over.Seq || Over.Weight <= 0) { Out = A; return true; }
	FPoseContext B(Out); Sample(Over, B);
	const FBoneContainer& Bones = Out.Pose.GetBoneContainer(); const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	const int32 Waist = Ref.FindBoneIndex(TEXT("spine_01"));
	TArray<float> W; W.SetNumUninitialized(Out.Pose.GetNumBones());
	for (const FCompactPoseBoneIndex I : Out.Pose.ForEachBoneIndex())
	{
		const int32 Mesh = Bones.MakeMeshPoseIndex(I).GetInt();
		W[I.GetInt()] = !bUpperOnly || Waist == INDEX_NONE || Mesh == Waist || Ref.BoneIsChildOf(Mesh, Waist) ? Over.Weight : 0;
	}
	const FAnimationPoseData DA(A), DB(B); FAnimationPoseData DO(Out);
	FAnimationRuntime::BlendTwoPosesTogetherPerBone(DA, DB, W, DO);
	return true;
}

const UAnimSequence* UDSAnim::Clip(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UAnimSequence>> Known;
	auto& K = Known.FindOrAdd(Name);
	if (!K.IsValid()) { K = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Anims/%s.%s"), Name, Name)); if (K.IsValid()) K->AddToRoot(); }
	return K.Get();
}
void UDSAnim::Loop(const UAnimSequence* S, float Rate)
{
	Base.Rate = Rate;
	if (!S || Base.Seq == S) return;
	const double L0 = Base.Seq ? Base.Seq->GetPlayLength() : 0, Phase = L0 > 0 ? Base.Time / L0 : 0;
	Old = Base; Base = { S, Phase * S->GetPlayLength(), Rate, Old.Seq ? 0.f : 1.f, true };     // keep the step in phase
}
void UDSAnim::Act(const UAnimSequence* S, float Length, bool bUpperOnly, bool bHold)
{
	if (!S || (bHoldEnd && Over.Seq)) return;
	Over = { S, 0, Length > 0 ? float(S->GetPlayLength() / Length) : 1.f, FMath::Max(Over.Weight, 0.05f), false }; bUpper = bUpperOnly; bHoldEnd = bHold;
}
void UDSAnim::NativeUpdateAnimation(float Dt)
{
	auto Step = [Dt](FDSClip& C) { if (!C.Seq) return; const double L = C.Seq->GetPlayLength(); C.Time += Dt * C.Rate; C.Time = C.bLoop ? FMath::Fmod(FMath::Max(C.Time, 0.0), FMath::Max(L, 0.01)) : FMath::Min(C.Time, L); };
	Step(Base); Step(Old); Step(Over);
	Base.Weight = FMath::Min(1.f, Base.Weight + Dt * 6);
	if (Base.Weight >= 1) Old.Seq = nullptr;
	if (!Over.Seq) return;
	const bool bEnding = !bHoldEnd && Over.Seq->GetPlayLength() - Over.Time < 0.15 * Over.Rate;
	Over.Weight = FMath::Clamp(Over.Weight + Dt * (bEnding ? -7.f : 12.f), 0.f, 1.f);
	if (bEnding && Over.Weight <= 0) Over = {};
}
