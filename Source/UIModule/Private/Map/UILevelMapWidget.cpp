#include "Map/UILevelMapWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Map/UIMapCapture.h"
#include "Map/UIMapZoom.h"
#include "Map/UIMarkerModel.h"
#include "Map/UIMarkerObserver.h"
#include "Map/UIMarkerSubsystem.h"
#include "Map/UIMarkerWidget.h"

TSharedRef<SWidget> UUILevelMapWidget::RebuildWidget()
{
	if (!IsDesignTime() && WidgetTree && MapImage && !MarkerCanvas && WidgetTree->RootWidget == MapImage.Get())
	{
		auto* Layers = WidgetTree->ConstructWidget<UOverlay>();
		MarkerCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();

		auto* ImageLayer = Layers->AddChildToOverlay(MapImage.Get());
		ImageLayer->SetHorizontalAlignment(HAlign_Fill);
		ImageLayer->SetVerticalAlignment(VAlign_Fill);

		auto* MarkerLayer = Layers->AddChildToOverlay(MarkerCanvas.Get());
		MarkerLayer->SetHorizontalAlignment(HAlign_Fill);
		MarkerLayer->SetVerticalAlignment(VAlign_Fill);

		WidgetTree->RootWidget = Layers;
	}
	TSharedRef<SWidget> LocalMap = Super::RebuildWidget();
	if (!IsDesignTime() && GetWorld())
	{
		auto* Markers = GetWorld()->GetSubsystem<UUIMarkerSubsystem>();
		if (Markers && Markers->ExtendMap.IsBound())
			return Markers->ExtendMap.Execute(this, LocalMap);
	}
	return LocalMap;
}

void UUILevelMapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	auto* World = GetWorld();
	if (!MapImage || !World) return;

	WorldPanOffset = FVector::ZeroVector;
	ZoomAnchorUV = FVector2D::ZeroVector;
	CurrentBoundsWidth = FMath::Clamp(DefaultMapBoundsWidth, MinMapBoundsWidth, MaxMapBoundsWidth);
	TargetBoundsWidth = CurrentBoundsWidth;

	MapImage->SetBrushResourceObject(nullptr);
	for (TActorIterator<AUIMapCapture> It(World); It; ++It)
	{
		MapSource = *It;
		break;
	}
	if (!MapSource.IsValid())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AUIMapCapture* TransientCapture = World->SpawnActor<AUIMapCapture>(Params))
		{
			MapSource = TransientCapture;
			bSpawnedTransientCapture = true;
		}
	}

	if (AUIMapCapture* Source = MapSource.Get())
	{
		Source->MinMapBoundsWidth = MinMapBoundsWidth;
		Source->MaxMapBoundsWidth = MaxMapBoundsWidth;
		Source->CaptureDistance = DefaultCaptureDistance;
		Source->SetMapBounds(CurrentBoundsWidth);
		if (bFollowLocalPlayer)
		{
			Source->bFollowLocalPlayer = true;
			Source->UpdateForPawn(GetOwningPlayerPawn(), WorldPanOffset, true);
		}
		if (UTextureRenderTarget2D* Texture = Source->GetOrCaptureMap())
		{
			MapImage->SetBrushResourceObject(Texture);
			MapImage->SetVisibility(ESlateVisibility::Visible);
			LastCaptureSerial = Source->GetCaptureSerial();
		}
		else
		{
			MapSource.Reset();
		}
	}
	if (!MapSource.IsValid() || !MarkerCanvas) return;
	MarkerCanvas->SetClipping(EWidgetClipping::ClipToBounds);
	MarkerCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	const auto* Subsystem = World->GetSubsystem<UUIMarkerSubsystem>();
	auto* Observer = Subsystem ? Subsystem->GetMarkerObserver(GetOwningLocalPlayer()) : nullptr;
	if (!Observer) return;

	MarkerObserver = Observer;
	Observer->OnMarkerVisible.AddUObject(this, &ThisClass::MountOrUpdateMarker);
	Observer->OnMarkerHidden.AddUObject(this, &ThisClass::DemountMarker);

	UpdateMapView();
	RefreshVisibleMarkers();
}

void UUILevelMapWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (AUIMapCapture* Source = MapSource.Get())
	{
		bool bShouldForceCapture = false;
		if (CurrentBoundsWidth != TargetBoundsWidth)
		{
			const float OldWidth = CurrentBoundsWidth;
			const double LogCurrent = FMath::Loge(FMath::Max(1.0, static_cast<double>(CurrentBoundsWidth)));
			const double LogTarget = FMath::Loge(FMath::Max(1.0, static_cast<double>(TargetBoundsWidth)));
			const double LogNext = FMath::FInterpTo(LogCurrent, LogTarget, InDeltaTime, ZoomInterpSpeed);
			CurrentBoundsWidth = static_cast<float>(FMath::Clamp(FMath::Exp(LogNext), MinMapBoundsWidth, MaxMapBoundsWidth));
			if (FMath::Abs(CurrentBoundsWidth - TargetBoundsWidth) / FMath::Max(1.f, TargetBoundsWidth) < 0.005f)
			{
				CurrentBoundsWidth = TargetBoundsWidth;
			}
			WorldPanOffset += UIMapZoom::PanStep(ZoomAnchorUV, Source->GetCameraRightVector(),
				Source->GetCameraUpVector(), OldWidth, CurrentBoundsWidth);
			Source->SetMapBounds(CurrentBoundsWidth);
			bShouldForceCapture = true;
		}

		if (Source->bFollowLocalPlayer && Source->UpdateForPawn(GetOwningPlayerPawn(), WorldPanOffset, bShouldForceCapture))
		{
			if (UTextureRenderTarget2D* Texture = Source->GetOrCaptureMap())
			{
				MapImage->SetBrushResourceObject(Texture);
			}
		}
	}
	UpdateMapView();
}

void UUILevelMapWidget::UpdateMapView()
{
	const AUIMapCapture* Source = MapSource.Get();
	if (!Source || !MapImage) return;

	const FVector2D Size = MapImage->GetCachedGeometry().GetLocalSize();
	if (Size.X <= 0.0 || Size.Y <= 0.0) return;

	const double Aspect = Size.X / Size.Y;
	const FVector2D VisibleFraction(FMath::Min(Aspect, 1.0), FMath::Min(1.0 / Aspect, 1.0));
	const FVector2D HalfSize = VisibleFraction * 0.5;
	const FVector2D CenterUV(0.5, 0.5);
	const FBox2d NewRegion(CenterUV - HalfSize, CenterUV + HalfSize);

	const uint32 CurrentSerial = Source->GetCaptureSerial();
	const bool bRegionUnchanged = MapUVRegion.bIsValid && NewRegion.Min.Equals(MapUVRegion.Min) && NewRegion.Max.Equals(MapUVRegion.Max);
	if (bRegionUnchanged && LastCaptureSerial == CurrentSerial) return;

	LastCaptureSerial = CurrentSerial;
	MapUVRegion = NewRegion;
	FSlateBrush Brush = MapImage->GetBrush();
	Brush.SetUVRegion(MapUVRegion);
	MapImage->SetBrush(Brush);

	RefreshVisibleMarkers();
}

void UUILevelMapWidget::RefreshVisibleMarkers()
{
	if (LocalPing) MountOrUpdateMarker(LocalPing.Get(), EUIMarkerSurface::Map, false);
	if (const auto* Observer = MarkerObserver.Get())
	{
		for (auto* Model : Observer->GetVisibleMarkers(EUIMarkerSurface::Map))
		{
			MountOrUpdateMarker(Model, EUIMarkerSurface::Map, false);
		}
	}
}

void UUILevelMapWidget::PanMap(FVector2D ViewDelta)
{
	AUIMapCapture* Source = MapSource.Get();
	if (!Source || !MapUVRegion.bIsValid || ViewDelta.ContainsNaN()) return;

	const FVector2D UVScale = MapUVRegion.GetSize();
	const float Width = Source->GetMapBounds();
	const FVector Right = Source->GetCameraRightVector();
	const FVector Up = Source->GetCameraUpVector();

	WorldPanOffset += (-Right * (ViewDelta.X * UVScale.X) + Up * (ViewDelta.Y * UVScale.Y)) * Width;
	if (Source->bFollowLocalPlayer && Source->UpdateForPawn(GetOwningPlayerPawn(), WorldPanOffset, true))
	{
		if (UTextureRenderTarget2D* Texture = Source->GetOrCaptureMap())
		{
			MapImage->SetBrushResourceObject(Texture);
		}
		UpdateMapView();
	}
}

void UUILevelMapWidget::ZoomMap(double ZoomDelta)
{
	ZoomMapAt(ZoomDelta, FVector2D(0.5, 0.5));
}

void UUILevelMapWidget::ZoomMapAt(double ZoomDelta, const FVector2D& ViewAnchor)
{
	AUIMapCapture* Source = MapSource.Get();
	if (!Source || !MapUVRegion.bIsValid || !FMath::IsFinite(ZoomDelta) || FMath::IsNearlyZero(ZoomDelta)) return;

	const float OldTarget = TargetBoundsWidth;
	const float ScaleFactor = static_cast<float>(FMath::Pow(static_cast<double>(ScrollZoomStep), -ZoomDelta));
	const float NewTarget = FMath::Clamp(OldTarget * ScaleFactor, MinMapBoundsWidth, MaxMapBoundsWidth);
	if (FMath::IsNearlyEqual(OldTarget, NewTarget, 1.f)) return;

	ZoomAnchorUV = (ViewAnchor - FVector2D(0.5, 0.5)) * MapUVRegion.GetSize();
	TargetBoundsWidth = NewTarget;
}

float UUILevelMapWidget::GetCurrentMapBounds() const
{
	const AUIMapCapture* Source = MapSource.Get();
	return Source ? Source->GetMapBounds() : CurrentBoundsWidth;
}

void UUILevelMapWidget::SetMapBounds(float NewWidth)
{
	const float Clamped = FMath::Clamp(NewWidth, MinMapBoundsWidth, MaxMapBoundsWidth);
	CurrentBoundsWidth = Clamped;
	TargetBoundsWidth = Clamped;
	if (AUIMapCapture* Source = MapSource.Get())
	{
		Source->SetMapBounds(Clamped);
		Source->UpdateForPawn(GetOwningPlayerPawn(), WorldPanOffset, true);
		if (UTextureRenderTarget2D* Texture = Source->GetOrCaptureMap())
		{
			MapImage->SetBrushResourceObject(Texture);
		}
		UpdateMapView();
	}
}

void UUILevelMapWidget::ExpandMapBounds(float DeltaWidth)
{
	SetMapBounds(TargetBoundsWidth + DeltaWidth);
}

void UUILevelMapWidget::CenterOnPlayer()
{
	ZoomAnchorUV = FVector2D::ZeroVector;
	WorldPanOffset = FVector::ZeroVector;
	if (AUIMapCapture* Source = MapSource.Get())
	{
		Source->UpdateForPawn(GetOwningPlayerPawn(), WorldPanOffset, true);
		if (UTextureRenderTarget2D* Texture = Source->GetOrCaptureMap())
		{
			MapImage->SetBrushResourceObject(Texture);
		}
		UpdateMapView();
	}
}

FReply UUILevelMapWidget::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!MapUVRegion.bIsValid) return Super::NativeOnMouseWheel(Geometry, Event);

	const auto& ImageGeometry = MapImage->GetCachedGeometry();
	const FVector2D Size = ImageGeometry.GetLocalSize();
	const FVector2D LocalCursorPosition = ImageGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	if (Size.X <= 0.0 || Size.Y <= 0.0 || !FBox2d(FVector2D::ZeroVector, Size).IsInsideOrOn(LocalCursorPosition))
		return Super::NativeOnMouseWheel(Geometry, Event);

	ZoomMapAt(Event.GetWheelDelta(), LocalCursorPosition / Size);
	return FReply::Handled();
}

void UUILevelMapWidget::RequestMapPingAtCenter()
{
	RequestMapPing(FVector2D(0.5, 0.5));
}

void UUILevelMapWidget::RequestMapPing(const FVector2D& ViewPosition)
{
	const auto* Source = MapSource.Get();
	if (!Source || !MarkerCanvas || !MapUVRegion.bIsValid) return;

	const FVector2D MapUV = MapUVRegion.Min + ViewPosition * MapUVRegion.GetSize();
	const FVector WorldPosition = Source->MapUVToWorld(MapUV);
	if (LocalPing)
	{
		LocalPing->SetPosition(WorldPosition);
	}
	else
	{
		auto* TemplateModel = LocalPingTemplate.Get();
		if (!TemplateModel) TemplateModel = GetMutableDefault<UUIMarkerModel>();
		LocalPing = UUIMarkerModel::CreateRuntimeModel(this, TemplateModel, WorldPosition);
	}

	MountOrUpdateMarker(LocalPing.Get(), EUIMarkerSurface::Map, false);
	OnMapPingRequested.Broadcast(WorldPosition);
}

FReply UUILevelMapWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (MapUVRegion.bIsValid)
	{
		const auto& ImageGeometry = MapImage->GetCachedGeometry();
		const FVector2D Size = ImageGeometry.GetLocalSize();
		const FVector2D LocalCursorPosition = ImageGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
		if (Size.X > 0.0 && Size.Y > 0.0 && FBox2d(FVector2D::ZeroVector, Size).IsInsideOrOn(LocalCursorPosition))
		{
			if (Event.GetEffectingButton() == EKeys::RightMouseButton)
			{
				CenterOnPlayer();
				return FReply::Handled();
			}
			if (Event.GetEffectingButton() == EKeys::MiddleMouseButton)
			{
				RequestMapPing(LocalCursorPosition / Size);
				return FReply::Handled();
			}
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
				return FReply::Handled().CaptureMouse(TakeWidget());
		}
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}

FReply UUILevelMapWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && HasMouseCapture())
		return FReply::Handled().ReleaseMouseCapture();
	return Super::NativeOnMouseButtonUp(Geometry, Event);
}

FReply UUILevelMapWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!HasMouseCapture() || !MapUVRegion.bIsValid) return Super::NativeOnMouseMove(Geometry, Event);
	if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton)) return FReply::Handled().ReleaseMouseCapture();

	const auto& ImageGeometry = MapImage->GetCachedGeometry();
	const FVector2D Size = ImageGeometry.GetLocalSize();
	if (Size.X > 0.0 && Size.Y > 0.0)
	{
		const FVector2D Current = ImageGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
		const FVector2D Previous = ImageGeometry.AbsoluteToLocal(Event.GetLastScreenSpacePosition());
		PanMap((Current - Previous) / Size);
	}
	return FReply::Handled();
}

void UUILevelMapWidget::NativeDestruct()
{
	if (auto* Observer = MarkerObserver.Get())
	{
		Observer->OnMarkerVisible.RemoveAll(this);
		Observer->OnMarkerHidden.RemoveAll(this);
	}
	MarkerObserver.Reset();
	if (MapImage) MapImage->SetBrushResourceObject(nullptr);
	if (bSpawnedTransientCapture)
	{
		if (AUIMapCapture* TransientCapture = MapSource.Get())
		{
			TransientCapture->Destroy();
		}
	}
	bSpawnedTransientCapture = false;
	LastCaptureSerial = 0;
	MapSource.Reset();
	MapUVRegion.Init();
	LocalPing = nullptr;
	for (const auto& Pair : MountedMarkers) Pair.Value->RemoveFromParent();
	MountedMarkers.Reset();
	Super::NativeDestruct();
}

void UUILevelMapWidget::MountOrUpdateMarker(UUIMarkerModel* Model, EUIMarkerSurface Surface, bool bPresentationChanged)
{
	if (Surface != EUIMarkerSurface::Map || !MapUVRegion.bIsValid) return;
	const auto* Source = MapSource.Get();
	auto* Player = GetOwningPlayer();
	if (!Source || !Player || !IsValid(Model)) return;
	const FGuid Id = Model->GetMarkerId();
	const FVector Position = Model->GetPosition();
	const FVector2D MapUV = Source->WorldToMapUV(Position);
	const bool bOutside = !MapUVRegion.IsInsideOrOn(MapUV);
	const auto* MarkerVisibility = Model->GetVisibility(Surface);
	if (MapUV.ContainsNaN() || (bOutside && (!MarkerVisibility || !MarkerVisibility->bKeepAtEdge)))
	{
		DemountMarker(Id, Surface);
		return;
	}
	auto* MarkerClass = Model->GetWidgetClass(Surface);
	auto* MarkerWidget = MountedMarkers.FindRef(Id).Get();
	const bool bAlreadyMounted = MarkerWidget && MarkerWidget->GetClass() == MarkerClass
		&& MarkerWidget->GetOwningPlayer() == Player && MarkerWidget->GetParent() == MarkerCanvas.Get();
	UCanvasPanelSlot* CanvasSlot = nullptr;
	if (bAlreadyMounted)
	{
		if (bPresentationChanged) MarkerWidget->SetMarkerModel(Model);
		CanvasSlot = Cast<UCanvasPanelSlot>(MarkerWidget->Slot);
	}
	else
	{
		DemountMarker(Id, Surface);
		CanvasSlot = UUIMarkerWidget::Mount(MarkerCanvas.Get(), Player, Model, Surface);
		if (!CanvasSlot) return;
		MarkerWidget = CastChecked<UUIMarkerWidget>(CanvasSlot->GetContent());
		MountedMarkers.Add(Id, MarkerWidget);
		CanvasSlot->SetPosition(FVector2D::ZeroVector);
	}

	if (!bAlreadyMounted || bPresentationChanged)
	{
		const FText& Label = Model->GetLabel();
		if (!Label.IsEmptyOrWhitespace())
		{
			MarkerWidget->SetToolTipText(Label);
		}
		else if (Model == LocalPing.Get())
		{
			MarkerWidget->SetToolTipText(NSLOCTEXT("UIMap", "LocalPingTooltip", "Map ping"));
		}
		else
		{
			MarkerWidget->SetToolTipText(NSLOCTEXT("UIMap", "MarkerTooltip", "Map marker"));
		}

		const ESlateVisibility MarkerVisibilityMode = MarkerWidget->GetVisibility();
		if (MarkerVisibilityMode == ESlateVisibility::HitTestInvisible || MarkerVisibilityMode == ESlateVisibility::SelfHitTestInvisible)
		{
			MarkerWidget->SetVisibility(ESlateVisibility::Visible);
		}
	}

	if (CanvasSlot)
	{
		const FVector Direction = Model->GetMovementDirection();
		if (!Direction.IsZero())
		{
			const FVector2D MapDirection = Source->WorldToMapUV(Position + Direction) - MapUV;
			const double Angle = FMath::RadiansToDegrees(FMath::Atan2(MapDirection.X, -MapDirection.Y));
			MarkerWidget->SetIconAngle(static_cast<float>(Angle));
		}

		const FVector2D ViewPosition = (MapUV - MapUVRegion.Min) / MapUVRegion.GetSize();
		const FVector2D Anchor = bOutside ? UUIMarkerWidget::GetEdgeAnchor(ViewPosition) : ViewPosition;
		FAnchors Anchors;
		Anchors.Minimum = Anchors.Maximum = Anchor;
		CanvasSlot->SetAnchors(Anchors);
		CanvasSlot->SetAlignment(bOutside ? Anchor : FVector2D(0.5, 0.5));
	}
}

void UUILevelMapWidget::DemountMarker(FGuid Id, EUIMarkerSurface Surface)
{
	if (Surface != EUIMarkerSurface::Map) return;
	TObjectPtr<UUIMarkerWidget> Widget;
	if (MountedMarkers.RemoveAndCopyValue(Id, Widget)) Widget->RemoveFromParent();
}
