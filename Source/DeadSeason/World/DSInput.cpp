#include "World/DSInput.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"

struct FBind { EDS A; TArray<FKey> Keys, Pad; };
static const TArray<FBind>& Binds()
{
	static const TArray<FBind> B = {
		{ EDS::Interact, { EKeys::E }, { EKeys::Gamepad_FaceButton_Bottom } }, { EDS::Dodge, { EKeys::SpaceBar }, { EKeys::Gamepad_FaceButton_Right } }, { EDS::Reload, { EKeys::R }, { EKeys::Gamepad_FaceButton_Left } },
		{ EDS::Pack, { EKeys::Tab, EKeys::I }, { EKeys::Gamepad_FaceButton_Top } }, { EDS::Attack, { EKeys::LeftMouseButton }, { EKeys::Gamepad_RightTrigger } }, { EDS::Aim, { EKeys::RightMouseButton }, { EKeys::Gamepad_LeftTrigger } },
		{ EDS::Next, { EKeys::Two }, { EKeys::Gamepad_RightShoulder } }, { EDS::Prev, { EKeys::One }, { EKeys::Gamepad_LeftShoulder } }, { EDS::Sprint, { EKeys::CapsLock }, { EKeys::Gamepad_LeftThumbstick } }, { EDS::SprintHold, { EKeys::LeftShift }, {} },
		{ EDS::Torch, { EKeys::F }, { EKeys::Gamepad_DPad_Right } }, { EDS::Quick, { EKeys::Q }, { EKeys::Gamepad_DPad_Left } }, { EDS::Pause, { EKeys::Escape, EKeys::P }, { EKeys::Gamepad_Special_Right } }, { EDS::Journal, { EKeys::J }, { EKeys::Gamepad_Special_Left } },
		{ EDS::ZoomIn, { EKeys::MouseScrollUp, EKeys::Equals }, { EKeys::Gamepad_DPad_Up } }, { EDS::ZoomOut, { EKeys::MouseScrollDown, EKeys::Hyphen }, { EKeys::Gamepad_DPad_Down } },
		{ EDS::Up, { EKeys::W, EKeys::Up }, { EKeys::Gamepad_DPad_Up } }, { EDS::Down, { EKeys::S, EKeys::Down }, { EKeys::Gamepad_DPad_Down } }, { EDS::Left, { EKeys::A, EKeys::Left }, { EKeys::Gamepad_DPad_Left } }, { EDS::Right, { EKeys::D, EKeys::Right }, { EKeys::Gamepad_DPad_Right } },
		{ EDS::Accept, { EKeys::Enter, EKeys::SpaceBar }, { EKeys::Gamepad_FaceButton_Bottom } }, { EDS::Back, { EKeys::Escape, EKeys::BackSpace }, { EKeys::Gamepad_FaceButton_Right } }, { EDS::TabNext, { EKeys::E }, { EKeys::Gamepad_RightShoulder } }, { EDS::TabPrev, { EKeys::Q }, { EKeys::Gamepad_LeftShoulder } },
		{ EDS::Alt, { EKeys::X }, { EKeys::Gamepad_FaceButton_Left } }, { EDS::Click, { EKeys::LeftMouseButton }, {} }, { EDS::Order, { EKeys::G }, { EKeys::Gamepad_RightThumbstick } } };
	return B;
}
void FDSInput::Begin() { FMemory::Memcpy(Was, Held, sizeof(Held)); for (int32 I = 0; I < int32(EDS::Count); ++I) { if (!Held[I]) Swallow[I] = false; Held[I] = false; } Move = Aim = FVector2D::ZeroVector; bMouseMoved = false; }
void FDSInput::Poll(APlayerController* PC, float Dt)
{
	if (bScripted || !PC || !PC->PlayerInput) return;
	Begin(); bool bPadUsed = false, bKeyUsed = false;
	auto Read = [&](const FKey& K) { return PC->IsInputKeyDown(K) || PC->WasInputKeyJustPressed(K) || (K == EKeys::Gamepad_RightTrigger && PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.35f) || (K == EKeys::Gamepad_LeftTrigger && PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis) > 0.35f); };
	for (const FBind& B : Binds())
	{
		for (const FKey& K : B.Keys) if (Read(K)) { Held[int32(B.A)] = true; bKeyUsed = true; }
		for (const FKey& K : B.Pad) if (Read(K)) { Held[int32(B.A)] = true; bPadUsed = true; }
	}
	auto Stick = [&](const FKey& X, const FKey& Y) { FVector2D V(PC->GetInputAnalogKeyState(X), PC->GetInputAnalogKeyState(Y)); const double L = V.Size(); return L < 0.2 ? FVector2D::ZeroVector : V / L * FMath::Min(1.0, (L - 0.2) / 0.75); };
	Move = Stick(EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY); Aim = Stick(EKeys::Gamepad_RightX, EKeys::Gamepad_RightY); bPadUsed |= !Move.IsZero() || !Aim.IsZero();
	const FVector2D Keys(PC->IsInputKeyDown(EKeys::D) + PC->IsInputKeyDown(EKeys::Right) - PC->IsInputKeyDown(EKeys::A) - PC->IsInputKeyDown(EKeys::Left), PC->IsInputKeyDown(EKeys::W) + PC->IsInputKeyDown(EKeys::Up) - PC->IsInputKeyDown(EKeys::S) - PC->IsInputKeyDown(EKeys::Down));
	if (!Keys.IsZero()) Move = Keys.GetSafeNormal();
	double X = 0, Y = 0; if (PC->GetMousePosition(X, Y)) { const FVector2D M(X, Y); bMouseMoved = FVector2D::Distance(M, Mouse) > 2; Mouse = M; }
	if (bPadUsed) bPad = true; else if (bKeyUsed || bMouseMoved) bPad = false;
	const bool bNow = FSlateApplication::IsInitialized() && FSlateApplication::Get().IsGamepadAttached(); bPadLost = bHadPad && !bNow && bPad; bHadPad = bNow;
}
FIntPoint FDSInput::Nav(float Dt)
{
	FIntPoint D(Down(EDS::Right) - Down(EDS::Left), Down(EDS::Down) - Down(EDS::Up));
	if (D == FIntPoint::ZeroValue && Move.Size() > 0.5) D = FMath::Abs(Move.X) > FMath::Abs(Move.Y) ? FIntPoint(Move.X > 0 ? 1 : -1, 0) : FIntPoint(0, Move.Y > 0 ? -1 : 1);
	if (D.X && D.Y) D.X = 0;
	if (D == FIntPoint::ZeroValue) { NavWas = D; return D; }
	if (D != NavWas) { NavWas = D; NavT = 0.38f; return D; }
	if ((NavT -= Dt) > 0) return FIntPoint::ZeroValue;
	NavT = 0.1f; return D;
}
FString FDSInput::Prompt(EDS A, bool bPad)
{
	switch (A)
	{
	case EDS::Interact: return bPad ? TEXT("A") : TEXT("E"); case EDS::Accept: return bPad ? TEXT("A") : TEXT("Enter"); case EDS::Back: return bPad ? TEXT("B") : TEXT("Esc"); case EDS::Dodge: return bPad ? TEXT("B") : TEXT("Space");
	case EDS::Reload: return bPad ? TEXT("X") : TEXT("R"); case EDS::Alt: return TEXT("X"); case EDS::Pack: return bPad ? TEXT("Y") : TEXT("Tab"); case EDS::Attack: return bPad ? TEXT("RT") : TEXT("Left click"); case EDS::Aim: return bPad ? TEXT("LT") : TEXT("Right click");
	case EDS::Quick: return bPad ? TEXT("D-pad left") : TEXT("Q"); case EDS::Torch: return bPad ? TEXT("D-pad right") : TEXT("F"); case EDS::Pause: return bPad ? TEXT("Menu") : TEXT("Esc"); case EDS::Journal: return bPad ? TEXT("View") : TEXT("J");
	case EDS::TabNext: return bPad ? TEXT("RB") : TEXT("E"); case EDS::TabPrev: return bPad ? TEXT("LB") : TEXT("Q"); case EDS::Order: return bPad ? TEXT("R3") : TEXT("G"); case EDS::Sprint: return bPad ? TEXT("L3") : TEXT("Shift"); default: return FString();
	}
}
