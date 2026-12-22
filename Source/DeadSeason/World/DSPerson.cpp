#include "World/DSPerson.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/DSAnim.h"
#include "World/DSStrike.h"
#include "PhysicsEngine/BodyInstance.h"
#include "World/DSArea.h"

ADSPerson::ADSPerson()
{
	PrimaryActorTick.bCanEverTick = false; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body")); Body->SetupAttachment(RootComponent); Body->SetRelativeRotation(FRotator(0, -90, 0)); Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered; Body->bEnableUpdateRateOptimizations = true;
	Item = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Item")); Item->SetupAttachment(Body); Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
UDSAnim* ADSPerson::Anim() const { return Cast<UDSAnim>(Body->GetAnimInstance()); }
void ADSPerson::Setup(EDSKind K, const FString& InId, float InScale)
{
	Kind = K; Id = InId; Size = InScale; FString Look = Id;
	Data = DSData::Entry(K == EDSKind::Dead ? TEXT("enemies") : TEXT("survivors"), Id);
	if (K == EDSKind::Dead)
	{
		const TCHAR* Walkers[] = { TEXT("zombie_a"), TEXT("zombie_b"), TEXT("zombie_c") }; Look = Id == TEXT("walker") ? Walkers[FMath::RandRange(0, 2)] : Id == TEXT("lurker") ? TEXT("zombie_c") : Id;
		Size = DSData::Num(Data, TEXT("scale"), 1) * FMath::FRandRange(0.95f, 1.05f); Size = FMath::Lerp(1.f, Size, 0.6f);
	}
	if (USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/People/%s/%s.%s"), *Look, *Look, *Look))) Body->SetSkeletalMesh(M); else UE_LOG(LogTemp, Error, TEXT("No body for %s"), *Look);
	Body->SetAnimInstanceClass(UDSAnim::StaticClass()); SetActorScale3D(FVector(Size));
	Item->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_r"));
	for (int32 I = 0; I < Body->GetNumMaterials(); ++I) if (const UMaterialInterface* M = Body->GetMaterial(I); M && !M->GetName().StartsWith(TEXT("MI_")))        // the shared look for this part, made by Tools/import.sh
	{ const FString N = TEXT("MI_") + M->GetName(); if (UMaterialInterface* L = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Looks/%s/%s.%s"), *Look, *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetMaterial(I, L); else UE_LOG(LogTemp, Warning, TEXT("%s has no shared look for %s"), *Look, *M->GetName()); }
	for (int32 I = 0; I < Body->GetNumMaterials(); ++I) if (UMaterialInstanceDynamic* D = Body->CreateDynamicMaterialInstance(I)) Skins.Add(D);
	if (K == EDSKind::Dead) return;
	Lantern = NewObject<UPointLightComponent>(this); Lantern->SetupAttachment(RootComponent); Lantern->SetRelativeLocation(FVector(35, 20, 150)); Lantern->SetLightColor(FLinearColor(1, 0.72, 0.42)); Lantern->SetIntensityUnits(ELightUnits::Candelas); Lantern->SetIntensity(0); Lantern->SetAttenuationRadius(750); Lantern->SetCastShadows(false); Lantern->RegisterComponent();
	if (K != EDSKind::Player) return;
	Torch = NewObject<USpotLightComponent>(this); Torch->SetupAttachment(RootComponent); Torch->SetRelativeLocation(FVector(30, 20, 140)); Torch->SetRelativeRotation(FRotator(-9, 0, 0)); Torch->SetLightColor(FLinearColor(1, 0.95, 0.85)); Torch->SetIntensityUnits(ELightUnits::Candelas); Torch->SetIntensity(140); Torch->SetAttenuationRadius(3600); Torch->SetOuterConeAngle(30); Torch->SetInnerConeAngle(12); Torch->SetVisibility(false); Torch->RegisterComponent();
}
void ADSPerson::Hold(const FString& W)
{
	if (W == Weapon) return;
	Weapon = W; const FJson D = DSData::Weapon(W); const FString M = DSData::Str(D, TEXT("model"), TEXT("none")); bGun = DSData::Has(D, TEXT("ammo")); bLongGun = bGun && M != TEXT("revolver");
	static const TMap<FString, FString> Looks = { {TEXT("knife"), TEXT("fish_knife")}, {TEXT("machete"), TEXT("machete")}, {TEXT("bat"), TEXT("baseball_bat")}, {TEXT("pipe"), TEXT("crowbar_01")}, {TEXT("axe"), TEXT("wooden_axe_03")}, {TEXT("pitchfork"), TEXT("rusted_spade_01")}, {TEXT("revolver"), TEXT("service_pistol")}, {TEXT("rifle"), TEXT("bolt_action_rifle_7_62")}, {TEXT("shotgun"), TEXT("bolt_action_rifle_7_62")}, {TEXT("crossbow"), TEXT("bolt_action_rifle_7_62")} };
	const FString* N = Looks.Find(M); UStaticMesh* S = N ? ADSArea::MeshOf(TEXT("Props/") + *N) : nullptr; Item->SetStaticMesh(S); if (!S) return;
	// lay the longest side of the model along the grip, handle end in the palm, and turn the edge (or a gun's sights) the right way
	const FBox B = S->GetBoundingBox(); const FVector Z = B.GetSize(); int32 Long = 0, Mid = 1; if (Z.Y > Z[Long]) { Long = 1; Mid = 0; } if (Z.Z > Z[Long]) { Mid = Long; Long = 2; } else if (Z.Z > Z[Mid]) Mid = 2;
	const USkeletalMesh* Sk = Body->GetSkeletalMeshAsset(); const FDSGrip G = Sk ? DSGripOf(Sk->GetRefSkeleton(), false) : FDSGrip(); if (!G.bOk) return; const bool bFlip = M == TEXT("pitchfork"); FVector A = FVector::ZeroVector, E = FVector::ZeroVector; A[Long] = bFlip ? -1 : 1; E[Mid] = B.GetCenter()[Mid] < 0 ? -1 : 1; if (bGun) { E = FVector::ZeroVector; E[Mid] = 1; }
	const FVector Along = G.Local(bGun ? G.Fingers : G.Along), Edge = G.Local(bGun ? G.Along : G.Fingers); const FQuat Q = FRotationMatrix::MakeFromXZ(Along, Edge).ToQuat() * FRotationMatrix::MakeFromXZ(A, E).ToQuat().Inverse();
	const double Sc = M == TEXT("axe") ? 1.3 : 1, At = bGun ? (bLongGun ? 0.3 : 0.2) : Style() == EDSStyle::Thrust ? 0.3 : Style() == EDSStyle::OneHand ? 0.12 : 0.2; FVector Grip = B.GetCenter(); Grip[Long] = bFlip ? FMath::Lerp(B.Max[Long], B.Min[Long], At) : FMath::Lerp(B.Min[Long], B.Max[Long], At); if (bGun) Grip[Mid] = FMath::Lerp(B.Min[Mid], B.Max[Mid], 0.35);
	Barrel = B.GetCenter(); Barrel[Long] = bFlip ? B.Min[Long] : B.Max[Long]; Item->SetRelativeScale3D(FVector(Sc)); Item->SetRelativeLocationAndRotation(G.Local(G.Palm) - Q.RotateVector(Grip * Sc), Q);
}
void ADSPerson::Carry(const FString& What)
{
	if (What == Load) return; Load = What; const FJson D = DSData::Entry(TEXT("loads"), What); UStaticMesh* S = D ? ADSArea::MeshOf(TEXT("Props/") + DSData::Str(D, TEXT("model"))) : nullptr;
	if (!Arms) { if (!S) return; Arms = NewObject<UStaticMeshComponent>(this); Arms->SetupAttachment(RootComponent); Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision); Arms->RegisterComponent(); }
	Arms->SetStaticMesh(S); Arms->SetVisibility(S != nullptr); if (!S) return; const FBox B = S->GetBoundingBox(); const FVector Z = B.GetSize(); const double K = DSData::Num(D, TEXT("size"), 0.5) * 100 / FMath::Max(1.0, Z.GetMax()); const FRotator R(0, Z.X > Z.Y ? 90 : 0, 0);
	Arms->SetRelativeScale3D(FVector(K)); Arms->SetRelativeLocationAndRotation(FVector(30 + FMath::Min(Z.X, Z.Y) * K / 2, 0, 112) - R.RotateVector(B.GetCenter() * K), R);
}
void ADSPerson::Lie(bool b)
{
	if (b == bLying) return; bLying = b; const FQuat Q = FRotator(0, -90, 0).Quaternion(); Body->SetRelativeLocationAndRotation(b ? FVector(88, 0, 14) : FVector::ZeroVector, b ? FRotator(90, 0, 0).Quaternion() * Q : Q);
}
EDSStyle ADSPerson::Style() const
{
	const FString N = DSData::Str(DSData::Weapon(Weapon), TEXT("style")), M = DSData::Str(DSData::Weapon(Weapon), TEXT("model")); if (Kind == EDSKind::Dead || M.IsEmpty() || M == TEXT("none") || DSData::Has(DSData::Weapon(Weapon), TEXT("ammo"))) return EDSStyle::None;
	return N == TEXT("two_hand") || M == TEXT("bat") ? EDSStyle::Bat : N == TEXT("overhead") || M == TEXT("axe") ? EDSStyle::Overhead : N == TEXT("thrust") || M == TEXT("pitchfork") ? EDSStyle::Thrust : EDSStyle::OneHand;
}
float ADSPerson::Contact() const { return Style() == EDSStyle::None ? 0.4f : FDSStrike::Contact(Style()); }
void ADSPerson::Hitch(float Secs) { if (auto* A = Anim()) A->Hitch(Secs); }
void ADSPerson::StopSwing() { MeleeAt = -1; if (auto* A = Anim()) A->Drop(); }
FVector ADSPerson::Muzzle() const { return Item->GetStaticMesh() ? Item->GetComponentTransform().TransformPosition(Barrel) : Hand(); }
FVector ADSPerson::Hand() const { return GetActorLocation() + GetActorForwardVector() * 60 + FVector(0, 0, 138 * Size); }
void ADSPerson::Move(const FVector2D& Dir, double Speed, float Dt, ADSArea* Area)
{
	Vel = Dir * Speed; const FVector P0 = GetActorLocation(); FVector Step = FVector((Vel + Knock) * 100 * Dt, 0); Knock = Knock.GetSafeNormal() * FMath::Max(0.0, Knock.Size() - Dt * 14); if (Step.IsNearlyZero(1e-5)) return;
	FCollisionQueryParams Q(NAME_None, false, this); const FCollisionShape C = FCollisionShape::MakeCapsule(28 * Size, 82 * Size); FVector P = P0; const FVector Up(0, 0, 92 * Size);
	for (int32 I = 0; I < 3 && Step.SizeSquared() > 1e-8; ++I)
	{
		FHitResult H; if (!GetWorld()->SweepSingleByObjectType(H, P + Up, P + Up + Step, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), C, Q)) { P += Step; break; }
		if (H.bStartPenetrating) { FVector N = H.Normal.GetSafeNormal2D(); if (N.IsNearlyZero()) N = (Area ? Area->Grid.Nearest(P) - P : -Step).GetSafeNormal2D(); P += N * FMath::Min(H.PenetrationDepth + 1.0, 12.0); Step = FVector::VectorPlaneProject(Step, N); continue; }
		P += Step * FMath::Max(0.f, H.Time - 0.02f); FVector N = H.ImpactNormal.GetSafeNormal2D(); if (N.IsNearlyZero()) N = H.Normal.GetSafeNormal2D(); Step = FVector::VectorPlaneProject(Step * (1 - H.Time), N); Step.Z = 0;
	}
	P.Z = 0; if (Area) { const FVector2D Hs = Area->HalfSize() * 100; P.X = FMath::Clamp(P.X, -Hs.Y, Hs.Y); P.Y = FMath::Clamp(P.Y, -Hs.X, Hs.X); }
	SetActorLocation(P); const double Moved = FVector::Dist2D(P, P0) / Dt / 100; Stuck = Speed * Dir.Size() > 0.5 && Moved < Speed * 0.2 ? Stuck + Dt : FMath::Max(0.0, Stuck - Dt * 2);
}
void ADSPerson::Face(const FVector& D, float Dt, double Rate) { if (!D.IsNearlyZero(0.01)) SetActorRotation(FRotator(0, FMath::RInterpTo(GetActorRotation(), FRotator(0, D.Rotation().Yaw, 0), Dt, Rate).Yaw, 0)); }
void ADSPerson::Animate(float Dt, bool bAiming)
{
	if (Flash > 0) { Flash = FMath::Max(0.f, Flash - Dt * 1.6f); for (auto& S : Skins) S->SetScalarParameterValue(TEXT("Flash"), Flash); }
	UDSAnim* A = Anim(); if (!A || bGone) return; A->Hit.bArmed = Kind != EDSKind::Dead && Item->GetStaticMesh() != nullptr; A->Hit.bGun = bGun;
	const double V = bLying ? 0 : Vel.Size(); const bool bReady = bGun && Kind != EDSKind::Dead && bAiming; A->Upper(Load.IsEmpty() ? nullptr : UDSAnim::Clip(TEXT("MF_Rifle_Idle_ADS"))); const TCHAR* Set = bLongGun ? TEXT("Rifle") : TEXT("Pistol");
	if (V < 0.15) { A->Loop(UDSAnim::Clip(bReady ? *FString::Printf(TEXT("MF_%s_Idle_ADS"), Set) : TEXT("MM_Idle")), Kind == EDSKind::Dead ? 0.6f : 1.f); return; }
	const double Rel = FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(Vel.Y, Vel.X)) - GetActorRotation().Yaw); const TCHAR* Way = FMath::Abs(Rel) < 55 ? TEXT("Fwd") : FMath::Abs(Rel) > 125 ? TEXT("Bwd") : Rel > 0 ? TEXT("Right") : TEXT("Left");
	const bool bWalk = V < 2.4 && !bReady; A->Loop(UDSAnim::Clip(*(bReady ? FString::Printf(TEXT("MF_%s_Jog_%s"), Set, Way) : FString::Printf(TEXT("MF_Unarmed_%s_%s"), bWalk ? TEXT("Walk") : TEXT("Jog"), Way))), float(FMath::Clamp(V / Size / (bWalk ? 1.9 : 4.6), 0.45, 1.6)));
}
void ADSPerson::Swing(float L)
{
	++Acts; ActKind = 1; auto* A = Anim(); if (!A) return; const double Now = GetWorld()->GetTimeSeconds(); bBackhand = Now - SwungAt < L + 0.35 && !bBackhand && Style() != EDSStyle::Overhead && Style() != EDSStyle::Thrust; SwungAt = Now; if (const EDSStyle St = Style(); St != EDSStyle::None) { A->Strike(St, L, bBackhand); return; }
	const TCHAR* S[] = { TEXT("MM_Attack_01"), TEXT("MM_Attack_02"), TEXT("MM_Attack_03") }; A->Act(UDSAnim::Clip(S[FMath::RandRange(0, 2)]), L, true);
}
void ADSPerson::Fire() { ++Acts; ActKind = 2; if (auto* A = Anim()) A->Act(UDSAnim::Clip(bLongGun ? TEXT("MM_Rifle_Fire") : TEXT("MM_Pistol_Fire")), 0.3f, true); }
void ADSPerson::Reload(float L) { ++Acts; ActKind = 3; if (auto* A = Anim()) A->Act(UDSAnim::Clip(bLongGun ? TEXT("MM_Rifle_Reload") : TEXT("MM_Pistol_Reload")), L, true); }
void ADSPerson::Dash() { ++Acts; ActKind = 4; if (auto* A = Anim()) A->Act(UDSAnim::Clip(TEXT("MM_Dash")), 0.45f, false); }
void ADSPerson::Flinch(bool bHard, const FVector& Way) { Flash = 0.12f; const bool bBehind = !Way.IsNearlyZero() && (GetActorForwardVector() | Way.GetSafeNormal2D()) > 0.35; if (auto* A = Anim()) A->Act(UDSAnim::Clip(bBehind ? TEXT("MM_HitReact_Back_Med_01") : bHard ? TEXT("MM_HitReact_Front_Hvy_01") : FMath::RandBool() ? TEXT("MM_HitReact_Front_Med_01") : TEXT("MM_HitReact_Front_Lgt_01")), 0, !bHard); }
void ADSPerson::Die(const FVector& D)
{
	if (bGone) return;
	Lie(false); Carry(FString()); bGone = true; Vel = FVector2D::ZeroVector; Body->bEnableUpdateRateOptimizations = false; const double Rel = FMath::Abs(FRotator::NormalizeAxis(D.Rotation().Yaw - GetActorRotation().Yaw));
	const TCHAR* F[] = { TEXT("MM_Death_Front_01"), TEXT("MM_Death_Front_02"), TEXT("MM_Death_Front_03") }; if (auto* A = Anim()) A->Act(UDSAnim::Clip(Rel > 100 ? F[FMath::RandRange(0, 2)] : TEXT("MM_Death_Back_01")), 0, false, true);
	FallDir = D.GetSafeNormal2D();
	if (Lantern) Lantern->SetVisibility(false); if (Torch) Torch->SetVisibility(false);
}
void ADSPerson::Fall()          // the clips stop half way down; physics lays the body on the ground, and there it stays
{
	if (!bLimp && DeadFor > 0.22 && Body->GetPhysicsAsset())
	{
		bLimp = true; Body->SetCollisionObjectType(ECC_PhysicsBody); Body->SetCollisionResponseToAllChannels(ECR_Ignore); Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block); Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Body->SetAllBodiesSimulatePhysics(true); Body->SetSimulatePhysics(true); Body->SetAllPhysicsLinearVelocity(FallDir * FMath::Clamp(Knock.Size() * 55, 60.0, 260.0)); Body->SetLinearDamping(0.5f); Body->SetAngularDamping(3.f);
		for (FBodyInstance* I : Body->Bodies) if (I) { I->SetMaxDepenetrationVelocity(150); I->SetUseCCD(true); } Body->WakeAllRigidBodies();
	}
	if (bLimp && !bRested && DeadFor > 4) { bRested = true; Body->PutAllRigidBodiesToSleep(); }
}
void ADSPerson::Freeze(bool b) { Body->bPauseAnims = b; }
