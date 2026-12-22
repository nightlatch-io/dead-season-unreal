#pragma once
#include "Commandlets/Commandlet.h"
#include "DSMakeMindsCommandlet.generated.h"

/** Writes /Game/AI/ST_Infected and ST_Survivor. Run it with Tools/minds.sh after changing the lists in the .cpp, or edit the trees by hand in the editor instead. */
UCLASS()
class UDSMakeMindsCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
