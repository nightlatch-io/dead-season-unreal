#pragma once
#include "CoreMinimal.h"
#include "SmartObjectDefinition.h"
#include "SmartObjectRuntime.h"
#include "DSWork.generated.h"

class ADSPerson; class ADSArea; class FDSState;

/** What is done at a place. The acts themselves are in Content/Data/work.json, so mods can change them. */
UCLASS()
class UDSWork : public USmartObjectBehaviorDefinition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Dead Season") FName Act;
};

/** Places to work, sleep and stand at home, as Smart Objects: one person claims one spot, so nobody shares a tool or a bed. */
UCLASS()
class UDSWorkplaces : public UObject
{
	GENERATED_BODY()
public:
	/** Lays the spots out again from the data, for what stands now. Everyone lets go of theirs. */
	void Rebuild(const ADSArea& Area, const FDSState& S);
	void Clear();
	/** The nearest free spot for this act at this place. Out is where to stand and which way to face; Out's height is above the ground. */
	bool Claim(const ADSPerson* P, const FString& Place, const FString& Act, FTransform& Out);
	void Free(const ADSPerson* P);
	/** Where something is, whether or not it has spots. */
	bool Find(const FString& Place, FVector& Out) const;
	int32 Taken() const { return Claims.Num(); }
private:
	class USmartObjectSubsystem* Sub() const;
	UPROPERTY() TArray<TObjectPtr<USmartObjectDefinition>> Defs;
	TMap<FString, FSmartObjectHandle> Made; TMap<FString, FVector> Centres; TMap<TWeakObjectPtr<const ADSPerson>, FSmartObjectClaimHandle> Claims;
};
