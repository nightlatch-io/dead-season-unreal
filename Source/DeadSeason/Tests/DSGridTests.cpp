#include "Misc/AutomationTest.h"
#include "World/DSGrid.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDSGridTest, "DeadSeason.Rules.PathFinding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FDSGridTest::RunTest(const FString&)
{
	FDSGrid G; G.Reset(6000); const FVector A(-1000, 0, 0), B(1000, 0, 0);
	TestTrue("open field", G.Sees(A, B)); G.Block(FVector::ZeroVector, FVector2D(20, 1500), 0); TestFalse("a wall blocks the line", G.Sees(A, B));
	TArray<FVector> P; TestTrue("walks round it", G.Path(A, B, P)); double L = 0; for (int32 I = 1; I < P.Num(); ++I) { L += FVector::Dist(P[I - 1], P[I]); TestTrue("each leg is clear", G.Sees(P[I - 1], P[I])); } TestTrue("by a sensible route", L > 3300 && L < 4300);
	G.Flow(B); FVector X = A; int32 S = 0; for (FVector Nx; S < 500 && FVector::Dist2D(X, B) > 60 && G.Next(X, Nx); ++S) { X = Nx; TestTrue("the chase stays on open ground", G.Open(X)); } TestTrue("the chase arrives", FVector::Dist2D(X, B) <= 160);
	for (const FVector2D Side : { FVector2D(0, 300), FVector2D(0, -300) }) G.Block(B + FVector(Side.X, Side.Y, 0), FVector2D(300, 20), 0); for (const double S2 : { 300.0, -300.0 }) G.Block(B + FVector(S2, 0, 0), FVector2D(20, 300), 0);
	G.Flow(B); FVector O; TestFalse("boxed in: no way there", G.Next(A, O)); TestFalse("and A* agrees", G.Path(A, B, P)); G.Block(B + FVector(-300, 0, 0), FVector2D(20, 300), 0, false); G.Flow(B); TestTrue("a breach opens it", G.Next(A, O));
	G.Block(FVector(3000, 3000, 0), FVector2D(200, 20), 45); TestFalse("turned blocker", G.Open(FVector(3100, 3100, 0))); TestTrue("not its corner box", G.Open(FVector(3130, 2870, 0)));
	return true;
}
#endif
