#pragma once
#include "CoreMinimal.h"

/** Walkable ground as half-metre cells. One shared map of distances to the player steers every infected chasing them; other trips use A*. */
class DEADSEASON_API FDSGrid
{
public:
	static constexpr double Cell = 50;                       // cm
	void Reset(double HalfSizeCm);
	void Block(const FVector& Center, const FVector2D& Half, double YawDeg, bool bBlocked = true, double Grow = 25);
	bool Open(const FVector& P) const { const FIntPoint C = At(P); return In(C) && !Solid[Id(C)]; }
	FVector Nearest(const FVector& P, int32 Reach = 12) const;    // closest open spot
	void Flow(const FVector& Goal);                               // rebuild the distances to Goal
	bool Next(const FVector& From, FVector& Out) const;           // next step downhill to the goal; false when it can't be reached
	bool Path(const FVector& From, const FVector& To, TArray<FVector>& Out, int32 MaxCells = 40000) const;
	bool Sees(const FVector& A, const FVector& B) const;          // nothing solid on the straight line
private:
	int32 N = 0; TArray<uint8> Solid; TArray<uint16> Dist;        // Solid counts overlapping blockers
	FIntPoint At(const FVector& P) const { return { FMath::FloorToInt32(P.X / Cell) + N / 2, FMath::FloorToInt32(P.Y / Cell) + N / 2 }; }
	FVector Pos(FIntPoint C) const { return FVector((C.X - N / 2 + 0.5) * Cell, (C.Y - N / 2 + 0.5) * Cell, 0); }
	bool In(FIntPoint C) const { return C.X >= 0 && C.Y >= 0 && C.X < N && C.Y < N; }
	int32 Id(FIntPoint C) const { return C.Y * N + C.X; }
	bool Step(FIntPoint C, int32 K, FIntPoint& Out) const;
};
