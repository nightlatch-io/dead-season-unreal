#pragma once
#include "CoreMinimal.h"
class ADSWorld;

/** Plays the game from a text file, for tests and pictures. Not in the released game. */
class FDSPlay
{
public:
	static TSharedPtr<FDSPlay> Make();                    // null unless started with -DSPlay=<file>
	void Tick(ADSWorld& W, float Dt);
private:
	TArray<FString> Lines; int32 At = 0; double Left = 0; TSet<int32> Keys; FVector2D Move = FVector2D::ZeroVector, Aim = FVector2D::ZeroVector; FString Out; bool bUnplug = false, bMash = false, bFight = false; int32 Bad = 0; FRandomStream R{ 7 };
	double Frames = 0, Time = 0, Worst = 0;
	void Next(ADSWorld& W); void Say(const FString& T); void Check(ADSWorld& W);
	TSet<int32> Sent, Game;          // keys a menu got, keys the game got
};
