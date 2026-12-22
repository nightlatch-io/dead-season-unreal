#include "Rules/DSWall.h"
#include "Rules/DSData.h"

static FVector2D Closest(FVector2D P, FVector2D A, FVector2D B)
{
	const FVector2D D = B - A; const double L = D.SizeSquared();
	return L < 1e-9 ? A : A + D * FMath::Clamp(((P - A) | D) / L, 0.0, 1.0);
}

void FDSWallLine::Build()
{
	Line.Reset(); Cum.Reset(); Sections.Reset();
	const FJson Cfg = DSData::Obj(DSData::Entry(TEXT("areas"), TEXT("homestead")), TEXT("palisade"));
	const TArray<TSharedPtr<FJsonValue>>* Pts;
	if (!Cfg || !Cfg->TryGetArrayField(TEXT("points"), Pts)) return;
	for (const auto& V : *Pts) { const auto& A = V->AsArray(); if (A.Num() >= 2) Line.Add(FVector2D(A[0]->AsNumber(), A[1]->AsNumber())); }
	if (Line.Num() < 2) return;
	Center = DSData::Vec2(Cfg, TEXT("center")); Gate = DSData::Vec2(Cfg, TEXT("gate")); GateWidth = DSData::Num(Cfg, TEXT("gate_width"), 7);
	Cum.Add(0);
	for (int32 I = 1; I < Line.Num(); ++I) Cum.Add(Cum[I - 1] + FVector2D::Distance(Line[I], Line[I - 1]));
	GateAt = Project(Gate);
	for (const FVector2D R : { FVector2D(0, GateAt - GateWidth / 2), FVector2D(GateAt + GateWidth / 2, Cum.Last()) })
	{
		const double A = FMath::Max(0.0, R.X), B = FMath::Min(Cum.Last(), R.Y);
		if (B - A < 1) continue;
		const int32 N = FMath::Max(1, FMath::RoundToInt((B - A) / 12.0));
		for (int32 K = 0; K < N; ++K) Sections.Add(FVector2D(FMath::Lerp(A, B, double(K) / N), FMath::Lerp(A, B, double(K + 1) / N)));
	}
}
void FDSWallLine::At(double S, FVector2D& Pos, FVector2D& Dir) const
{
	Pos = FVector2D::ZeroVector; Dir = FVector2D(1, 0);
	for (int32 I = 0; I + 1 < Line.Num(); ++I)
		if (S <= Cum[I + 1] || I == Line.Num() - 2)
		{
			Pos = FMath::Lerp(Line[I], Line[I + 1], FMath::Clamp((S - Cum[I]) / FMath::Max(Cum[I + 1] - Cum[I], 0.001), 0.0, 1.0));
			Dir = (Line[I + 1] - Line[I]).GetSafeNormal();
			return;
		}
}
double FDSWallLine::Project(FVector2D P) const
{
	double Best = 1e18, S = 0;
	for (int32 I = 0; I + 1 < Line.Num(); ++I)
	{
		const FVector2D Q = Closest(P, Line[I], Line[I + 1]); const double D = FVector2D::Distance(P, Q);
		if (D < Best) { Best = D; S = Cum[I] + FVector2D::Distance(Q, Line[I]); }
	}
	return S;
}
double FDSWallLine::Distance(FVector2D P) const
{
	double Best = 1e18;
	for (int32 I = 0; I + 1 < Line.Num(); ++I) Best = FMath::Min(Best, FVector2D::Distance(P, Closest(P, Line[I], Line[I + 1])));
	return Best;
}
bool FDSWallLine::Inside(FVector2D P) const
{
	bool In = false;
	for (int32 I = 0, J = Line.Num() - 1; I < Line.Num(); J = I++)
		if ((Line[I].Y > P.Y) != (Line[J].Y > P.Y) && P.X < (Line[J].X - Line[I].X) * (P.Y - Line[I].Y) / (Line[J].Y - Line[I].Y) + Line[I].X) In = !In;
	return In;
}
int32 FDSWallLine::SectionAt(FVector2D P) const
{
	const double S = Project(P); int32 Best = Sections.Num() ? 0 : -1; double Bd = 1e18;
	for (int32 I = 0; I < Sections.Num(); ++I)
	{
		if (S >= Sections[I].X && S <= Sections[I].Y) return I;
		const double D = FMath::Min(FMath::Abs(S - Sections[I].X), FMath::Abs(S - Sections[I].Y));
		if (D < Bd) { Bd = D; Best = I; }
	}
	return Best;
}
FVector2D FDSWallLine::SectionPoint(int32 I, double T) const
{
	FVector2D P = FVector2D::ZeroVector, D;
	if (Sections.IsValidIndex(I)) At(FMath::Lerp(Sections[I].X, Sections[I].Y, T), P, D);
	return P;
}
FVector2D FDSWallLine::Outward(int32 I) const
{
	FVector2D P, D;
	if (!Sections.IsValidIndex(I)) return FVector2D(1, 0);
	At((Sections[I].X + Sections[I].Y) / 2, P, D);
	const FVector2D O(D.Y, -D.X);
	return ((P - Center) | O) < 0 ? -O : O;
}
FString FDSWallLine::SectionName(int32 I) const
{
	static const TCHAR* Names[] = { TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west"), TEXT("north"), TEXT("north-east") };
	const FVector2D V = SectionPoint(I) - Center;
	return FString::Printf(TEXT("the %s side"), Names[((FMath::RoundToInt(FMath::Atan2(V.Y, V.X) / (PI / 4)) % 8) + 8) % 8]);
}
