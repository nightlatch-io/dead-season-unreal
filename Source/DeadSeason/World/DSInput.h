#pragma once
#include "CoreMinimal.h"
class APlayerController;

enum class EDS : uint8 { Interact, Dodge, Reload, Pack, Attack, Aim, Next, Prev, Sprint, SprintHold, Torch, Quick, Pause, Journal, ZoomIn, ZoomOut, Up, Down, Left, Right, Accept, Back, TabNext, TabPrev, Alt, Click, Count };

/** Every device turned into named actions, read once a frame. Game and menus only ever see this, so tests can play by filling it in. */
struct DEADSEASON_API FDSInput
{
	bool Held[int32(EDS::Count)] = {}, Was[int32(EDS::Count)] = {}, Swallow[int32(EDS::Count)] = {};
	FVector2D Move = FVector2D::ZeroVector, Aim = FVector2D::ZeroVector, Mouse = FVector2D::ZeroVector;      // sticks: X right, Y up
	bool bPad = false, bMouseMoved = false, bPadLost = false, bScripted = false;
	bool Down(EDS A) const { return Held[int32(A)] && !Swallow[int32(A)]; }
	bool Hit(EDS A) const { return Down(A) && !Was[int32(A)]; }
	/** Ignore whatever is held until it is let go, so the press that opens a screen can't also press its first button. */
	void SwallowAll() { for (int32 I = 0; I < int32(EDS::Count); ++I) if (Held[I]) Swallow[I] = true; }
	void Poll(APlayerController* PC, float Dt);
	void Begin();                                  // tests: start a frame with nothing held
	void Press(EDS A) { Held[int32(A)] = true; }
	/** Direction for menus with auto-repeat while held. */
	FIntPoint Nav(float Dt);
	static FString Prompt(EDS A, bool bPad);
private:
	FIntPoint NavWas = FIntPoint::ZeroValue; float NavT = 0; bool bHadPad = false;
};
