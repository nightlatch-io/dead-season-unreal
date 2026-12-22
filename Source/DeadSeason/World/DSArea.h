#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/DSState.h"
#include "World/DSGrid.h"
#include "DSArea.generated.h"

class UStaticMeshComponent; class UHierarchicalInstancedStaticMeshComponent; class UMaterialInterface; class UPointLightComponent;

/** Something the player can use. */
struct FDSSpot { FString Type, Id, Label; FJson Data; FVector Pos = FVector::ZeroVector; double Radius = 230; bool bUsed = false, bGone = false; FDSStore Items; bool bHasItems = false; int32 Section = -1, Unit = -1; };
/** Parts that fade together when they stand between the camera and a person. Fading never touches collision. */
struct FDSUnit { TArray<UStaticMeshComponent*> Parts; TArray<UMaterialInterface*> Mats; FBox Box = FBox(ForceInit); FBox Room = FBox(ForceInit); FTransform RoomFrame; float Fade = 1; bool bRoof = false, bSwapped = false; };
struct FDSTree { UStaticMeshComponent* Mesh = nullptr; FVector Pos; FString Key; double Hp = 3, Fall = -1; FVector Away = FVector::ForwardVector; int32 Unit = -1; };
struct FDSHeat { FVector Pos; double Radius; bool bHearth; };

/** Builds one place from its data: ground, roads, buildings, wall, plants, things to use. */
UCLASS()
class ADSArea : public AActor
{
	GENERATED_BODY()
public:
	ADSArea();
	void Build(const FJson& InDef, FDSState& InState);
	void RefreshPlot(const FString& Id); void RefreshWall(bool bForce = false); void SetGate(bool bClosed, bool bInstant);
	void UpdateRepairs();
	void Tick2(float Dt, const FVector& Eye, const FVector& Player, float Daylight);           // fades, gate, falling trees, lamps
	int32 AddBag(const FVector& P, const FDSStore& Items, const FString& Id);
	void Marker(const FVector* P);                 // a soft light to walk to; nothing removes it
	void RemoveSpot(int32 I); void Fell(int32 Tree, const FVector& Away);
	FVector2D HalfSize() const { return Half; }
	FJson Def; FString Id; FDSGrid Grid; TArray<FDSSpot> Spots; TArray<FDSTree> Trees; TArray<FDSHeat> Heat; TArray<FDSUnit> Units; bool bGateShut = false;
	static UStaticMesh* MeshOf(const FString& Folder); static UMaterialInterface* Surface(const TCHAR* Name);

private:
	void Dress();
	struct FFrame { FVector O; double Yaw = 0; FVector At(double X, double Z, double H = 0) const; };
	struct FPiece { UStaticMeshComponent* C; };
	FDSState* S = nullptr; FVector2D Half; FRandomStream R; TArray<TPair<FBox2D, double>> Avoid; TArray<TPair<FVector2D, FVector2D>> Roads; TArray<double> RoadHalf;
	UPROPERTY() TArray<TObjectPtr<UObject>> Keep;
	TMap<FString, TArray<USceneComponent*>> Groups; FString Group; int32 Unit = -1; TArray<TTuple<FString, FVector, FVector2D, double>> Blocks;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Doors; float GateOpen = 1; FVector GatePos; double GateYaw = 0; bool bGateBlocked = false; FString WallKey;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps; UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Fires;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> MarkParts;
	TMap<FString, UHierarchicalInstancedStaticMeshComponent*> Cover;

	UStaticMeshComponent* Add(UStaticMesh* M, const FTransform& T, UMaterialInterface* Mat, bool bSolid);
	/** Size and position in metres in the frame: X right, Z toward the front, H up (centre of the box). */
	UStaticMeshComponent* Box(const FFrame& F, FVector Size, FVector At, const TCHAR* Mat, FLinearColor Tint = FLinearColor::White, bool bSolid = true, FRotator Turn = FRotator::ZeroRotator, const TCHAR* Shape = TEXT("Cube"));
	UStaticMeshComponent* Model(const FFrame& F, const FString& Name, double X, double Z, double Yaw = 0, double Biggest = 0, bool bSolid = true, double H = 0);
	void Solid(const FVector& C, FVector2D Half, double Yaw); void Light(const FVector& P, FLinearColor C, float Power, float Radius, bool bFire);
	void NewUnit(bool bRoof = false); void Clear(const FString& G); UMaterialInterface* Tinted(const TCHAR* Mat, FLinearColor C, double Size);
	void House(const FFrame& F, double W, double D, double H, const TCHAR* WallMat, FLinearColor WallC, const TCHAR* RoofMat, FLinearColor RoofC, bool bBoarded, bool bRuined, const FString& Furnish);
	void Prop(const FJson& P); void Plot(const FJson& P); void Spot(const FJson& P); void Scatter(const FJson& P); void Road(const FJson& P); void Building(const FString& B, int32 Level, bool bWorks, const FFrame& F);
	bool Clear2(FVector2D P, double Extra, bool bRoad) const;
public:
	void Plant(const FString& Folder, const FVector& P, double Yaw, double Scale);
private:
};
