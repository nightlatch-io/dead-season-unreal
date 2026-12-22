#include "World/DSArea.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "AssetRegistry/AssetRegistryModule.h"

using namespace DSData;
static const FLinearColor White = FLinearColor::White;
static FLinearColor Hex(const FString& H, FLinearColor D) { return H.IsEmpty() ? D : FLinearColor(FColor::FromHex(H)) * 2.2f; }       // textures are dark already: tint, don't bury

FVector ADSArea::FFrame::At(double X, double Z, double H) const { return O + FRotator(0, Yaw, 0).RotateVector(ToWorld(FVector2D(X, Z), H)); }

ADSArea::ADSArea() { PrimaryActorTick.bCanEverTick = false; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); RootComponent->SetMobility(EComponentMobility::Movable); }

UStaticMesh* ADSArea::MeshOf(const FString& Folder)       // folders hold exactly one mesh, whatever its file is called
{
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Known;
	auto& K = Known.FindOrAdd(Folder);
	if (!K.IsValid())
	{
		auto& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
		Reg.ScanPathsSynchronous({ TEXT("/Game/") + Folder });
#endif
		TArray<FAssetData> A; Reg.GetAssetsByPath(*(TEXT("/Game/") + Folder), A, true);
		for (const FAssetData& D : A) if (D.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName()) K = Cast<UStaticMesh>(D.GetAsset());
		if (K.IsValid()) K->AddToRoot(); else UE_LOG(LogTemp, Error, TEXT("No model in %s"), *Folder);
	}
	return K.Get();
}
UMaterialInterface* ADSArea::Surface(const TCHAR* Name) { return LoadObject<UMaterialInterface>(nullptr, *(Name[0] == 'M' ? FString::Printf(TEXT("/Game/Materials/%s.%s"), Name, Name) : FString::Printf(TEXT("/Game/Surfaces/MI_%s.MI_%s"), Name, Name))); }
UMaterialInterface* ADSArea::Tinted(const TCHAR* Mat, FLinearColor C, double Size)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Surface(Mat), this);
	if (Mat[0] == 'M') M->SetVectorParameterValue(TEXT("Color"), C); else { M->SetVectorParameterValue(TEXT("Tint"), C); M->SetScalarParameterValue(TEXT("Size"), Size); }
	Keep.Add(M); return M;
}
void ADSArea::NewUnit(bool bRoof) { Unit = Units.AddDefaulted(); Units[Unit].bRoof = bRoof; }
UStaticMeshComponent* ADSArea::Add(UStaticMesh* M, const FTransform& T, UMaterialInterface* Mat, bool bSolid)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this); C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(M); if (Mat) C->SetMaterial(0, Mat);
	C->SetupAttachment(RootComponent); C->SetRelativeTransform(T);
	C->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision); C->SetCollisionObjectType(ECC_WorldStatic); C->SetCollisionResponseToAllChannels(bSolid ? ECR_Block : ECR_Ignore);
	C->RegisterComponent();
	if (!Group.IsEmpty()) Groups.FindOrAdd(Group).Add(C);
	if (Units.IsValidIndex(Unit)) { Units[Unit].Parts.Add(C); Units[Unit].Box += C->Bounds.GetBox(); }
	return C;
}
void ADSArea::Solid(const FVector& C, FVector2D H, double Yaw) { Grid.Block(C, H, Yaw); Blocks.Emplace(Group, C, H, Yaw); }
UStaticMeshComponent* ADSArea::Box(const FFrame& F, FVector Z, FVector A, const TCHAR* Mat, FLinearColor Tint, bool bSolid, FRotator Turn, const TCHAR* Shape)
{
	const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape);
	const FTransform T((FRotator(0, F.Yaw, 0).Quaternion() * Turn.Quaternion()), F.At(A.X, A.Y, A.Z), FVector(Z.Y, Z.X, Z.Z));
	const double Tile = FMath::GetMappedRangeValueClamped(FVector2D(1, 12), FVector2D(120, 320), Z.GetMax());
	UStaticMeshComponent* C = Add(LoadObject<UStaticMesh>(nullptr, *Path), T, Tinted(Mat, Tint, Tile), bSolid);
	if (bSolid && A.Z - Z.Z / 2 < 1.5) Solid(T.GetLocation(), FVector2D(Z.Y, Z.X) * 50, F.Yaw + Turn.Yaw);     // lintels and roofs don't stop anyone
	return C;
}
UStaticMeshComponent* ADSArea::Model(const FFrame& F, const FString& Name, double X, double Z, double Yaw, double Biggest, bool bSolid, double H)
{
	UStaticMesh* M = MeshOf(TEXT("Props/") + Name); if (!M) return nullptr;
	const FBox B = M->GetBoundingBox(); const double K = Biggest > 0 ? Biggest * 100 / B.GetSize().GetMax() : 1; const FRotator Rot(0, F.Yaw + Yaw, 0); const FVector C = B.GetCenter();
	const FVector P = F.At(X, Z, H);
	UStaticMeshComponent* Out = Add(M, FTransform(Rot, P - Rot.RotateVector(FVector(C.X, C.Y, B.Min.Z)) * K, FVector(K)), nullptr, bSolid);
	if (bSolid) Solid(P, FVector2D(B.GetExtent().X, B.GetExtent().Y) * K, Rot.Yaw);
	return Out;
}
void ADSArea::Light(const FVector& P, FLinearColor C, float Power, float Radius, bool bFire)
{
	UPointLightComponent* L = NewObject<UPointLightComponent>(this); L->SetupAttachment(RootComponent); L->SetRelativeLocation(P); L->SetLightColor(C); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(Power); L->SetAttenuationRadius(Radius);
	L->SetCastShadows(!bFire); L->SetMobility(EComponentMobility::Movable); L->ComponentTags.Add(*FString::SanitizeFloat(Power)); L->RegisterComponent(); (bFire ? Fires : Lamps).Add(L); if (!Group.IsEmpty()) Groups.FindOrAdd(Group).Add(L);
}
void ADSArea::Clear(const FString& G)
{
	if (auto* L = Groups.Find(G)) for (USceneComponent* C : *L)
	{
		for (FDSUnit& U : Units) if (const int32 I = U.Parts.Find(Cast<UStaticMeshComponent>(C)); I != INDEX_NONE) { U.Parts.RemoveAt(I); if (U.Mats.IsValidIndex(I)) U.Mats.RemoveAt(I); }
		if (auto* P = Cast<UPointLightComponent>(C)) { Lamps.Remove(P); Fires.Remove(P); }
		C->DestroyComponent();
	}
	Groups.Remove(G);
	for (int32 I = Blocks.Num() - 1; I >= 0; --I) if (Blocks[I].Get<0>() == G) { Grid.Block(Blocks[I].Get<1>(), Blocks[I].Get<2>(), Blocks[I].Get<3>(), false); Blocks.RemoveAt(I); }
	Heat.RemoveAll([](const FDSHeat& H) { return H.bHearth; });
}

// ---------------------------------------------------------------- buildings
void ADSArea::House(const FFrame& F, double W, double D, double H, const TCHAR* WM, FLinearColor WC, const TCHAR* RM, FLinearColor RC, bool bBoarded, bool bRuined, const FString& Furnish)
{
	const double T = 0.22, Door = 2.2, Wall = FMath::Min(H, 3.2); const FLinearColor Trim(0.55, 0.5, 0.45), Glass(0.012, 0.016, 0.02);
	const FBox Room(FVector(-D / 2, -W / 2, -1) * 100, FVector(D / 2, W / 2, 6) * 100); const FTransform Frame(FRotator(0, F.Yaw, 0), F.O);
	auto Unit2 = [&](bool bRoof) { NewUnit(bRoof); Units[Unit].Room = Room; Units[Unit].RoomFrame = Frame; };
	Unit = -1; Box(F, { W, D, 0.12 }, { 0, 0, -0.045 }, TEXT("old_wood_floor"), White, false);
	auto Window = [&](double X, double Z, bool bSide)
	{
		const double O = 0.14; const FVector Z1 = bSide ? FVector(T + O, 1.5, 1.35) : FVector(1.5, T + O, 1.35), Z2 = bSide ? FVector(T + O + 0.02, 1.2, 1.05) : FVector(1.2, T + O + 0.02, 1.05), At(X, Z, 1.75);
		Box(F, Z1, At, TEXT("weathered_planks"), Trim, false); Box(F, Z2, At, TEXT("M_Flat"), Glass, false);
		Box(F, bSide ? FVector(T + O + 0.05, 0.07, 1.1) : FVector(0.07, T + O + 0.05, 1.1), At, TEXT("weathered_planks"), Trim, false);
		if (bBoarded) for (int32 I = 0; I < 3; ++I) Box(F, bSide ? FVector(T + 0.24, 1.9, 0.2) : FVector(1.9, T + 0.24, 0.2), At + FVector(0, 0, (I - 1) * 0.42), TEXT("old_planks_02"), White, false, FRotator(0, 0, 0) + (bSide ? FRotator(R.FRandRange(-9, 9), 0, 0) : FRotator(0, 0, R.FRandRange(-9, 9))));
	};
	Unit2(false); Box(F, { W, T, Wall }, { 0, -D / 2, Wall / 2 }, WM, WC); for (double X = -W / 2 + 2; X <= W / 2 - 1.8; X += 3.4) Window(X, -D / 2, false);
	for (const int32 K : { -1, 1 })
	{
		const double Hh = bRuined && K > 0 ? Wall * 0.45 : Wall; Unit2(false); Box(F, { T, D, Hh }, { K * W / 2, 0, Hh / 2 }, WM, WC);
		if (Hh > 3) for (double Z = -D / 2 + 2; Z <= D / 2 - 1.8; Z += 3.4) Window(K * W / 2, Z, true);
	}
	Unit2(false); const double Seg = (W - Door) / 2;
	for (const int32 K : { -1, 1 }) { Box(F, { Seg, T, Wall }, { K * (Door + Seg) / 2, D / 2, Wall / 2 }, WM, WC); Box(F, { 0.18, 0.4, 2.6 }, { K * Door / 2, D / 2, 1.3 }, TEXT("weathered_planks"), Trim, false); if (Seg > 2.4) Window(K * (Door + Seg) / 2, D / 2, false); }
	Box(F, { Door + 0.36, 0.42, FMath::Max(0.3, Wall - 2.6) }, { 0, D / 2, 2.6 + FMath::Max(0.3, Wall - 2.6) / 2 }, WM, WC, false);
	Unit2(true);                                                   // gable roof, ridge along the longer side
	const bool bLong = W >= D; const double Span = (bLong ? D : W) + 1, Run = (bLong ? W : D) + 0.9, Rise = Span * 0.33, Slope = FMath::Sqrt(FMath::Square(Span / 2) + Rise * Rise), Deg = FMath::RadiansToDegrees(FMath::Atan2(Rise, Span / 2));
	for (const int32 K : { -1, 1 })
	{
		if (bRuined && K > 0) { for (int32 I = 0; I < 5; ++I) Box(F, bLong ? FVector(0.14, Slope, 0.16) : FVector(Slope, 0.14, 0.16), bLong ? FVector((I - 2) * Run / 5, Span / 4, Wall + Rise / 2) : FVector(Span / 4, (I - 2) * Run / 5, Wall + Rise / 2), TEXT("old_planks_02"), White, false, bLong ? FRotator(Deg, 0, 0) : FRotator(0, 0, Deg)); continue; }
		Box(F, bLong ? FVector(Run, Slope + 0.1, 0.16) : FVector(Slope + 0.1, Run, 0.16), bLong ? FVector(0, K * Span / 4, Wall + Rise / 2) : FVector(K * Span / 4, 0, Wall + Rise / 2), RM, RC, false, bLong ? FRotator(K * Deg, 0, 0) : FRotator(0, 0, K * Deg));
	}
	for (const int32 K : { -1, 1 }) for (int32 I = 0; I < 5; ++I)       // stepped gable ends, hidden under the slope
	{ const double Y = (I + 0.5) / 5, L = (Span - 1) * (1 - Y); const FVector P = bLong ? FVector(K * W / 2, 0, Wall + Rise * Y * 0.88) : FVector(0, K * D / 2, Wall + Rise * Y * 0.88); Box(F, bLong ? FVector(T, L, Rise / 5) : FVector(L, T, Rise / 5), P, WM, WC, false); }
	Box(F, { 0.7, 0.7, 1.7 }, { W * 0.3, -D * 0.22, Wall + Rise + 0.1 }, TEXT("red_brick"), White, false);
	Unit = -1;
	auto Roll = [&](double Px, double Pz, double Hh, bool bAcross, FLinearColor C) { NewUnit(); Units[Unit].Room = Room; Units[Unit].RoomFrame = Frame; const FVector Sz(0.8, 1.86, Hh > 0.2 ? 0.14 : 0.06); Box(F, bAcross ? FVector(Sz.Y, Sz.X, Sz.Z) : Sz, { Px, Pz, Hh }, TEXT("damaged_plaster"), C, false); Unit = -1; };
	auto Put = [&](const TCHAR* N, double X, double Z, double Yaw, double Big = 0) { NewUnit(); Units[Unit].Room = Room; Units[Unit].RoomFrame = Frame; Model(F, N, X, Z, Yaw, Big); Unit = -1; };
	const double X = W / 2 - 0.8, Z = D / 2 - 0.8;
	if (Furnish == TEXT("home")) { Put(TEXT("vintage_day_bed"), -X + 0.5, -Z + 0.4, 0, 2.1); Put(TEXT("barrel_stove"), W * 0.3, -Z + 0.1, 180); Put(TEXT("painted_wooden_table"), 2, 0, 0, 1.6); Put(TEXT("painted_wooden_chair_01"), 2.2, 1.2, 180); Put(TEXT("wooden_bookshelf_worn"), 0, -Z + 0.2, 0); Put(TEXT("sofa_02"), X - 0.3, 0.5, 90, 2.0); Roll(-3.6, -2.9, 0.05, false, FLinearColor(0.16, 0.17, 0.10)); Roll(-2.2, -2.9, 0.05, false, FLinearColor(0.20, 0.10, 0.08)); Roll(-5.6, 1.2, 0.05, true, FLinearColor(0.10, 0.13, 0.18)); Roll(-5.6, 2.8, 0.05, true, FLinearColor(0.22, 0.18, 0.12)); }          // bedrolls, where work.json has people sleep
	else if (Furnish == TEXT("garage")) { Put(TEXT("metal_tool_chest"), X, -Z, 0); Put(TEXT("worn_metal_rack"), 0, -Z + 0.1, 0, 2.0); Put(TEXT("propane_tank"), -X, -Z, 0); Put(TEXT("rusted_wheel_rim_01"), X, 1, 20); }
	else if (Furnish == TEXT("beds")) for (int32 I = 0; I < 3; ++I) { const double Bx = -X + 1 + I * (2 * X - 2) / 2; Put(TEXT("old_bed_frame"), Bx, -Z + 0.6, 0, 2.0); Roll(Bx, -Z + 0.6, 0.38, false, FLinearColor(0.42, 0.38, 0.30)); }
	else if (Furnish == TEXT("work")) { Put(TEXT("WoodenTable_01"), 0, -Z + 0.2, 0, 1.9); Put(TEXT("metal_tool_chest"), X, -Z, 0); }
	else { Put(TEXT("WoodenTable_01"), -1, -Z + 0.6, 0, 1.7); Put(TEXT("electric_stove"), X, -Z + 0.1, 0); Put(TEXT("drawer_cabinet"), -X, 0.3, 90); }
}

void ADSArea::Building(const FString& B, int32 L, bool bWorks, const FFrame& F)
{
	const TCHAR* Planks = TEXT("weathered_planks"); const TCHAR* Iron = TEXT("rusty_corrugated_iron"); NewUnit();
	auto Posts = [&](double W, double D, double H) { for (const int32 I : { -1, 1 }) for (const int32 K : { -1, 1 }) Box(F, { 0.2, 0.2, H }, { I * W / 2, K * D / 2, H / 2 }, TEXT("rough_wood")); };
	auto Shed = [&](double W, double D, double H, const TCHAR* WM, const TCHAR* RM, bool bOpen)
	{
		Posts(W, D, H + 0.2); Box(F, { W, 0.12, H }, { 0, -D / 2, H / 2 }, WM); NewUnit(); for (const int32 I : { -1, 1 }) { Box(F, { 0.12, D, H }, { I * W / 2, 0, H / 2 }, WM); NewUnit(); }
		if (!bOpen) { for (const int32 I : { -1, 1 }) Box(F, { (W - 1.6) / 2, 0.12, H }, { I * (W + 1.6) / 4, D / 2, H / 2 }, WM); NewUnit(); }
		Units[Unit].bRoof = true; Units[Unit].Room = FBox(FVector(-D / 2, -W / 2, -1) * 100, FVector(D / 2, W / 2, 5) * 100); Units[Unit].RoomFrame = FTransform(FRotator(0, F.Yaw, 0), F.O);
		Box(F, { W + 0.7, D + 0.9, 0.12 }, { 0, 0, H + 0.4 }, RM, White, false, FRotator(8, 0, 0)); NewUnit();
	};
	if (B == TEXT("farmhouse"))
	{
		House(F, 14, 9, 3.4, L < 2 ? TEXT("weathered_planks") : TEXT("mossy_brick"), L ? FLinearColor(0.95, 0.9, 0.85) : FLinearColor(0.75, 0.75, 0.72), L ? TEXT("roof_slates_02") : TEXT("grey_roof_tiles"), White, L > 0, false, TEXT("home")); NewUnit();
		Heat.Add({ F.O, 900, true }); Light(F.At(4.2, -2, 1.2), FLinearColor(1, 0.55, 0.2), 14, 900, true); Light(F.At(0, 5.2, 2.4), FLinearColor(1, 0.72, 0.4), 16, 1100, false); Model(F, TEXT("vintage_oil_lamp"), 1.5, 4.72, 0, 0, false, 2.0);
	}
	else if (B == TEXT("well"))
	{
		for (int32 I = 0; I < 10; ++I) Box({ F.At(0, 0), F.Yaw + I * 36 }, { 0.75, 0.3, 0.9 }, { 0, 1.0, 0.45 }, TEXT("stone_wall_03")); Box(F, { 1.7, 1.7, 0.1 }, { 0, 0, 0.35 }, TEXT("M_Flat"), FLinearColor(0.01, 0.02, 0.025), false, FRotator::ZeroRotator, TEXT("Cylinder"));
		if (L > 0) { for (const int32 K : { -1, 1 }) Box(F, { 0.14, 0.14, 2.4 }, { K * 1.1, 0, 1.2 }, TEXT("rough_wood")); Box(F, { 2.8, 1.7, 0.1 }, { 0, 0, 2.45 }, Planks, White, false, FRotator(14, 0, 0)); }
		if (L > 1) Model(F, TEXT("Barrel_02"), 1.9, 0.6);
	}
	else if (B == TEXT("garden"))
	{
		for (int32 I = 0; I < 4; ++I)
		{
			Box(F, { 6.5, 0.9, L ? 0.28 : 0.12 }, { 0, -2.6 + I * 1.7, 0.08 }, TEXT("brown_mud_leaves_01"), FLinearColor(0.6, 0.5, 0.45), false);
			for (int32 K = 0; K < 7; ++K) if (L || R.FRand() < 0.4) Model(F, L ? TEXT("shrub_sorrel_01") : TEXT("fern_02"), -2.8 + K * 0.93, -2.6 + I * 1.7, R.FRandRange(0, 360), L ? 0.6 : 0.8, false, 0.12);
		}
		if (L > 1) for (const int32 K : { -1, 1 }) { Box(F, { 8, 0.07, 0.12 }, { 0, K * 4.0, 0.8 }, Planks, White, false); for (int32 I = 0; I < 5; ++I) Box(F, { 0.12, 0.12, 1.1 }, { -4.0 + I * 2, K * 4.0, 0.55 }, TEXT("rough_wood"), White, false); }
		if (L > 2) for (int32 I = 0; I < 3; ++I) Box(F, { 1.9, 1.2, 0.5 }, { -2.3 + I * 2.3, 3.0, 0.25 }, Planks);
	}
	else if (B == TEXT("watchtower"))
	{
		if (!L) { Box(F, { 3, 3, 0.25 }, { 0, 0, 0.08 }, TEXT("dry_ground_01"), White, false); return; }
		Posts(2.6, 2.6, 5.2); Box(F, { 3.2, 3.2, 0.18 }, { 0, 0, 4.2 }, Planks, White, false); for (const int32 K : { -1, 1 }) { Box(F, { 3.2, 0.08, 0.7 }, { 0, K * 1.6, 4.8 }, Planks, White, false); Box(F, { 0.08, 3.2, 0.7 }, { K * 1.6, 0, 4.8 }, Planks, White, false); }
		for (const int32 K : { -1, 1 }) Box(F, { 3.7, 0.12, 0.12 }, { 0, 1.3 * K, 2.1 }, TEXT("rough_wood"), White, false, FRotator(0, 0, 45 * K)); Model(F, TEXT("wooden_ladder"), 0, 1.7, 0, 4.2, false);
		if (L > 1) { Posts(2.6, 2.6, 6.6); Box(F, { 3.9, 3.9, 0.12 }, { 0, 0, 6.7 }, Iron, White, false, FRotator(7, 0, 0)); }
		if (L > 2) { Light(F.At(0, 0, 7.4), FLinearColor(1, 0.85, 0.6), 60, 3000, false); Model(F, TEXT("security_light"), 0, 1.7, 0, 0.6, false, 6.2); }
	}
	else if (B == TEXT("woodshed"))
	{
		if (L) Shed(L > 1 ? 6.5 : 4.5, 3, 2.3, Planks, L > 1 ? Iron : TEXT("old_planks_02"), true);
		for (int32 Row = 0; Row < 2 + L; ++Row) for (int32 I = 0; I < 6; ++I) Box(F, { 0.24, 0.24, 1.0 }, { -1.3 + I * 0.27 + (Row % 2) * 0.13, -0.7, 0.13 + Row * 0.21 }, TEXT("bark_brown_02"), White, Row == 0, FRotator(90, 0, 0), TEXT("Cylinder"));
		Model(F, TEXT("tree_stump_02"), 1.7, 1.9, 40, 0.8); Model(F, TEXT("wooden_axe_03"), 1.7, 1.9, 20, 0.8, false, 0.4);
	}
	else if (B == TEXT("smokehouse"))
	{
		if (!L) { Box(F, { 3.2, 0.14, 1.1 }, { 0, -1.3, 0.55 }, Planks); Box(F, { 3.0, 2.2, 0.12 }, { 0.2, 0.2, 0.5 }, Iron, White, false, FRotator(16, 12, 5)); return; }
		Shed(L > 1 ? 4.6 : 3.4, 3, 2.4, L > 1 ? TEXT("red_brick") : Planks, Iron, false); Box(F, { 0.5, 0.5, 1.4 }, { 0.8, -0.6, 3.2 }, TEXT("red_brick"), White, false); Light(F.At(0, 0, 0.8), FLinearColor(1, 0.4, 0.12), 6, 500, true);
	}
	else if (B == TEXT("workshop")) { if (L) Shed(L > 1 ? 7 : 5.5, 4, 2.8, L > 1 ? TEXT("rusty_metal_sheet") : Planks, Iron, true); Model(F, TEXT("WoodenTable_01"), -0.8, -1.2, 0, 1.9); Model(F, TEXT("metal_toolbox"), -0.8, -1.2, 25, 0.5, false, 0.85); Model(F, TEXT("metal_tool_chest"), 1.5, -1.3); if (L > 1) Model(F, TEXT("portable_generator"), 2.6, 0.9, 90); }
	else if (B == TEXT("infirmary")) { if (L) { House(F, L > 1 ? 9 : 7, 6, 3, Planks, FLinearColor(1.3, 1.3, 1.25), Iron, White, true, false, TEXT("beds")); } else { Posts(3, 2.6, 2.2); Box(F, { 3.6, 3.2, 0.06 }, { 0, 0, 2.3 }, TEXT("damaged_plaster"), FLinearColor(0.5, 0.52, 0.45), false, FRotator(6, 0, 0)); Model(F, TEXT("old_bed_frame"), 0, 0, 0, 2.0); } NewUnit(); Model(F, TEXT("medical_box"), 1.2, L ? 2.2 : 0.8, 0, 0.4, false); }
	else if (B == TEXT("bunkhouse")) { if (L) House(F, L > 1 ? 11 : 8, 6, 3, TEXT("weathered_brown_planks"), White, L > 1 ? TEXT("grey_roof_tiles") : Iron, White, false, false, TEXT("beds")); else { Box(F, { 7, 5, 0.14 }, { 0, 0, 0.05 }, Planks, FLinearColor(0.6, 0.6, 0.6), false); Model(F, TEXT("old_bed_frame"), -2, -1, 0, 2.0); } }
	if (bWorks) { NewUnit(); Posts(5, 4, 2.6); for (const double H : { 1.2, 2.4 }) { Box(F, { 5, 0.25, 0.06 }, { 0, 2, H }, TEXT("old_planks_02"), White, false); Box(F, { 5, 0.25, 0.06 }, { 0, -2, H }, TEXT("old_planks_02"), White, false); } Model(F, TEXT("wooden_crate_01"), 3.1, 2.3, 15, 0.8); }
}
void ADSArea::Plot(const FJson& P) { Avoid.Emplace(FBox2D(Vec2(P, TEXT("pos")) - FVector2D(7, 7), Vec2(P, TEXT("pos")) + FVector2D(7, 7)), 0); RefreshPlot(Str(P, TEXT("building"))); }
void ADSArea::RefreshPlot(const FString& B)
{
	for (const FJson& P : Objs(Def, TEXT("plots"))) if (Str(P, TEXT("building")) == B)
	{
		const FString Old = Group; Group = TEXT("plot_") + B; if (B == TEXT("farmhouse") || Groups.Contains(Group)) Clear(Group);
		const FDSBuilding St = S->Buildings.FindRef(B); Building(B, St.Level, St.Target > St.Level, { ToWorld(Vec2(P, TEXT("pos"))), ToYaw(Num(P, TEXT("rot"))) });
		if (B != TEXT("farmhouse")) for (const FJson& Q : Objs(Def, TEXT("plots"))) if (Str(Q, TEXT("building")) == TEXT("farmhouse") && !Heat.ContainsByPredicate([](const FDSHeat& H) { return H.bHearth; })) Heat.Add({ ToWorld(Vec2(Q, TEXT("pos"))), 900, true });
		Group = Old; Unit = -1;
	}
}

// ---------------------------------------------------------------- the homestead wall
void ADSArea::RefreshWall(bool bForce)
{
	if (!Has(Def, TEXT("palisade"))) return;
	const int32 L = S->Level(TEXT("palisade")); FString Key = FString::FromInt(L); for (double D : S->WallDamage) Key += FString::Printf(TEXT("/%d"), D >= 1 ? 9 : int32(D * 4));
	if (Key == WallKey && !bForce) return;
	WallKey = Key; Group = TEXT("wall"); Clear(Group); Doors.Reset(); const FDSWallLine& W = S->Wall;
	for (const FJson& Q : Objs(Def, TEXT("plots"))) if (Str(Q, TEXT("building")) == TEXT("farmhouse")) Heat.Add({ ToWorld(Vec2(Q, TEXT("pos"))), 900, true });
	bGateBlocked = false;
	if (L > 0) for (int32 I = 0; I < W.Sections.Num(); ++I)
	{
		const double A = W.Sections[I].X, B = W.Sections[I].Y, Dmg = S->WallDamage.IsValidIndex(I) ? S->WallDamage[I] : 0; const bool bDown = Dmg >= 1; NewUnit();
		const double Step = 0.42; const int32 N = FMath::Max(1, FMath::RoundToInt32((B - A) / Step)); FRandomStream Q(I * 91 + 7);
		FVector2D P0, D0; W.At(A, P0, D0);
		for (int32 K = 0; K < N; ++K)
		{
			FVector2D P, D; W.At(A + (K + 0.5) * (B - A) / N, P, D); const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); const bool bMid = bDown && K > N * 0.2 && K < N * 0.8;
			const double H = bMid ? Q.FRandRange(0.2, 0.7) : Q.FRandRange(3.3, 3.9) * (Q.FRand() < Dmg * 0.55 ? Q.FRandRange(0.4, 0.75) : 1);
			UStaticMeshComponent* C = Box({ ToWorld(P), -Yaw }, { 0.4, 0.34, H }, { 0, 0, H / 2 }, L > 2 && K % 4 == 0 ? TEXT("rusty_metal_sheet") : TEXT("bark_brown_02"), FLinearColor(1, 1, 1) * Q.FRandRange(0.75, 1.15), false, FRotator(Q.FRandRange(-2, 2) - Dmg * Q.FRandRange(0, 9), Q.FRandRange(0, 90), Q.FRandRange(-1.5, 1.5)), TEXT("Cylinder"));
			if (!bMid) { C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); C->SetCollisionResponseToAllChannels(ECR_Block); Solid(ToWorld(P), FVector2D(28, 30), -Yaw); }
			if (L > 1 && K % 6 == 3 && !bMid) { const FVector2D In = -W.Outward(I) * 0.9; Box({ ToWorld(P + In), -Yaw }, { 0.16, 2.6, 0.16 }, { 0, 0, 1.2 }, TEXT("rough_wood"), White, false, FRotator(W.Outward(I).Dot(FVector2D(-D.Y, D.X)) > 0 ? -55 : 55, 0, 0)); }
		}
		if (!bDown) for (double S0 = A; S0 < B - 0.1; S0 += 3) { FVector2D P, D; const double E = FMath::Min(B, S0 + 3); W.At((S0 + E) / 2, P, D); for (const double H : { 1.1, 2.7 }) Box({ ToWorld(P), -FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) }, { E - S0 + 0.1, 0.52, 0.18 }, { 0, 0, H }, TEXT("rough_wood"), White, false); }
	}
	if (L > 0)
	{
		FVector2D P, D; W.At(W.GateAt, P, D); GatePos = ToWorld(P); GateYaw = -FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); NewUnit(); const FFrame F{ GatePos, GateYaw }; const double Hw = W.GateWidth / 2;
		for (const int32 K : { -1, 1 }) { Box(F, { 0.5, 0.5, 4.6 }, { K * Hw, 0, 2.3 }, TEXT("rough_wood")); }
		Box(F, { W.GateWidth + 0.8, 0.35, 0.35 }, { 0, 0, 4.5 }, TEXT("rough_wood"), White, false); NewUnit();
		for (const int32 K : { -1, 1 }) { UStaticMeshComponent* C = Box(F, { Hw - 0.3, 0.16, 3.1 }, { K * Hw / 2, 0, 1.65 }, L > 2 ? TEXT("rusty_metal_sheet") : TEXT("weathered_planks"), White, false); Doors.Add(C); }
	}
	Group.Empty(); Unit = -1; SetGate(bGateShut, true); UpdateRepairs();
}
void ADSArea::SetGate(bool bClosed, bool bInstant)
{
	bGateShut = bClosed; if (!Doors.Num()) return;
	if (bInstant) GateOpen = bClosed ? 0 : 1;
	if (bClosed != bGateBlocked) { bGateBlocked = bClosed; const FString Old = Group; if (bClosed) { Group = TEXT("wall"); Solid(GatePos, FVector2D(25, S->Wall.GateWidth * 50), GateYaw); Group = Old; } else { Grid.Block(GatePos, FVector2D(25, S->Wall.GateWidth * 50), GateYaw, false); Blocks.RemoveAll([&](const auto& B) { return B.template Get<0>() == TEXT("wall") && B.template Get<1>() == GatePos; }); } }
	for (UStaticMeshComponent* C : Doors) { C->SetCollisionEnabled(bClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision); C->SetCollisionResponseToAllChannels(ECR_Block); }
	for (FDSSpot& P : Spots) if (P.Type == TEXT("gate")) P.Label = bClosed ? TEXT("Open the gate") : TEXT("Close the gate");
}
void ADSArea::UpdateRepairs()
{
	Spots.RemoveAll([](const FDSSpot& P) { return P.Type == TEXT("wall_repair") || P.Type == TEXT("gate"); });
	if (!Has(Def, TEXT("palisade")) || !S->Level(TEXT("palisade"))) return;
	const FDSWallLine& W = S->Wall;
	for (int32 I = 0; I < W.Sections.Num(); ++I) if (const int32 N = S->WallWood(I); N > 0)
	{ FDSSpot P; P.Type = TEXT("wall_repair"); P.Section = I; P.Label = FString::Printf(TEXT("Repair the wall (%d wood)"), N); P.Pos = ToWorld(W.SectionPoint(I) - W.Outward(I) * 1.1); P.Radius = 420; Spots.Add(P); }
	FVector2D G, D; W.At(W.GateAt, G, D); const FVector2D In = (W.Center - G).GetSafeNormal(); FDSSpot P; P.Type = TEXT("gate"); P.Label = bGateShut ? TEXT("Open the gate") : TEXT("Close the gate"); P.Pos = ToWorld(G + In * 1.6 + D * (W.GateWidth / 2 - 0.6)); P.Radius = 260; Spots.Add(P);
}

// ---------------------------------------------------------------- things in the data
void ADSArea::Road(const FJson& P)
{
	const FVector2D A = Vec2(P, TEXT("from")), B = Vec2(P, TEXT("to")), D = (B - A).GetSafeNormal(); const double W = Num(P, TEXT("width"), 5), L = FVector2D::Distance(A, B); const bool bDirt = Str(P, TEXT("style")) == TEXT("dirt");
	const FFrame F{ ToWorld((A + B) / 2), -FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) }; Roads.Emplace(A, B); RoadHalf.Add(W / 2); const double H = 0.012 + 0.006 * Roads.Num();
	if (const double Sh = Num(P, TEXT("shoulder")); Sh > 0) Box(F, { L, W + Sh * 2, 0.02 }, { 0, 0, H - 0.012 }, TEXT("brown_mud_leaves_01"), FLinearColor(0.8f, 0.85f, 0.95f), false);
	Box(F, { L, W, 0.02 }, { 0, 0, H }, bDirt ? TEXT("dry_ground_01") : TEXT("asphalt_02"), FLinearColor(0.62f, 0.64f, 0.68f), false);
	if (!bDirt && W >= 6) for (double X = -L / 2 + 2; X < L / 2; X += 5) if (R.FRand() < 0.75) Box(F, { 1.8, 0.13, 0.02 }, { X, 0, H + 0.004 }, TEXT("damaged_plaster"), FLinearColor(1.2, 1.0, 0.45), false);
}
void ADSArea::Prop(const FJson& P)
{
	const FString T = Str(P, TEXT("type")), M = Str(P, TEXT("model")); const FFrame F{ ToWorld(Vec2(P, TEXT("pos"))), ToYaw(Num(P, TEXT("rot"))) }; const FVector2D Z = Vec2(P, TEXT("size"), FVector2D(10, 8)); const FVector2D At = Vec2(P, TEXT("pos"));
	NewUnit(); auto Keepout = [&](double Rad) { Avoid.Emplace(FBox2D(At - FVector2D(Rad, Rad), At + FVector2D(Rad, Rad)), 0); };
	if (T == TEXT("road")) Road(P);
	else if (T == TEXT("lot")) Box(F, { Z.X, Z.Y, 0.02 }, { 0, 0, 0.03 }, Str(P, TEXT("surface")) == TEXT("concrete") ? TEXT("concrete_floor_worn_001") : TEXT("gravel_road"), FLinearColor(0.62f, 0.68f, 0.76f), false);
	else if (T == TEXT("plaza")) Box(F, { Z.X, Z.Y, 0.03 }, { 0, 0, 0.03 }, TEXT("cobblestone_floor_08"), White, false);
	else if (T == TEXT("house") || T == TEXT("shop"))
	{
		Keepout(Z.GetMax() / 2 + 1.5); const FString Label = Str(P, TEXT("label")); const bool bBrick = T == TEXT("shop") || !Label.IsEmpty();
		House(F, Z.X, Z.Y, Num(P, TEXT("height"), 4), bBrick ? TEXT("red_brick") : TEXT("weathered_planks"), Hex(Str(P, TEXT("wall")), White), bBrick ? TEXT("rusty_corrugated_iron") : TEXT("grey_roof_tiles"), White, Flag(P, TEXT("boarded")), Flag(P, TEXT("ruined")), Label.Contains(TEXT("REPAIR")) ? TEXT("garage") : FString());
		if (!Label.IsEmpty()) { NewUnit(); Box(F, { FMath::Min(Z.X - 1, Label.Len() * 0.42), 0.12, 0.8 }, { 0, Z.Y / 2 + 0.35, 3.1 }, TEXT("weathered_planks"), FLinearColor(0.35, 0.12, 0.08), false); }
	}
	else if (T == TEXT("gas_station"))
	{
		Keepout(9); House(F, 10, 8.4, 3.4, TEXT("damaged_plaster"), FLinearColor(0.9, 0.9, 0.85), TEXT("rusty_corrugated_iron"), White, true, false, TEXT("work")); NewUnit();
		for (const int32 K : { -1, 1 }) Box(F, { 0.35, 0.35, 4.4 }, { K * 3.5, 7.5, 2.2 }, TEXT("rusty_metal_02")); NewUnit(true); Units[Unit].Room = FBox(FVector(-1050, -500, -100), FVector(-450, 500, 500)); Units[Unit].RoomFrame = FTransform(FRotator(0, F.Yaw, 0), F.O);
		Box(F, { 10, 6, 0.45 }, { 0, 7.5, 4.6 }, TEXT("rusty_metal_sheet"), FLinearColor(1, 0.85, 0.8), false); NewUnit(); for (const int32 K : { -1, 1 }) { Box(F, { 0.8, 0.55, 1.6 }, { K * 1.8, 7.5, 0.9 }, TEXT("green_metal_rust"), FLinearColor(1.1, 0.6, 0.5)); Box(F, { 2.0, 1.2, 0.18 }, { K * 1.8, 7.5, 0.09 }, TEXT("concrete_floor_worn_001"), White, false); }
	}
	else if (T == TEXT("barn"))
	{
		Keepout(Z.GetMax() / 2 + 1); const double H = 4.2; const FVector2D Bn(DSData::Vec2(P, TEXT("size"), FVector2D(10, 14)).X * 1.36, DSData::Vec2(P, TEXT("size"), FVector2D(10, 14)).Y);       // wide enough to meet both ends of the wall
		Box(F, { Bn.X, Bn.Y, H }, { 0, 0, H / 2 }, TEXT("weathered_brown_planks"), FLinearColor(1.1, 0.75, 0.65)); Box(F, { 3.2, 0.16, 3.2 }, { 0, Bn.Y / 2 + 0.05, 1.6 }, TEXT("old_planks_02"), White, false);
		for (const int32 K : { -1, 1 }) Box(F, { Bn.X * 0.62, Bn.Y + 1, 0.16 }, { K * Bn.X * 0.27, 0, H + Bn.X * 0.16 }, TEXT("rusty_corrugated_iron"), White, false, FRotator(0, 0, K * 31)); for (int32 I = 0; I < 6; ++I) for (const int32 K : { -1, 1 }) Box(F, { Bn.X * (1 - (I + 0.5) / 6), 0.14, Bn.X * 0.05 }, { 0, K * (Bn.Y / 2 - 0.08), H + Bn.X * 0.05 * (I + 0.4) }, TEXT("weathered_brown_planks"), FLinearColor(1.1, 0.75, 0.65), false);
	}
	else if (T == TEXT("fence") || T == TEXT("wall"))
	{
		const FVector2D A = Vec2(P, TEXT("from")), B = Vec2(P, TEXT("to")), D = (B - A).GetSafeNormal(); const double L = FVector2D::Distance(A, B); const FFrame Q{ ToWorld((A + B) / 2), -FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) };
		if (T == TEXT("wall")) Box(Q, { L, 0.4, 2.2 }, { 0, 0, 1.1 }, TEXT("red_brick"));
		else { for (double X = -L / 2; X <= L / 2; X += 2.5) Box(Q, { 0.13, 0.13, 1.2 }, { X, 0, 0.6 }, TEXT("rough_wood"), White, false, FRotator(R.FRandRange(-5, 5), 0, R.FRandRange(-5, 5))); for (const double H : { 0.45, 0.95 }) for (double X = -L / 2; X < L / 2 - 1; X += 2.5) if (R.FRand() < 0.88) Box(Q, { 2.5, 0.05, 0.13 }, { X + 1.25, 0, H }, TEXT("weathered_planks"), White, false, FRotator(0, 0, R.FRandRange(-2, 2)));
			UStaticMeshComponent* C = Box(Q, { L, 0.15, 1.1 }, { 0, 0, 0.55 }, TEXT("M_Flat")); C->SetVisibility(false); }
	}
	else if (T == TEXT("car") || T == TEXT("bus"))
	{
		if (T == TEXT("bus")) { const FLinearColor Y(1.5, 1.0, 0.25); Box(F, { 2.5, 9.5, 2.3 }, { 0, 0, 1.75 }, TEXT("rusty_metal_sheet"), Y); Box(F, { 2.56, 8.6, 0.75 }, { 0, 0, 2.2 }, TEXT("M_Flat"), FLinearColor(0.012, 0.016, 0.02), false); for (int32 I = 0; I < 8; ++I) Box(F, { 2.6, 0.12, 0.8 }, { 0, -4.2 + I * 1.2, 2.2 }, TEXT("rusty_metal_sheet"), Y, false); Box(F, { 2.3, 1.2, 1.1 }, { 0, 5.2, 1.1 }, TEXT("rusty_metal_sheet"), Y); for (const int32 I : { -1, 1 }) for (const double K : { -3.0, 3.6 }) Box(F, { 0.95, 0.95, 0.3 }, { I * 1.2, K, 0.48 }, TEXT("M_Flat"), FLinearColor(0.015, 0.015, 0.015), false, FRotator(0, 0, 90), TEXT("Cylinder")); }
		else Model(F, TEXT("covered_car"), 0, 0, 0, M.Contains(TEXT("truck")) ? 5.2 : 4.5);
	}
	else if (T == TEXT("lamp")) { const bool bHome = Str(Def, TEXT("kind")) == TEXT("homestead"); if (bHome) { Box(F, { 0.16, 0.16, 2.8 }, { 0, 0, 1.4 }, TEXT("rough_wood")); Model(F, TEXT("wooden_lantern_01"), 0.3, 0, 0, 0.45, false, 2.2); } else Model(F, TEXT("street_lamp_01"), 0, 0, 0, 5.5); Light(F.At(0.3, 0, bHome ? 2.3 : 4.8), FLinearColor(1, 0.7, 0.38), bHome ? 18 : 35, bHome ? 1100 : 1700, false); }
	else if (T == TEXT("fire_barrel")) { Box(F, { 0.58, 0.58, 0.88 }, { 0, 0, 0.44 }, TEXT("rusty_metal_02"), FLinearColor(0.5f, 0.36f, 0.28f), true, FRotator::ZeroRotator, TEXT("Cylinder")); Light(F.At(0, 0, 1.3), FLinearColor(1, 0.45, 0.12), 22, 1100, true); Box(F, { 0.5, 0.5, 0.1 }, { 0, 0, 0.88 }, TEXT("M_Glow"), FLinearColor(3, 0.8, 0.12), false, FRotator::ZeroRotator, TEXT("Cylinder")); Heat.Add({ F.O, 450, false }); }
	else if (T == TEXT("sign") || T == TEXT("street_sign") || M == TEXT("town_sign")) { const bool bBig = T != TEXT("street_sign"); Box(F, { 0.12, 0.12, 2.4 }, { bBig ? -0.8 : 0, 0, 1.2 }, TEXT("rough_wood")); if (bBig) Box(F, { 0.12, 0.12, 2.4 }, { 0.8, 0, 1.2 }, TEXT("rough_wood")); Box(F, { bBig ? 2.3 : 0.75, 0.07, bBig ? 1.0 : 0.75 }, { 0, 0.08, 1.9 }, bBig ? TEXT("weathered_planks") : TEXT("rusty_metal_sheet"), bBig ? White : FLinearColor(1.6, 0.35, 0.3), false); }
	else if (T == TEXT("graves")) for (int32 I = 0; I < int32(Num(P, TEXT("count"), 4)); ++I) { Box(F, { 0.7, 0.16, 0.9 }, { I * 1.7, 0, 0.45 }, TEXT("stone_wall_03"), White, true, FRotator(R.FRandRange(-8, 8), 0, R.FRandRange(-6, 6))); Box(F, { 0.9, 1.9, 0.18 }, { I * 1.7, 1.2, 0.04 }, TEXT("brown_mud_leaves_01"), White, false); }
	else if (T == TEXT("hay")) Box(F, { 1.6, 1.6, 1.3 }, { 0, 0, 0.8 }, TEXT("dry_ground_01"), FLinearColor(1.5, 1.2, 0.5), true, FRotator(0, 0, 90), TEXT("Cylinder"));
	else if (T == TEXT("scarecrow")) { Box(F, { 0.1, 0.1, 2.1 }, { 0, 0, 1.05 }, TEXT("rough_wood")); Box(F, { 1.5, 0.09, 0.09 }, { 0, 0, 1.45 }, TEXT("rough_wood"), White, false); Box(F, { 0.5, 0.3, 0.75 }, { 0, 0, 1.2 }, TEXT("brown_mud_leaves_01"), White, false); Box(F, { 0.32, 0.32, 0.32 }, { 0, 0, 1.85 }, TEXT("dry_ground_01"), FLinearColor(1.4, 1.1, 0.6), false, FRotator::ZeroRotator, TEXT("Sphere")); }
	else if (T == TEXT("crops")) { Box(F, { Z.X, Z.Y, 0.02 }, { 0, 0, 0.02 }, TEXT("brown_mud_leaves_01"), White, false); for (double X = -Z.X / 2 + 0.6; X < Z.X / 2; X += 1.3) for (double Y = -Z.Y / 2 + 0.4; Y < Z.Y / 2; Y += 0.8) if (R.FRand() < 0.7) Plant(TEXT("Props/shrub_sorrel_01"), F.At(X + R.FRandRange(-0.15, 0.15), Y), R.FRandRange(0, 360), R.FRandRange(0.7, 1.2)); Avoid.Emplace(FBox2D(At - Z / 2, At + Z / 2), 0); }
	else if (T == TEXT("barricade")) { for (int32 I = 0; I < 3; ++I) Model(F, I % 2 ? TEXT("concrete_road_barrier_02") : TEXT("concrete_road_barrier"), (I - 1) * 2.6, R.FRandRange(-0.4, 0.4), R.FRandRange(-8, 8), 2.2); }
	else if (T == TEXT("bodies")) for (int32 I = 0; I < int32(Num(P, TEXT("count"), 4)); ++I) Model(F, TEXT("trashbag"), R.FRandRange(-2.5, 2.5), R.FRandRange(-2.5, 2.5), R.FRandRange(0, 360), 0.9, false);
	else if (T == TEXT("farm"))
	{
		if (M == TEXT("Silo")) { Box(F, { 3.6, 3.6, 7 }, { 0, 0, 3.5 }, TEXT("rusty_corrugated_iron"), White, true, FRotator::ZeroRotator, TEXT("Cylinder")); Box(F, { 3.6, 3.6, 2.4 }, { 0, 0, 7 }, TEXT("rusty_metal_sheet"), White, false, FRotator::ZeroRotator, TEXT("Sphere")); }
		else if (M == TEXT("WaterTower") || M == TEXT("Windmill")) { for (const int32 I : { -1, 1 }) for (const int32 K : { -1, 1 }) Box(F, { 0.18, 0.18, 6 }, { I * 0.9, K * 0.9, 3 }, TEXT("rough_wood"), White, true, FRotator(-K * 3, 0, I * 3)); if (M == TEXT("WaterTower")) Box(F, { 2.8, 2.8, 2.2 }, { 0, 0, 7 }, TEXT("weathered_brown_planks"), White, false, FRotator::ZeroRotator, TEXT("Cylinder")); else for (int32 I = 0; I < 8; ++I) Box(F, { 0.45, 0.05, 1.5 }, { FMath::Sin(I * PI / 4) * 0.9, 1.1, 6.4 + FMath::Cos(I * PI / 4) * 0.9 }, TEXT("rusty_metal_sheet"), White, false, FRotator(0, 0, I * 45)); }
		else if (M == TEXT("ChickenCoop")) { Box(F, { 2.0, 1.6, 1.3 }, { 0, 0, 1.0 }, TEXT("weathered_planks")); Box(F, { 2.5, 2.1, 0.1 }, { 0, 0, 1.75 }, TEXT("rusty_corrugated_iron"), White, false, FRotator(10, 0, 0)); }
		else for (int32 I = 0; I < 8; ++I) Box({ F.O, F.Yaw + I * 45 }, { 0.65, 0.26, 0.7 }, { 0, 0.7, 0.35 }, TEXT("stone_wall_03"));
	}
	else if (T == TEXT("zkit") || T == TEXT("decor"))
	{
		if (M.StartsWith(TEXT("container"))) { Box(F, { 5.7, 2.5, 2.6 }, { 0, 0, 1.3 }, TEXT("rusty_corrugated_iron"), M.Contains(TEXT("red")) ? FLinearColor(1.4, 0.5, 0.4) : FLinearColor(0.5, 1.0, 0.6)); }
		else if (M.Contains(TEXT("barrier"))) Model(F, TEXT("concrete_road_barrier"), 0, 0, 0, 1.6); else if (M == TEXT("wheels_stack")) Model(F, TEXT("rusted_wheel_rim_01"), 0, 0); else if (M == TEXT("couch")) Model(F, TEXT("sofa_02"), 0, 0, 0, 2);
		else { static const TMap<FString, FString> Same = { {TEXT("barrel_03"), TEXT("Barrel_02")}, {TEXT("wooden_crate_02"), TEXT("wooden_crate_01")}, {TEXT("tree_stump_01"), TEXT("tree_stump_02")}, {TEXT("old_tyre"), TEXT("rusted_wheel_rim_01")}, {TEXT("wooden_bucket_01"), TEXT("wicker_basket_01")}, {TEXT("compost_bags"), TEXT("trashbag")}, {TEXT("metal_jerrycan"), TEXT("metal_jerrycan_green")}, {TEXT("watering_can_metal_01"), TEXT("seeding_tray_01")} };
			const FString* N = Same.Find(FPaths::GetBaseFilename(Str(P, TEXT("scene")))); Model(F, N ? *N : TEXT("wooden_crate_01"), 0, 0); }
	}
	else Model(F, TEXT("wooden_crate_01"), 0, 0, 0, 0.9);
	Unit = -1;
}
void ADSArea::Spot(const FJson& P)
{
	FDSSpot I; I.Type = Str(P, TEXT("type")); I.Id = Str(P, TEXT("id"), I.Type); I.Data = P; I.Pos = ToWorld(Vec2(P, TEXT("pos"))); I.Label = Str(P, TEXT("label")); const FString K = Str(P, TEXT("kind")); FDSArea& A = S->Area(Id);
	const FFrame F{ I.Pos, 0 }; NewUnit(); Group = TEXT("spot_") + I.Id;
	if (I.Type == TEXT("container"))
	{
		static const TMap<FString, TPair<FString, double>> Looks = { {TEXT("crate"), {TEXT("wooden_crate_01"), 0.9}}, {TEXT("cabinet"), {TEXT("painted_wooden_cabinet"), 0}}, {TEXT("locker"), {TEXT("worn_metal_rack"), 1.9}}, {TEXT("safe"), {TEXT("metal_tool_chest"), 0}}, {TEXT("shelf"), {TEXT("painted_wooden_shelves"), 1.8}}, {TEXT("bag"), {TEXT("vintage_suitcase"), 0}}, {TEXT("desk"), {TEXT("drawer_cabinet"), 0}} };
		I.Label = K == TEXT("car") ? TEXT("Search the car") : FString::Printf(TEXT("Search the %s"), *K);
		if (K == TEXT("woodpile")) for (int32 Row = 0; Row < 3; ++Row) for (int32 N = 0; N < 5; ++N) Box(F, { 0.24, 0.24, 1.1 }, { -0.55 + N * 0.27 + (Row % 2) * 0.13, 0, 0.13 + Row * 0.21 }, TEXT("bark_brown_02"), White, Row == 0, FRotator(90, 0, 0), TEXT("Cylinder"));
		else if (K == TEXT("fridge")) Box(F, { 0.8, 0.75, 1.8 }, { 0, 0, 0.9 }, TEXT("damaged_plaster"), FLinearColor(1.3, 1.3, 1.25)); else if (K == TEXT("car")) I.Radius = 380;
		else { const auto* L = Looks.Find(K); Model(F, L ? L->Key : TEXT("cardboard_box_01"), 0, 0, 0, L ? L->Value : 0); }
		if (S->Looted(Id, I.Id, int32(Num(P, TEXT("respawn_days"), 3)))) { if (const FDSStore* L = A.Left.Find(I.Id)) { I.Items = *L; I.bHasItems = true; } else I.bUsed = true; }
	}
	else if (I.Type == TEXT("plan_table")) { Model(F, TEXT("painted_wooden_table"), 0, 0, 0, 1.5); Box(F, { 0.8, 0.5, 0.01 }, { 0, 0, 0.82 }, TEXT("damaged_plaster"), FLinearColor(1.4, 1.2, 0.9), false); }
	else if (I.Type == TEXT("stash")) { Model(F, TEXT("treasure_chest"), 0, 0, 0, 1.2); }
	else if (I.Type == TEXT("note")) { I.Label = TEXT("Read the note"); Box(F, { 0.3, 0.22, 0.01 }, { 0, 0, 0.05 }, TEXT("damaged_plaster"), FLinearColor(1.6, 1.4, 1.1), false); I.Radius = 160; }
	else if (I.Type == TEXT("travel")) { I.Radius = 300; Box(F, { 0.12, 0.12, 2.1 }, { 1.2, 0, 1.05 }, TEXT("rough_wood"), White, false); Box(F, { 1.2, 0.07, 0.34 }, { 1.4, 0, 1.75 }, TEXT("weathered_planks"), White, false, FRotator(0, 8, 0)); }
	else if (I.Type == TEXT("nest"))
	{
		if (A.Nests.Contains(I.Id)) { Group.Empty(); Unit = -1; return; }
		I.Label = TEXT("Hold to burn the nest"); I.Radius = 360; FRandomStream Q(9); for (int32 N = 0; N < 12; ++N) Box(F, FVector(1.1, 1.0, 0.8) * Q.FRandRange(0.6, 1.4), { Q.FRandRange(-1.2, 1.2), Q.FRandRange(-1.2, 1.2), Q.FRandRange(0.1, 0.9) }, TEXT("brown_mud_leaves_01"), FLinearColor(0.8, 0.35, 0.3), false, FRotator(Q.FRandRange(-20, 20), Q.FRandRange(0, 360), 0), TEXT("Sphere"));
		Solid(I.Pos, FVector2D(110, 110), 0); Light(F.At(0, 0, 1.4), FLinearColor(0.7, 0.15, 0.1), 6, 700, true);
	}
	else if (I.Type == TEXT("rescue")) { if (S->Roster.Contains(Str(P, TEXT("survivor")))) { Group.Empty(); Unit = -1; return; } I.Label = TEXT("Talk to ") + FDSState::FullName(Str(P, TEXT("survivor"))); I.Radius = 280; }
	Group.Empty(); I.Unit = Unit; Unit = -1; Spots.Add(I);
}
void ADSArea::Marker(const FVector* P)
{
	if (!MarkParts.Num() && P)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this); C->SetupAttachment(RootComponent); C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))); C->SetMaterial(0, Tinted(TEXT("M_Glow"), FLinearColor(0.16f, 0.09f, 0.025f), 200)); C->SetWorldScale3D(FVector(0.7, 0.7, 5)); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); C->RegisterComponent();
		UPointLightComponent* L = NewObject<UPointLightComponent>(this); L->SetupAttachment(RootComponent); L->SetLightColor(FLinearColor(1, 0.72f, 0.36f)); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(14); L->SetAttenuationRadius(700); L->SetCastShadows(false); L->RegisterComponent(); MarkParts = { C, L };
	}
	for (int32 I = 0; I < MarkParts.Num(); ++I) { MarkParts[I]->SetVisibility(P != nullptr); if (P) MarkParts[I]->SetWorldLocation(FVector(P->X, P->Y, I ? 160 : 250)); }
}
int32 ADSArea::AddBag(const FVector& P, const FDSStore& Items, const FString& Bag)
{
	const bool bGear = Items.All.ContainsByPredicate([](const FDSStack& S) { return S.Weapon(); }) && Items.Num() > 2; FDSSpot I; I.Type = TEXT("container"); I.Id = Bag; I.Label = bGear ? TEXT("Search the pack") : TEXT("Search the bag"); I.Pos = FVector(P.X, P.Y, 0); I.Items = Items; I.bHasItems = true; I.Data = MakeShared<FJsonObject>(); I.Data->SetStringField(TEXT("kind"), TEXT("bag"));
	Group = TEXT("spot_") + Bag; Model({ I.Pos, R.FRandRange(0, 360) }, TEXT("trashbag"), 0, 0, 0, 0.55, false); Group.Empty(); return Spots.Add(I);
}
void ADSArea::RemoveSpot(int32 I) { if (Spots.IsValidIndex(I)) { Clear(TEXT("spot_") + Spots[I].Id); RefreshPlot(FString()); for (const FJson& Q : Objs(Def, TEXT("plots"))) if (Str(Q, TEXT("building")) == TEXT("farmhouse") && !Heat.ContainsByPredicate([](const FDSHeat& H) { return H.bHearth; })) Heat.Add({ ToWorld(Vec2(Q, TEXT("pos"))), 900, true }); Spots.RemoveAt(I); } }

// ---------------------------------------------------------------- plants
bool ADSArea::Clear2(FVector2D P, double E, bool bRoad) const
{
	for (const auto& A : Avoid) if (A.Key.ExpandBy(E).IsInside(P)) return false;
	for (int32 I = 0; I < Roads.Num(); ++I) if (bRoad || RoadHalf[I] > 0) if (FVector2D::Distance(FMath::ClosestPointOnSegment2D(P, Roads[I].Key, Roads[I].Value), P) < RoadHalf[I] + 1 + E) return false;
	for (const FDSSpot& Q : Spots) if (FVector2D::Distance(ToData(Q.Pos), P) < 2.2 + E) return false;
	return !Has(Def, TEXT("palisade")) || (!S->Wall.Inside(P) && S->Wall.Distance(P) > 3 + E);
}
void ADSArea::Plant(const FString& Folder, const FVector& P, double Yaw, double Scale)
{
	auto*& H = Cover.FindOrAdd(Folder);
	if (!H) { H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this); H->SetStaticMesh(MeshOf(Folder)); H->SetupAttachment(RootComponent); H->SetCollisionEnabled(ECollisionEnabled::NoCollision); H->SetCullDistances(3500, 4500); H->SetCastShadow(false); H->RegisterComponent(); }
	H->AddInstance(FTransform(FRotator(0, Yaw, 0), P, FVector(Scale)));
}
void ADSArea::Scatter(const FJson& P)
{
	const FString T = Str(P, TEXT("type")); const auto Rect = Nums(P, TEXT("rect")); const int32 N = T == TEXT("grass") ? int32(1500 * Num(P, TEXT("density"), 1)) : int32(Num(P, TEXT("count"), 10));
	for (int32 I = 0, Tries = 0; I < N && Tries < N * 6; ++Tries)
	{
		FVector2D Q; if (Rect.Num() == 4) Q = FVector2D(R.FRandRange(Rect[0], Rect[2]), R.FRandRange(Rect[1], Rect[3]));
		else { const double A = R.FRandRange(0, 2 * PI), D = FMath::Sqrt(R.FRand()) * (T == TEXT("grass") ? Half.GetMax() * 1.3 : Num(P, TEXT("max_r"), 60)); if (D < Num(P, TEXT("min_r"))) continue; Q = FVector2D(FMath::Cos(A), FMath::Sin(A)) * D; }
		const bool bTree = T == TEXT("tree") || T == TEXT("pine") || T == TEXT("orchard"); if (!Clear2(Q, bTree ? 1.2 : 0, true)) continue;
		++I; const FVector W = ToWorld(Q); const double Yaw = R.FRandRange(0, 360);
		if (bTree)
		{
			const TCHAR* Kinds[] = { TEXT("island_tree_02"), TEXT("tree_small_02"), TEXT("jacaranda_tree") }; const TCHAR* K = T == TEXT("pine") ? (I % 3 ? TEXT("fir_sapling") : TEXT("pine_sapling_small")) : T == TEXT("orchard") ? TEXT("tree_small_02") : Kinds[I % 7 == 0 ? 2 : I % 2];
			const FString Key = FString::Printf(TEXT("%d,%d"), FMath::RoundToInt32(Q.X * 10), FMath::RoundToInt32(Q.Y * 10)); const double Hm = (T == TEXT("pine") ? 7.5 : T == TEXT("orchard") ? 4.5 : 7) * R.FRandRange(0.8, 1.25), Spin = R.FRandRange(0.9, 1.1);
			if (S->Area(Id).Felled.Contains(Key)) continue;
			UStaticMesh* M = MeshOf(FString(TEXT("Trees/")) + K); if (!M) continue; const double Sc = Hm * 100 / M->GetBoundingBox().GetSize().Z; NewUnit(); FDSTree Tr; Tr.Mesh = Add(M, FTransform(FRotator(0, Yaw, 0), W, FVector(Sc * Spin, Sc * Spin, Sc)), nullptr, false);
			Tr.Mesh->bOverrideMinLOD = true; Tr.Mesh->SetForcedLodModel(FMath::Max(Q.GetAbsMax() > Half.GetMax() / 2 ? 3 : 2, 1)); Tr.Pos = W; Tr.Key = Key; Tr.Unit = Unit; Unit = -1; Trees.Add(Tr); if (Q.GetAbsMax() < Half.GetMax() / 2 + 3) { Group = TEXT("tree_") + Key; Solid(W, FVector2D(18, 18), 0); Group.Empty(); }
		}
		else if (T == TEXT("rock")) { NewUnit(); Model({ W, Yaw }, I % 2 ? TEXT("rock_07") : TEXT("rock_09"), 0, 0, 0, R.FRandRange(0.7, 2.0)); Unit = -1; }
		else if (T == TEXT("bush")) { static const TCHAR* Kinds[] = { TEXT("Props/bush_big"), TEXT("Props/fern_02"), TEXT("Props/bush_dry"), TEXT("Props/leafy"), TEXT("Props/weeds") }; Plant(Kinds[I % 5], W, Yaw, R.FRandRange(0.8, 1.5)); }
		else if (T == TEXT("debris")) { if (I % 3 == 0) Model({ W, Yaw }, I % 2 ? TEXT("trashbag") : TEXT("cardboard_box_01"), 0, 0, 0, 0.6, false); else Plant(TEXT("Props/dry_branches_medium_01"), W, Yaw, R.FRandRange(0.4, 0.9)); }
		else Plant(I % 4 == 0 ? TEXT("Props/tuft_mid") : I % 4 == 1 ? TEXT("Props/tuft_tall") : TEXT("Props/tuft_low"), W, Yaw, R.FRandRange(0.7, 1.5));
	}
}
void ADSArea::Fell(int32 I, const FVector& Away)
{
	if (!Trees.IsValidIndex(I) || Trees[I].Fall >= 0) return;
	FDSTree& T = Trees[I]; T.Fall = 0; T.Away = Away.GetSafeNormal2D(); S->Area(Id).Felled.Add(T.Key); const FString G = TEXT("tree_") + T.Key;
	for (int32 K = Blocks.Num() - 1; K >= 0; --K) if (Blocks[K].Get<0>() == G) { Grid.Block(Blocks[K].Get<1>(), Blocks[K].Get<2>(), Blocks[K].Get<3>(), false); Blocks.RemoveAt(K); }
}

void ADSArea::Build(const FJson& D, FDSState& State)
{
	Def = D; S = &State; Id = Str(D, TEXT("id")); Half = Vec2(D, TEXT("size"), FVector2D(100, 100)) / 2; R.Initialize(int32(Num(D, TEXT("seed"), 1))); Grid.Reset((Half.GetMax() + 6) * 100);
	const FString G = Str(D, TEXT("ground")); const FFrame O{ FVector::ZeroVector, 0 };
	auto* Gr = Box(O, { Half.X * 2 + 140, Half.Y * 2 + 140, 1 }, { 0, 0, -0.5 }, G == TEXT("farmland") ? TEXT("grass_path_2") : G == TEXT("roadside") || G == TEXT("hill") || G == TEXT("cemetery") || G == TEXT("grass") ? TEXT("forrest_ground_01") : TEXT("concrete_floor_worn_001"), G == TEXT("farmland") ? FLinearColor(0.50f, 0.49f, 0.41f) : G != TEXT("street") && G != TEXT("town") && G != TEXT("asphalt") && G != TEXT("concrete") ? FLinearColor(0.42f, 0.42f, 0.38f) : FLinearColor(0.72f, 0.72f, 0.70f), false);
	Cast<UMaterialInstanceDynamic>(Gr->GetMaterial(0))->SetScalarParameterValue(TEXT("Size"), 420);
	{ auto* Floor = NewObject<UBoxComponent>(this); Floor->SetupAttachment(RootComponent); Floor->SetBoxExtent(FVector(Half.Y * 100 + 7000, Half.X * 100 + 7000, 300)); Floor->SetRelativeLocation(FVector(0, 0, -300)); Floor->SetCollisionObjectType(ECC_WorldStatic); Floor->SetCollisionResponseToAllChannels(ECR_Block); Floor->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly); Floor->RegisterComponent(); }          // what the fallen lie on; nothing else touches it
	for (const int32 K : { -1, 1 }) { Grid.Block(ToWorld({ K * (Half.X + 2), 0 }), FVector2D(Half.Y * 100 + 600, 200), 0); Grid.Block(ToWorld({ 0, K * (Half.Y + 2) }), FVector2D(200, Half.X * 100 + 600), 0); }
	for (const FJson& P : Objs(D, TEXT("props"))) Prop(P);
	for (const FJson& P : Objs(D, TEXT("plots"))) Plot(P);
	for (const FJson& P : Objs(D, TEXT("interactables"))) Spot(P);
	RefreshWall(true);
	for (const FJson& P : Objs(D, TEXT("scatter"))) Scatter(P);
	Dress();
}
void ADSArea::Dress()          // wild growth in clumps: thick along edges, worn away where people walk
{
	const bool bTown = Str(Def, TEXT("ground")) != TEXT("farmland") && Str(Def, TEXT("ground")) != TEXT("roadside"); const double Rx = FMath::Min(Half.X, 62.0), Ry = FMath::Min(Half.Y, 62.0); const FVector2D Off(R.FRandRange(0, 90), R.FRandRange(0, 90));
	auto Free = [&](const FVector2D& Q, double E) { for (const auto& A : Avoid) if (A.Key.ExpandBy(E).IsInside(Q)) return false; for (int32 I = 0; I < Roads.Num(); ++I) if (FVector2D::Distance(FMath::ClosestPointOnSegment2D(Q, Roads[I].Key, Roads[I].Value), Q) < RoadHalf[I] + E) return false; for (const FDSSpot& X : Spots) if (FVector2D::Distance(ToData(X.Pos), Q) < 1.3) return false; return !Has(Def, TEXT("palisade")) || S->Wall.Distance(Q) > 0.7; };
	const int32 N = bTown ? 1500 : 20000; for (int32 I = 0; I < N; ++I)
	{
		const FVector2D Q(R.FRandRange(-Rx, Rx), R.FRandRange(-Ry, Ry)); const double Wild = FMath::PerlinNoise2D((Q + Off) * 0.13) + 0.5 * FMath::PerlinNoise2D((Q + Off) * 0.41); const bool bEdge = !Free(Q, 1.6); if (!Free(Q, 0.15) || Wild < (bEdge ? -0.35 : -0.08)) continue;
		const FVector W = ToWorld(Q); const double Yaw = R.FRandRange(0, 360), K = R.FRand(), Big = 0.45 + FMath::Clamp(Wild, 0.0, 0.6) * 0.9;
		const bool bThick = Wild > 0.3 || bEdge; if (K < 0.40) Plant(TEXT("Props/tuft_low"), W, Yaw, Big * R.FRandRange(0.8, 1.4)); else if (K < 0.62) Plant(TEXT("Props/tuft_mid"), W, Yaw, Big * R.FRandRange(0.8, 1.3)); else if (K < 0.84) Plant(bThick ? TEXT("Props/tuft_tall") : TEXT("Props/tuft_low"), W, Yaw, Big * R.FRandRange(0.8, 1.4)); else if (K < 0.90) Plant(bThick ? TEXT("Props/bush_dry") : TEXT("Props/tuft_low"), W, Yaw, R.FRandRange(0.6, 1.1)); else if (K < 0.92) Plant(TEXT("Props/fern_02"), W, Yaw, Big * R.FRandRange(0.4, 0.7)); else if (K < 0.94) Plant(bThick ? TEXT("Props/leafy") : TEXT("Props/weeds"), W, Yaw, R.FRandRange(0.5, 1.0));
		else if (K < 0.97) Plant(TEXT("Props/dry_branches_medium_01"), W, Yaw, R.FRandRange(0.25, 0.55)); else Plant(TEXT("Props/rock_07"), W - FVector(0, 0, 4), Yaw, R.FRandRange(0.3, 1.0));
	}
}

// ---------------------------------------------------------------- every frame
void ADSArea::Tick2(float Dt, const FVector& Eye, const FVector& Who, float Day)
{
	const FVector Chest = Who + FVector(0, 0, 100); 
	for (FDSUnit& U : Units)
	{
		if (!U.Parts.Num()) continue;
		float Want = 1; const bool bInside = U.Room.IsValid && U.Room.ExpandBy(40).IsInsideXY(U.RoomFrame.InverseTransformPosition(Who));
		if (U.bRoof) { if (bInside || (U.Box.IsValid && FMath::LineBoxIntersection(U.Box, Chest, Eye, Eye - Chest))) Want = bInside ? 0 : 0.12f; }
		else if (U.Box.IsValid && U.Box.GetSize().Z > 130 && FMath::LineBoxIntersection(U.Box, Chest, Eye, Eye - Chest)) Want = 0.16f;
		if (Want == U.Fade) continue;
		if (!U.bSwapped)
		{
			U.bSwapped = true;
			for (UStaticMeshComponent* C : U.Parts) for (int32 M = 0; M < C->GetNumMaterials(); ++M)
			{
				UMaterialInterface* Old = C->GetMaterial(M); if (!Old) continue; const FString B = Old->GetBaseMaterial()->GetName(); const TCHAR* Cut = B.StartsWith(TEXT("M_Surface")) ? TEXT("M_SurfaceCut") : B.StartsWith(TEXT("M_Model")) ? TEXT("M_ModelCut") : nullptr;
				if (Cut) { UMaterialInstanceDynamic* I = UMaterialInstanceDynamic::Create(Surface(Cut), this); I->CopyMaterialUniformParameters(Old); I->SetScalarParameterValue(TEXT("Fade"), 1); C->SetMaterial(M, I); Keep.Add(I); }
			}
		}
		U.Fade = FMath::FInterpConstantTo(U.Fade, Want, Dt, 4);
		for (UStaticMeshComponent* C : U.Parts) { bool bPlain = true; for (int32 M = 0; M < C->GetNumMaterials(); ++M) if (auto* I = Cast<UMaterialInstanceDynamic>(C->GetMaterial(M)); I && I->Parent && I->GetBaseMaterial()->GetName().EndsWith(TEXT("Cut"))) { I->SetScalarParameterValue(TEXT("Fade"), U.Fade); bPlain = false; } if (bPlain && !Doors.Contains(C)) C->SetVisibility(U.Fade > 0.5f); }
	}
	if (Doors.Num() == 2)
	{
		GateOpen = FMath::FInterpConstantTo(GateOpen, bGateShut ? 0.f : 1.f, Dt, 0.8f); const double Hw = S->Wall.GateWidth / 2;
		for (int32 K = 0; K < 2; ++K) { const double Side = K ? 1 : -1; const FFrame F{ GatePos, GateYaw }, Leaf{ F.At(Side * Hw, 0), GateYaw - Side * 80 * FMath::SmoothStep(0.f, 1.f, GateOpen) }; Doors[K]->SetWorldLocationAndRotation(Leaf.At(-Side * Hw / 2, 0, 1.65), FRotator(0, Leaf.Yaw, 0)); }
	}
	for (int32 I = Trees.Num() - 1; I >= 0; --I) if (Trees[I].Fall >= 0)
	{
		FDSTree& T = Trees[I]; T.Fall += Dt; const double A = FMath::Square(FMath::Min(T.Fall / 1.4, 1.0)) * 86; const FVector Axis = FVector::CrossProduct(FVector::UpVector, T.Away);
		T.Mesh->SetWorldRotation(FQuat(Axis, FMath::DegreesToRadians(A) - 0.0) * FQuat(FVector::UpVector, FMath::DegreesToRadians(T.Mesh->GetComponentRotation().Yaw * 0)));
		if (T.Fall > 3) { if (Units.IsValidIndex(T.Unit)) Units[T.Unit].Parts.Empty(); T.Mesh->DestroyComponent(); Trees.RemoveAt(I); }
	}
	const float Dark = 1 - Day, Time = GetWorld()->GetTimeSeconds();
	auto Power = [](const UPointLightComponent* L) { return L->ComponentTags.Num() ? FCString::Atof(*L->ComponentTags[0].ToString()) : 10.f; };
	for (UPointLightComponent* L : Lamps) { L->SetIntensity(Power(L) * Dark); L->SetVisibility(Dark > 0.05f); }
	for (int32 I = 0; I < Fires.Num(); ++I) Fires[I]->SetIntensity(Power(Fires[I]) * (0.35f + 0.65f * Dark) * (0.85f + 0.15f * FMath::Sin(Time * 11 + I * 3) + 0.1f * FMath::Sin(Time * 23 + I)));
}
