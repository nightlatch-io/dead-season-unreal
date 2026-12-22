#include "Misc/AutomationTest.h"
#include "World/DSArea.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#if WITH_DEV_AUTOMATION_TESTS
/** Every place must be walkable: from where you arrive to everything you can use. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDSAreaTest, "DeadSeason.World.Areas", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FDSAreaTest::RunTest(const FString&)
{
	FDSState S; S.NewGame(TEXT("sam")); UWorld* W = UWorld::CreateWorld(EWorldType::Game, false); FWorldContext& C = GEngine->CreateNewWorldContext(EWorldType::Game); C.SetCurrentWorld(W);
	auto Reach = [&](ADSArea* A, const TCHAR* When)
	{
		const FVector From = DSData::ToWorld(DSData::Vec2(A->Def, TEXT("arrive_at")));
		TestTrue(FString::Printf(TEXT("%s: arrive on open ground"), *A->Id), A->Grid.Open(From));
		for (const FDSSpot& P : A->Spots) { TArray<FVector> Way; const bool b = A->Grid.Path(From, P.Pos, Way); const double D = b ? FVector::Dist2D(Way.Last(), P.Pos) : 1e9; if (D > P.Radius - 10) AddError(FString::Printf(TEXT("%s (%s): can't get to %s, %.0f cm short"), *A->Id, When, *P.Id, D)); }
	};
	for (const FJson& D : DSData::List(TEXT("areas")))
	{
		const double T0 = FPlatformTime::Seconds(); ADSArea* A = W->SpawnActor<ADSArea>(); A->Build(D, S);
		AddInfo(FString::Printf(TEXT("%s built in %.1f s: %d parts, %d trees"), *A->Id, FPlatformTime::Seconds() - T0, A->Units.Num(), A->Trees.Num())); Reach(A, TEXT("as built"));
		if (A->Id == TEXT("homestead"))
		{
			TestEqual("no gate before there is a wall", A->Spots.ContainsByPredicate([](const FDSSpot& P) { return P.Type == TEXT("gate"); }), false);
			for (auto& B : S.Buildings) { B.Value.Level = B.Value.Target = DSData::Objs(DSData::Entry(TEXT("buildings"), B.Key), TEXT("levels")).Num() - 1; A->RefreshPlot(B.Key); } S.RestoreWall(); A->RefreshWall(true); A->SetGate(false, true); Reach(A, TEXT("fully built"));
			TArray<FVector> Way; const FVector In = DSData::ToWorld({ 0, 6 }), Out = DSData::ToWorld({ 0, 45 }), Back = DSData::ToWorld({ 40, -40 });
			TestTrue("open gate lets you out", A->Grid.Path(In, Out, Way)); A->SetGate(true, true); TestFalse("shut gate keeps the dead out", A->Grid.Path(Back, In, Way)); S.DamageWall(4, 5, true); A->RefreshWall(); TestTrue("a breach lets them in", A->Grid.Path(Back, In, Way));
			TestTrue("and can be repaired", A->Spots.ContainsByPredicate([](const FDSSpot& P) { return P.Type == TEXT("wall_repair") && P.Section == 4; })); S.RepairWall(4, 50); A->RefreshWall(); TestFalse("repaired wall holds", A->Grid.Path(Back, In, Way)); A->SetGate(false, true); TestTrue("opened again", A->Grid.Path(Back, In, Way));
		}
		A->Destroy();
	}
	GEngine->DestroyWorldContext(W); W->DestroyWorld(false); return true;
}
#endif
