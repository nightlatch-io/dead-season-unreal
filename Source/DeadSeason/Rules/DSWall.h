#pragma once
#include "CoreMinimal.h"

/** The homestead wall as a line on the ground (data metres), cut into sections of about 12 m with a gap for the gate. */
struct FDSWallLine
{
	TArray<FVector2D> Line;
	TArray<double> Cum;                       // length along the line at each point
	TArray<FVector2D> Sections;               // (from, to) along the line
	FVector2D Center = FVector2D::ZeroVector, Gate = FVector2D::ZeroVector;
	double GateWidth = 7, GateAt = 0;

	void Build();                             // reads the homestead area
	void At(double S, FVector2D& Pos, FVector2D& Dir) const;
	double Project(FVector2D P) const;
	double Distance(FVector2D P) const;
	bool Inside(FVector2D P) const;
	int32 SectionAt(FVector2D P) const;
	FVector2D SectionPoint(int32 I, double T = 0.5) const;
	FVector2D Outward(int32 I) const;
	FString SectionName(int32 I) const;
};
