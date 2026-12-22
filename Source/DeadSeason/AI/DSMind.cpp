#include "AI/DSMind.h"
#include "Engine/World.h"
#include "StateTreeExecutionContext.h"
#include "World/DSWorld.h"

static ADSPerson* Who(const FStateTreeExecutionContext& C) { return Cast<ADSPerson>(C.GetOwner()); }
static ADSWorld* Where(const ADSPerson* P) { return P && P->GetWorld() ? P->GetWorld()->GetAuthGameMode<ADSWorld>() : nullptr; }

bool FDSAsk::TestCondition(FStateTreeExecutionContext& C) const { ADSPerson* P = Who(C); ADSWorld* W = Where(P); return W && W->Is(P, Ask) != bIsNot; }
EStateTreeRunStatus FDSDo::EnterState(FStateTreeExecutionContext& C, const FStateTreeTransitionResult&) const { ADSPerson* P = Who(C); ADSWorld* W = Where(P); if (!W) return EStateTreeRunStatus::Failed; W->Begin(P, Do); return EStateTreeRunStatus::Running; }
void FDSDo::ExitState(FStateTreeExecutionContext& C, const FStateTreeTransitionResult&) const { ADSPerson* P = Who(C); if (ADSWorld* W = Where(P)) W->Finish(P, Do); }
EStateTreeRunStatus FDSDo::Tick(FStateTreeExecutionContext& C, const float Dt) const { ADSPerson* P = Who(C); ADSWorld* W = Where(P); return W && W->Act(P, Do, Dt) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded; }
#if WITH_EDITOR
FText FDSAsk::GetDescription(const FGuid&, FStateTreeDataView, const IStateTreeBindingLookup&, EStateTreeNodeFormatting) const { const FText T = StaticEnum<EDSAsk>()->GetDisplayNameTextByValue(int64(Ask)); return bIsNot ? FText::Format(INVTEXT("not {0}"), T) : T; }
FText FDSDo::GetDescription(const FGuid&, FStateTreeDataView, const IStateTreeBindingLookup&, EStateTreeNodeFormatting) const { return StaticEnum<EDSDo>()->GetDisplayNameTextByValue(int64(Do)); }
#endif
