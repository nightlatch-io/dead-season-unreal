#pragma once
#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
class ADSWorld;

/** Draws the whole interface: what you see while playing, and whichever menu is open. It only draws; FDSMenus decides. */
class SDSScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDSScreen) {} SLATE_ARGUMENT(ADSWorld*, World) SLATE_END_ARGS()
	void Construct(const FArguments& A);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
private:
	TWeakObjectPtr<ADSWorld> W;
};
