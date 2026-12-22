#include "World/DSAnim.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "AnimationRuntime.h"

void FDSAnimProxy::PreUpdate(UAnimInstance* I, float Dt)
{
	FAnimInstanceProxy::PreUpdate(I, Dt);
	const UDSAnim* A = CastChecked<UDSAnim>(I);
	Base = A->Base; Old = A->Old; Over = A->Over; bUpperOnly = A->bUpper; Strike = A->Hit;
}
static void Sample(const FDSClip& C, FPoseContext& P)
{
	FAnimationPoseData D(P);
	C.Seq->GetAnimationPose(D, FAnimExtractContext(C.Time, false, {}, C.bLoop));
	FTransform& Root = P.Pose[FCompactPoseBoneIndex(0)]; Root.SetTranslation(FVector(0, 0, Root.GetTranslation().Z));          // the game moves people, never the clip
}
bool FDSAnimProxy::Evaluate(FPoseContext& Out) { Blend(Out); if (Base.Seq) Strike.Pose(Out); return true; }
void FDSAnimProxy::Blend(FPoseContext& Out)
{
	if (!Base.Seq) { Out.ResetToRefPose(); return; }
	FPoseContext A(Out); Sample(Base, A);
	if (Old.Seq && Base.Weight < 1)
	{
		FPoseContext B(Out), M(Out); Sample(Old, B);
		const FAnimationPoseData DA(A), DB(B); FAnimationPoseData DM(M);
		FAnimationRuntime::BlendTwoPosesTogether(DA, DB, Base.Weight, DM);
		A = M;
	}
	if (!Over.Seq || Over.Weight <= 0) { Out = A; return; }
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
void UDSAnim::Upper(const UAnimSequence* S)
{
	if (S && !Over.Seq) { Over = { S, 0, 1, 0.05f, true }; bUpper = true; } else if (!S && Over.Seq && Over.bLoop) { Over.bLoop = false; Over.Time = Over.Seq->GetPlayLength(); }
}
void UDSAnim::Strike(EDSStyle S, float Length, bool bBack) { Hit.Style = S; Hit.Phase = 0; Hit.bBack = bBack; HitLen = FMath::Max(0.1f, Length); Pause = 0; if (!bHoldEnd) Over = {}; }
void UDSAnim::NativeUpdateAnimation(float Dt)
{
	if (Hit.Style != EDSStyle::None)
	{
		if (Pause > 0) Pause -= Dt; else if (HitLen > 0) Hit.Phase += Dt / HitLen; const bool bOut = HitLen < 0 || Hit.Phase > 0.86f; Hit.Weight = FMath::Clamp(Hit.Weight + Dt * (bOut ? -8.f : 14.f), 0.f, 1.f); Hit.Phase = FMath::Min(Hit.Phase, 1.f);
		if (bHoldEnd || (bOut && Hit.Weight <= 0)) { Hit.Style = EDSStyle::None; Hit.Weight = 0; }
	}
	auto Step = [Dt](FDSClip& C) { if (!C.Seq) return; const double L = C.Seq->GetPlayLength(); C.Time += Dt * C.Rate; C.Time = C.bLoop ? FMath::Fmod(FMath::Max(C.Time, 0.0), FMath::Max(L, 0.01)) : FMath::Min(C.Time, L); };
	Step(Base); Step(Old); Step(Over);
	Base.Weight = FMath::Min(1.f, Base.Weight + Dt * 6);
	if (Base.Weight >= 1) Old.Seq = nullptr;
	if (!Over.Seq) return;
	const bool bEnding = !bHoldEnd && !Over.bLoop && Over.Seq->GetPlayLength() - Over.Time < 0.15 * Over.Rate;
	Over.Weight = FMath::Clamp(Over.Weight + Dt * (bEnding ? -7.f : 12.f), 0.f, 1.f);
	if (bEnding && Over.Weight <= 0) Over = {};
}
