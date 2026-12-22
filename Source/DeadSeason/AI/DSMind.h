#pragma once
#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeSchema.h"
#include "StateTreeTaskBase.h"
#include "DSMind.generated.h"

/** Something true or false about a person right now. State Trees use these to choose a state. */
UENUM()
enum class EDSAsk : uint8
{
	Leaving UMETA(ToolTip = "Dawn has come and they walk off"), Rushing UMETA(ToolTip = "In a lunge or a charge"), Striking UMETA(ToolTip = "In the middle of a blow"), SeesPrey, LostPrey UMETA(ToolTip = "Saw somebody a moment ago"),
	AtWall UMETA(ToolTip = "Part of a horde, standing at a wall with no way in"), InHorde, Heard UMETA(ToolTip = "Heard something worth a look"),
	GoingOut UMETA(ToolTip = "Leaving to scavenge"), OnWatch UMETA(ToolTip = "Guard on shift"), Threatened UMETA(ToolTip = "An infected is close enough to fight, and they will"), Afraid UMETA(ToolTip = "The dead are near and they won't fight"),
	ToldToStay, WithYou, AtWork UMETA(ToolTip = "On shift, with a job done at home"), Bedtime,
	Always
};
/** Something a person does until it is finished or no longer makes sense. */
UENUM()
enum class EDSDo : uint8
{
	Leave, Rush, Strike, Chase, Search, Batter, March, Investigate, Wander,
	GoOut, Watch, Fight, Shelter, Stay, Follow, Work, Sleep, Relax
};

USTRUCT() struct FDSNoData { GENERATED_BODY() };

USTRUCT(meta = (DisplayName = "Is it true that", Category = "Dead Season"))
struct DEADSEASON_API FDSAsk : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDSNoData;
	FDSAsk() = default; explicit FDSAsk(EDSAsk A, bool bNot = false) : Ask(A), bIsNot(bNot) {}
	UPROPERTY(EditAnywhere, Category = "Dead Season") EDSAsk Ask = EDSAsk::Always;
	UPROPERTY(EditAnywhere, Category = "Dead Season", meta = (DisplayName = "Not")) bool bIsNot = false;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView Data, const IStateTreeBindingLookup& Look, EStateTreeNodeFormatting F = EStateTreeNodeFormatting::Text) const override;
#endif
};
USTRUCT(meta = (DisplayName = "Do", Category = "Dead Season"))
struct DEADSEASON_API FDSDo : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDSNoData;
	FDSDo() = default; explicit FDSDo(EDSDo D) : Do(D) {}
	UPROPERTY(EditAnywhere, Category = "Dead Season") EDSDo Do = EDSDo::Wander;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& T) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& T) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float Dt) const override;
#if WITH_EDITOR
	virtual FText GetDescription(const FGuid& ID, FStateTreeDataView Data, const IStateTreeBindingLookup& Look, EStateTreeNodeFormatting F = EStateTreeNodeFormatting::Text) const override;
#endif
};

/** What a person's State Tree may be made of. The person is the owner; the world does the work. */
UCLASS(meta = (DisplayName = "Dead Season person"))
class DEADSEASON_API UDSMindSchema : public UStateTreeSchema
{
	GENERATED_BODY()
public:
	virtual bool IsStructAllowed(const UScriptStruct* S) const override { return S && (S->IsChildOf(FStateTreeConditionCommonBase::StaticStruct()) || S->IsChildOf(FStateTreeTaskCommonBase::StaticStruct())); }
};
