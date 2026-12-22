#pragma once
#include "CoreMinimal.h"
class ADSWorld; class ADSPerson;

/** The first day, one thing at a time. Each step waits for the player to really do it, and moves on by itself if they can't. The clock stands still meanwhile. */
class FDSGuide
{
public:
	enum EStep { Walk, Look, Zoom, Run, Go, Search, Pack, Use, Weapons, ClosePack, Swing, Dodge, Listen, Walker, Loot, End, Count };
	explicit FDSGuide(ADSWorld& World); void Tick(float Dt); void Leave();
	FString Title() const, Text(bool bPad) const; int32 Step = -1; bool bDone = false, bOver = false;
private:
	void Show(int32 I); void Done(); int32 Carried() const; FVector Place(double X, double Z) const;
	ADSWorld& W; double T = 0, DoneT = 0, Acc = 0; FVector Was = FVector::ZeroVector, Mark = FVector::ZeroVector; FString Gift; int32 Had = 0; bool bOpened = false; TWeakObjectPtr<ADSPerson> Dead; FVector DeadAt = FVector::ZeroVector;
};
