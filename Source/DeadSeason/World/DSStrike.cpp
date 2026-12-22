#include "World/DSStrike.h"
#include "Animation/AnimNodeBase.h"
#include "ReferenceSkeleton.h"

static FTransform RefAt(const FReferenceSkeleton& R, int32 I) { FTransform T = FTransform::Identity; for (; I != INDEX_NONE; I = R.GetParentIndex(I)) T = T * R.GetRefBonePose()[I]; return T; }
FDSGrip DSGripOf(const FReferenceSkeleton& R, bool bLeft)
{
	FDSGrip G; const FString S = bLeft ? TEXT("_l") : TEXT("_r"); auto At = [&](const TCHAR* N) { return R.FindBoneIndex(FName(*(N + S))); }; const int32 H = At(TEXT("hand")), I = At(TEXT("index_01")), M = At(TEXT("middle_01")), P = At(TEXT("pinky_01")); if (H < 0 || I < 0 || M < 0 || P < 0) return G;
	const FTransform Hand = RefAt(R, H); const FVector A = RefAt(R, I).GetLocation(), B = RefAt(R, P).GetLocation(), C = RefAt(R, M).GetLocation(), W = Hand.GetLocation();
	G.Along = (A - B).GetSafeNormal(); G.Fingers = FVector::VectorPlaneProject(C - W, G.Along).GetSafeNormal(); const FVector Out = (G.Along ^ G.Fingers) * (bLeft ? 1 : -1); G.Palm = ((A + B) / 2 - W) * 0.82 + Out * 3.2; G.Hand = Hand.GetRotation(); G.bOk = true; return G;
}
float FDSStrike::Contact(EDSStyle S) { return S == EDSStyle::Overhead ? 0.50f : S == EDSStyle::Thrust ? 0.40f : S == EDSStyle::OneHand ? 0.42f : 0.45f; }
float FDSStrike::Longest(EDSStyle S) { return S == EDSStyle::Overhead ? 0.95f : S == EDSStyle::OneHand ? 0.52f : S == EDSStyle::Thrust ? 0.7f : 0.72f; }

struct FDSKey { float T; FVector Hand, Dir; float Yaw, Pitch, Hip, Fwd, Drop, Foot; };        // Hand: the lower hand on long handles, the only one otherwise. +Y ahead, -X the right side.
static const TArray<FDSKey>& Keys(EDSStyle S)
{
	static const TArray<FDSKey> Bat = {
		{ 0.00f, {-14, 24, 112}, {-0.45f, 0.45f, 0.77f},   8,   2,   4,  0, 0, 0 }, { 0.26f, {-20, 14, 128}, {-0.35f, -0.45f, 0.82f},  45, 2, 26, -4, 3, 0 }, { 0.37f, {-12, 26, 124}, {-0.93f, 0.25f, 0.12f}, 14, 6, -4, 4, 4, 1 },
		{ 0.45f, {  0, 25, 118}, {-0.05f, 0.98f, -0.17f}, -12,  8, -20,  8, 4, 1 }, { 0.54f, { 14, 22, 120}, { 0.85f, 0.45f, 0.05f}, -36, 6, -28, 9, 4, 1 }, { 0.68f, { 24, 12, 131}, { 0.55f, -0.70f, 0.45f}, -54, 2, -30, 7, 3, 1 }, { 1.00f, {-14, 24, 112}, {-0.45f, 0.45f, 0.77f}, 8, 2, 4, 0, 0, 0 } };
	static const TArray<FDSKey> One = {
		{ 0.00f, {-26, 14, 104}, {-0.20f, 0.80f, 0.55f},   6,   2,   2,  0, 0, 0 }, { 0.25f, {-34, -4, 146}, {-0.35f, -0.35f, 0.87f},  36, 0, 18, -3, 1, 0 }, { 0.35f, {-26, 28, 138}, {-0.55f, 0.55f, 0.63f}, 8, 6, 0, 4, 2, 1 },
		{ 0.42f, { -8, 42, 122}, { 0.10f, 0.96f, -0.10f}, -16,  8, -14,  8, 3, 1 }, { 0.56f, { 14, 30, 110}, { 0.80f, 0.45f, -0.35f}, -38, 8, -22, 8, 3, 1 }, { 1.00f, {-26, 14, 104}, {-0.20f, 0.80f, 0.55f}, 6, 2, 2, 0, 0, 0 } };
	static const TArray<FDSKey> Over = {
		{ 0.00f, { -6, 26, 106}, {-0.45f, 0.55f, 0.70f},   6,   2,   2,  0, 0, 0 }, { 0.32f, {  0, 12, 160}, {-0.10f, -0.62f, 0.75f},  12, -8, 6, -5, 0, 0 }, { 0.42f, {  2, 28, 148}, {-0.04f, 0.55f, 0.83f}, 4, 14, 0, 4, 3, 1 },
		{ 0.50f, {  2, 32, 112}, { 0.00f, 0.95f, -0.30f},  -4, 30,  -6,  9, 7, 1 }, { 0.62f, {  2, 28,  98}, { 0.00f, 0.78f, -0.62f},  -6, 34, -8, 9, 9, 1 }, { 1.00f, { -6, 26, 106}, {-0.45f, 0.55f, 0.70f}, 6, 2, 2, 0, 0, 0 } };
	static const TArray<FDSKey> Thrust = {
		{ 0.00f, {-22, -6, 108}, { 0.35f, 0.92f, 0.05f},  20,   2,   8,  0, 0, 0 }, { 0.24f, {-26, -18, 110}, { 0.42f, 0.90f, 0.04f},  32, 0, 16, -5, 2, 0 }, { 0.40f, { -8, 20, 116}, { 0.12f, 0.99f, 0.00f}, -14, 10, -10, 12, 5, 1 },
		{ 0.52f, { -8, 18, 115}, { 0.12f, 0.99f, 0.00f}, -12,  9,  -8, 11, 5, 1 }, { 1.00f, {-22, -6, 108}, { 0.35f, 0.92f, 0.05f}, 20, 2, 8, 0, 0, 0 } };
	return S == EDSStyle::Bat ? Bat : S == EDSStyle::Overhead ? Over : S == EDSStyle::Thrust ? Thrust : One;
}
static FDSKey At(const TArray<FDSKey>& K, float T)
{
	int32 I = 0; while (I < K.Num() - 2 && T > K[I + 1].T) ++I; const FDSKey &A = K[I], &B = K[I + 1]; float U = FMath::Clamp((T - A.T) / FMath::Max(1e-3f, B.T - A.T), 0.f, 1.f); if (I == 0) U = 1 - (1 - U) * (1 - U); else if (I == K.Num() - 2) U = FMath::SmoothStep(0.f, 1.f, U);
	const FDSKey &P = K[FMath::Max(0, I - 1)], &N = K[FMath::Min(K.Num() - 1, I + 2)]; auto L = [&](float FDSKey::* M) { return FMath::Lerp(A.*M, B.*M, U); };
	FDSKey O{ T, FMath::CubicInterp(A.Hand, (B.Hand - P.Hand) * 0.35, B.Hand, (N.Hand - A.Hand) * 0.35, double(U)), FVector::SlerpVectorToDirection(A.Dir.GetSafeNormal(), B.Dir.GetSafeNormal(), U).GetSafeNormal(), L(&FDSKey::Yaw), L(&FDSKey::Pitch), L(&FDSKey::Hip), L(&FDSKey::Fwd), L(&FDSKey::Drop), L(&FDSKey::Foot) }; return O;
}
/** A working copy of the pose in component space; parents always come before their children. */
struct FBody
{
	FPoseContext& Out; const FBoneContainer& Bones; TArray<FTransform> L, C; TArray<int32> Up;
	explicit FBody(FPoseContext& O) : Out(O), Bones(O.Pose.GetBoneContainer()) { const int32 N = O.Pose.GetNumBones(); L.SetNum(N); C.SetNum(N); Up.SetNum(N); for (const FCompactPoseBoneIndex I : O.Pose.ForEachBoneIndex()) { L[I.GetInt()] = O.Pose[I]; Up[I.GetInt()] = Bones.GetParentBoneIndex(I).GetInt(); } Fix(0); }
	int32 Find(const TCHAR* N) const { const int32 M = Bones.GetPoseBoneIndexForBoneName(FName(N)); return M == INDEX_NONE ? -1 : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(M)).GetInt(); }
	void Fix(int32 From) { for (int32 I = From; I < L.Num(); ++I) C[I] = Up[I] < 0 ? L[I] : L[I] * C[Up[I]]; }
	void Set(int32 I, const FTransform& T) { L[I] = Up[I] < 0 ? T : T.GetRelativeTransform(C[Up[I]]); L[I].NormalizeRotation(); Fix(I); }
	void Turn(int32 I, const FQuat& Q) { if (I < 0) return; FTransform T = C[I]; T.SetRotation((Q * T.GetRotation()).GetNormalized()); Set(I, T); }
	void SetRot(int32 I, const FQuat& Q) { if (I < 0) return; FTransform T = C[I]; T.SetRotation(Q); Set(I, T); }
	/** Two bones reach for a point; the joint between them bends towards Pole. */
	void Reach(int32 A, int32 B, int32 E, FVector To, const FVector& Pole)
	{
		const FVector S = C[A].GetLocation(); const double La = FVector::Dist(S, C[B].GetLocation()), Lb = FVector::Dist(C[B].GetLocation(), C[E].GetLocation()); FVector D = To - S; const double Len = FMath::Clamp(D.Size(), FMath::Abs(La - Lb) + 1, (La + Lb) * 0.995); D = D.GetSafeNormal(); To = S + D * Len;
		const FVector Side = FVector::VectorPlaneProject(Pole, D).GetSafeNormal(); const double X = (La * La - Lb * Lb + Len * Len) / (2 * Len); const FVector J = S + D * X + Side * FMath::Sqrt(FMath::Max(0.0, La * La - X * X));
		Turn(A, FQuat::FindBetweenVectors(C[B].GetLocation() - S, J - S)); Turn(B, FQuat::FindBetweenVectors(C[E].GetLocation() - C[B].GetLocation(), To - C[B].GetLocation()));
	}
};
/** Close a hand round a handle: the palm goes to Palm, the handle runs along Dir, and the wrist stays as straight as it can. */
static void Grab(FBody& B, const FDSGrip& G, bool bLeft, const FVector& Palm, const FVector& Dir, const FVector& Pole)
{
	const TCHAR* S = bLeft ? TEXT("_l") : TEXT("_r"); const int32 U = B.Find(*FString::Printf(TEXT("upperarm%s"), S)), F = B.Find(*FString::Printf(TEXT("lowerarm%s"), S)), H = B.Find(*FString::Printf(TEXT("hand%s"), S)); if (U < 0 || F < 0 || H < 0) return;
	FQuat M = FQuat::Identity; for (int32 I = 0; I < 3; ++I)
	{
		FVector Fore = FVector::VectorPlaneProject(I ? B.C[H].GetLocation() - B.C[F].GetLocation() : Palm - B.C[U].GetLocation(), Dir).GetSafeNormal(); if (Fore.IsNearlyZero()) Fore = FVector::VectorPlaneProject(FVector(0, 1, 0), Dir).GetSafeNormal();
		M = FRotationMatrix::MakeFromXZ(Dir, Fore).ToQuat() * FRotationMatrix::MakeFromXZ(G.Along, G.Fingers).ToQuat().Inverse(); B.Reach(U, F, H, Palm - M.RotateVector(G.Palm), Pole);
	}
	B.SetRot(H, M * G.Hand);
}
static void Curl(FBody& B, const FDSGrip& G, bool bLeft, double Amount)
{
	const TCHAR* S = bLeft ? TEXT("l") : TEXT("r"); const int32 H = B.Find(*FString::Printf(TEXT("hand_%s"), S)); if (H < 0) return; const FVector Axis = (B.C[H].GetRotation() * G.Hand.Inverse()).RotateVector(G.Along); static const double Deg[] = { 52, 62, 44 };
	for (const TCHAR* N : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") }) for (int32 K = 0; K < 3; ++K) B.Turn(B.Find(*FString::Printf(TEXT("%s_%02d_%s"), N, K + 1, S)), FQuat(Axis, FMath::DegreesToRadians(Deg[K] * Amount * (bLeft ? 1 : -1))));
}
void FDSStrike::Pose(FPoseContext& Out) const
{
	const bool bHit = Style != EDSStyle::None && Weight > 0.001f; if (!bHit && !bArmed) return; const FReferenceSkeleton& Ref = Out.Pose.GetBoneContainer().GetReferenceSkeleton(); const FDSGrip Gr = DSGripOf(Ref, false), Gl = DSGripOf(Ref, true); if (!Gr.bOk || !Gl.bOk) return; FBody B(Out);
	if (bHit)
	{
		const TArray<FTransform> Was = B.L; FDSKey K = At(Keys(Style), Phase); const bool bTwo = Style != EDSStyle::OneHand;
		if (bBack) { K.Yaw = -K.Yaw * 0.9f; K.Hip = -K.Hip; K.Hand.X = -K.Hand.X * 0.7 - 4; K.Dir.X = -K.Dir.X; }
		const int32 Hip = B.Find(TEXT("pelvis")); struct FLeg { int32 A, B, E; FTransform Foot; FVector Knee; } Leg[2]; const TCHAR* Sd[] = { TEXT("l"), TEXT("r") };
		for (int32 I = 0; I < 2; ++I) { Leg[I].A = B.Find(*FString::Printf(TEXT("thigh_%s"), Sd[I])); Leg[I].B = B.Find(*FString::Printf(TEXT("calf_%s"), Sd[I])); Leg[I].E = B.Find(*FString::Printf(TEXT("foot_%s"), Sd[I])); if (Leg[I].E >= 0) Leg[I].Foot = B.C[Leg[I].E]; Leg[I].Knee = FVector(I ? -0.15 : 0.15, 1, 0); }
		const FQuat Hq(FVector::UpVector, FMath::DegreesToRadians(K.Hip)); if (Hip >= 0) { FTransform T = B.C[Hip]; T.SetRotation(Hq * T.GetRotation()); T.AddToTranslation(FVector(0, K.Fwd, -K.Drop)); B.Set(Hip, T); }
		// the front foot steps in and lands before the hit; the back foot turns on its toes
		for (int32 I = 0; I < 2; ++I) if (Leg[I].A >= 0 && Leg[I].B >= 0 && Leg[I].E >= 0) { FVector To = Leg[I].Foot.GetLocation(); const bool bFront = (I == 0) != bBack; if (bFront) To += FVector(0, 20 * K.Foot, K.Foot > 0 && K.Foot < 1 ? 7 * FMath::Sin(PI * K.Foot) : 0); else To += FVector(0, -6 * K.Foot, 3 * K.Foot); B.Reach(Leg[I].A, Leg[I].B, Leg[I].E, To, Leg[I].Knee); B.SetRot(Leg[I].E, FQuat(FVector::UpVector, FMath::DegreesToRadians(bFront ? 0 : K.Hip * 0.8)) * Leg[I].Foot.GetRotation()); }
		const TCHAR* Sp[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") }; for (const TCHAR* N : Sp) B.Turn(B.Find(N), FQuat(FVector::UpVector, FMath::DegreesToRadians((K.Yaw - K.Hip) / 3)) * FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(-K.Pitch / 3)));
		for (const TCHAR* N : { TEXT("neck_01"), TEXT("head") }) B.Turn(B.Find(N), FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(K.Pitch * 0.4)) * FQuat(FVector::UpVector, FMath::DegreesToRadians(-K.Yaw * 0.45)));
		if (Style == EDSStyle::OneHand) Grab(B, Gr, false, K.Hand, K.Dir, FVector(-0.6, -0.5, -0.8));
		else if (Style == EDSStyle::Thrust) { Grab(B, Gr, false, K.Hand, K.Dir, FVector(-0.7, -0.6, -0.5)); Grab(B, Gl, true, K.Hand + K.Dir * 36, K.Dir, FVector(0.6, -0.2, -0.9)); }
		else { Grab(B, Gl, true, K.Hand, K.Dir, FVector(0.75, -0.2, -0.75)); Grab(B, Gr, false, K.Hand + K.Dir * (Style == EDSStyle::Overhead ? 20 : 11), K.Dir, FVector(-0.75, -0.2, -0.75)); }
		if (bTwo) Curl(B, Gl, true, 1);
		if (Weight < 0.999f) { for (int32 I = 0; I < B.L.Num(); ++I) { FTransform T; T.Blend(Was[I], B.L[I], Weight); B.L[I] = T; } B.Fix(0); }
	}
	if (bArmed) Curl(B, Gr, false, bGun ? 0.8 : 1);
	for (const FCompactPoseBoneIndex I : Out.Pose.ForEachBoneIndex()) Out.Pose[I] = B.L[I.GetInt()];
}
