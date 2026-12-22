#include "DSMakeMindsCommandlet.h"
#include "AI/DSMind.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "StateTree.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditingSubsystem.h"
#include "StateTreeEditorData.h"
#include "StateTreeFactory.h"
#include "StateTreeState.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, DeadSeasonEditor)

struct FLine { const TCHAR* Name; EDSAsk When; EDSDo Do; };

/** One state per line, most pressing first. Any state gives way the moment a line above it comes true; when it is finished, or no longer true, the choice starts from the top. */
static bool Make(const TCHAR* Name, TConstArrayView<FLine> Lines)
{
	const FString Path = FString(TEXT("/Game/AI/")) + Name; UPackage* Pack = CreatePackage(*Path); Pack->FullyLoad();
	UStateTreeFactory* F = NewObject<UStateTreeFactory>(); F->SetSchemaClass(UDSMindSchema::StaticClass());
	UStateTree* Tree = Cast<UStateTree>(F->FactoryCreateNew(UStateTree::StaticClass(), Pack, Name, RF_Public | RF_Standalone, nullptr, GWarn)); if (!Tree) return false;
	UStateTreeEditorData* Data = CastChecked<UStateTreeEditorData>(Tree->EditorData); UStateTreeState& Root = *Data->SubTrees[0]; TArray<UStateTreeState*> Made;
	for (const FLine& L : Lines)
	{
		UStateTreeState& S = Root.AddChildState(L.Name); if (L.When != EDSAsk::Always) S.AddEnterCondition<FDSAsk>(L.When); S.AddTask<FDSDo>(L.Do);
		for (int32 I = 0; I < Made.Num(); ++I) S.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, Made[I]).AddConditionWithOuter<FDSAsk>(&S, Lines[I].When);
		if (L.When != EDSAsk::Always) S.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &Root).AddConditionWithOuter<FDSAsk>(&S, L.When, true);
		S.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root); Made.Add(&S);
	}
	FStateTreeCompilerLog Log; const bool bOk = UStateTreeEditingSubsystem::CompileStateTree(Tree, Log); Log.DumpToLog(LogTemp); if (!bOk) return false;
	Pack->MarkPackageDirty(); FSavePackageArgs A; A.TopLevelFlags = RF_Public | RF_Standalone; return UPackage::SavePackage(Pack, Tree, *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension()), A);
}
int32 UDSMakeMindsCommandlet::Main(const FString&)
{
	const FLine Dead[] = {
		{ TEXT("Leave at dawn"), EDSAsk::Leaving, EDSDo::Leave }, { TEXT("Lunge or charge"), EDSAsk::Rushing, EDSDo::Rush }, { TEXT("Strike"), EDSAsk::Striking, EDSDo::Strike }, { TEXT("Chase"), EDSAsk::SeesPrey, EDSDo::Chase },
		{ TEXT("Search where they were"), EDSAsk::LostPrey, EDSDo::Search }, { TEXT("Batter the wall"), EDSAsk::AtWall, EDSDo::Batter }, { TEXT("March with the horde"), EDSAsk::InHorde, EDSDo::March },
		{ TEXT("Look into a noise"), EDSAsk::Heard, EDSDo::Investigate }, { TEXT("Wander"), EDSAsk::Always, EDSDo::Wander } };
	const FLine Living[] = {
		{ TEXT("Go out scavenging"), EDSAsk::GoingOut, EDSDo::GoOut }, { TEXT("Keep watch"), EDSAsk::OnWatch, EDSDo::Watch }, { TEXT("Fight"), EDSAsk::Threatened, EDSDo::Fight }, { TEXT("Shelter"), EDSAsk::Afraid, EDSDo::Shelter },
		{ TEXT("Stay put"), EDSAsk::ToldToStay, EDSDo::Stay }, { TEXT("Follow you"), EDSAsk::WithYou, EDSDo::Follow }, { TEXT("Work"), EDSAsk::AtWork, EDSDo::Work },
		{ TEXT("Sleep"), EDSAsk::Bedtime, EDSDo::Sleep }, { TEXT("Relax"), EDSAsk::Always, EDSDo::Relax } };
	const bool A = Make(TEXT("ST_Infected"), Dead), B = Make(TEXT("ST_Survivor"), Living); UE_LOG(LogTemp, Display, TEXT("DS minds: infected %s, survivor %s"), A ? TEXT("ok") : TEXT("FAILED"), B ? TEXT("ok") : TEXT("FAILED")); return A && B ? 0 : 1;
}
