#include "World/DSGrid.h"

static const FIntPoint Dirs[8] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };
static const uint16 Far = 0xffff;

void FDSGrid::Reset(double Half) { N = FMath::Max(2, FMath::CeilToInt32(Half * 2 / Cell)); Solid.Init(0, N * N); Dist.Init(Far, N * N); }
void FDSGrid::Block(const FVector& C, const FVector2D& Half, double Yaw, bool bOn, double Grow)
{
	const FVector2D H = Half + FVector2D(Grow, Grow); const double R = H.Size();
	const FIntPoint A = At(C - FVector(R, R, 0)), B = At(C + FVector(R, R, 0)); const FVector2D O(C.X, C.Y);
	for (int32 Y = FMath::Max(0, A.Y); Y <= FMath::Min(N - 1, B.Y); ++Y) for (int32 X = FMath::Max(0, A.X); X <= FMath::Min(N - 1, B.X); ++X)
	{
		const FVector P = Pos({ X, Y }); const FVector2D L = (FVector2D(P.X, P.Y) - O).GetRotated(-Yaw);
		if (FMath::Abs(L.X) > H.X || FMath::Abs(L.Y) > H.Y) continue;
		uint8& S = Solid[Id({ X, Y })]; if (bOn) S = FMath::Min(254, S + 1); else if (S) --S;
	}
}
FVector FDSGrid::Nearest(const FVector& P, int32 Reach) const
{
	const FIntPoint C = At(P); double Best = 1e18; FVector Out = P;
	if (Open(P)) return P;
	for (int32 Y = -Reach; Y <= Reach; ++Y) for (int32 X = -Reach; X <= Reach; ++X)
	{ const FIntPoint Q(C.X + X, C.Y + Y); if (In(Q) && !Solid[Id(Q)]) if (const double D = X * X + Y * Y; D < Best) { Best = D; Out = Pos(Q); Out.Z = P.Z; } }
	return Out;
}
bool FDSGrid::Step(FIntPoint C, int32 K, FIntPoint& Q) const
{
	Q = C + Dirs[K];
	if (!In(Q) || Solid[Id(Q)]) return false;
	return K < 4 || (!Solid[Id({ C.X, Q.Y })] && !Solid[Id({ Q.X, C.Y })]);       // never cut a corner
}
void FDSGrid::Flow(const FVector& Goal)
{
	Dist.Init(Far, N * N); const FIntPoint G = At(Nearest(Goal)); if (!In(G)) return;
	TArray<TArray<FIntPoint>> Rings; Rings.SetNum(16); Rings[0].Add(G); Dist[Id(G)] = 0; int32 Left = 1;     // costs 5 and 7: ring buffer instead of a heap
	for (int32 D = 0; Left > 0 && D < Far - 16; ++D)
	{
		TArray<FIntPoint> Now = MoveTemp(Rings[D % 16]); Rings[D % 16].Reset(); Left -= Now.Num();
		for (const FIntPoint C : Now)
		{
			if (Dist[Id(C)] != D) continue;
			for (int32 K = 0; K < 8; ++K) { FIntPoint Q; if (!Step(C, K, Q)) continue; const int32 V = D + (K < 4 ? 5 : 7); if (V < Dist[Id(Q)]) { Dist[Id(Q)] = uint16(V); Rings[V % 16].Add(Q); ++Left; } }
		}
	}
}
bool FDSGrid::Next(const FVector& From, FVector& Out) const
{
	FIntPoint C = At(Nearest(From)); if (!In(C) || Dist[Id(C)] == Far) return false;
	for (int32 I = 0; I < 3; ++I)                                                    // look three cells ahead for a smoother line
	{
		FIntPoint Best = C; for (int32 K = 0; K < 8; ++K) { FIntPoint Q; if (Step(C, K, Q) && Dist[Id(Q)] < Dist[Id(Best)]) Best = Q; }
		if (Best == C) break; C = Best;
	}
	Out = Pos(C); Out.Z = From.Z; return true;
}
bool FDSGrid::Path(const FVector& From, const FVector& To, TArray<FVector>& Out, int32 Max) const
{
	Out.Reset(); const FIntPoint A = At(Nearest(From)), B = At(Nearest(To)); if (!In(A) || !In(B) || Solid[Id(A)] || Solid[Id(B)]) return false;
	struct FN { int32 F; FIntPoint C; bool operator<(const FN& O) const { return F < O.F; } };
	auto H = [&](FIntPoint C) { const int32 X = FMath::Abs(C.X - B.X), Y = FMath::Abs(C.Y - B.Y); return 5 * FMath::Max(X, Y) + 2 * FMath::Min(X, Y); };
	TArray<FN> Heap; TMap<int32, TPair<int32, int32>> Seen; Heap.HeapPush({ H(A), A }); Seen.Add(Id(A), { 0, -1 });
	while (Heap.Num() && Seen.Num() < Max)
	{
		FN T; Heap.HeapPop(T); const int32 G = Seen[Id(T.C)].Key;
		if (T.C == B)
		{
			for (int32 I = Id(B); I >= 0; I = Seen[I].Value) { FVector P = Pos({ I % N, I / N }); P.Z = From.Z; Out.Insert(P, 0); }
			for (int32 I = 0; I + 2 < Out.Num();) if (Sees(Out[I], Out[I + 2])) Out.RemoveAt(I + 1); else ++I;      // straighten
			return true;
		}
		if (T.F > G + H(T.C)) continue;
		for (int32 K = 0; K < 8; ++K)
		{
			FIntPoint Q; if (!Step(T.C, K, Q)) continue; const int32 V = G + (K < 4 ? 5 : 7); auto* S = Seen.Find(Id(Q));
			if (!S || V < S->Key) { Seen.Add(Id(Q), { V, Id(T.C) }); Heap.HeapPush({ V + H(Q), Q }); }
		}
	}
	return false;
}
bool FDSGrid::Sees(const FVector& A, const FVector& B) const
{
	const int32 S = FMath::Max(1, FMath::CeilToInt32(FVector::Dist2D(A, B) / (Cell * 0.4)));
	for (int32 I = 0; I <= S; ++I) if (!Open(FMath::Lerp(A, B, double(I) / S))) return false;
	return true;
}
