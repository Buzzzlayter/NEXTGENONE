#include "Gameplay/Player/NextgenonePlayerController.h"

#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Gameplay/Space/NGCelestialBody.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"
#include "Gameplay/Space/NGSolarMapSettings.h"
#include "Gameplay/Space/NGSolarSystemGenerator.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

namespace
{
	const FLinearColor Night(0.003f, 0.008f, 0.022f);
	const FLinearColor Cyan(0.12f, 0.88f, 1.f);
	const FLinearColor Gold(1.f, 0.58f, 0.19f);
	const FLinearColor Muted(0.4f, 0.61f, 0.78f);
	const FVector2D Origin(390, 343);
	const FBox2D JumpButton(FVector2D(810, 543), FVector2D(1070, 596));

	struct FMapBody
	{
		TWeakObjectPtr<AActor> Actor;
		FString Label;
		int32 Tile;
	};

	FVector2D ProjectBody(const FVector& Delta)
	{
		const FVector2D XY(Delta.X, -Delta.Y);
		return Origin + XY.GetSafeNormal() * FMath::Min(277.0, 60.0 * FMath::Loge(1.0 + XY.Size() / 120000.0));
	}

	class SNGSolarChart final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNGSolarChart) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, ANextgenonePlayerController* Owner, FVector SystemCenter)
		{
			Controller = Owner;
			Center = SystemCenter;
			Owner->OnJumpResult.AddSP(this, &SNGSolarChart::JumpFinished);
			SetClipping(EWidgetClipping::ClipToBounds);
			ForceVolatile(true);
			FString AssetPath;
			if (NGSolarMap::ReadSetting(TEXT("Atlas"), AssetPath))
				Atlas.Reset(LoadObject<UTexture2D>(nullptr, *AssetPath));
			for (int32 Index = 0; Index < 9; ++Index)
			{
				FSlateBrush& Brush = Tiles.AddDefaulted_GetRef();
				Brush.DrawAs = ESlateBrushDrawType::Image;
				Brush.SetResourceObject(Atlas.Get());
				const FVector2D UV(Index % 3, Index / 3);
				Brush.SetUVRegion(FBox2D((UV + FVector2D(0.012)) / 3, (UV + FVector2D(0.988)) / 3));
			}
			Refresh();
		}

		void Refresh()
		{
			Planets.Reset();
			Ports.Reset();
			if (!Controller.IsValid()) return;
			UWorld* World = Controller->GetWorld();
			static const TMap<FName, int32> Icons = {
				{TEXT("Sun"), 0}, {TEXT("Ocean"), 1}, {TEXT("Dunes"), 2}, {TEXT("Ice"), 3},
				{TEXT("Selene"), 6}, {TEXT("Giant"), 7}, {TEXT("Lava"), 8}
			};
			for (TActorIterator<ANGCelestialBody> It(World); It; ++It)
			{
				const FName Id = It->GetPlanetId();
				const FString Name = Id.ToString();
				if (Name.Contains(TEXT("_Moon_"))) continue;
				const int32* Tile = Icons.Find(Id);
				Planets.Add(FMapBody{*It, Id == TEXT("Sun") ? TEXT("Солнце") : Name, Tile ? *Tile : 6});
			}
			for (TActorIterator<ANGPlayableAsteroid> It(World); It; ++It)
				Ports.Add(FMapBody{*It, FString(), 4});
			Ports.Sort([](const FMapBody& A, const FMapBody& B)
			{
				return A.Actor->GetActorLocation().X < B.Actor->GetActorLocation().X;
			});
			for (int32 I = 0; I < Ports.Num(); ++I)
			{
				Ports[I].Label = FString::Printf(TEXT("Астероид  %02d"), I + 1);
				Ports[I].Tile = 4 + I % 2;
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1100, 680); }

		virtual void Tick(const FGeometry& Geometry, double Time, float Delta) override
		{
			if (Time >= NextRefresh)
			{
				Refresh();
				NextRefresh = Time + 1.0;
			}
		}

		bool IsHere(const AActor* Port) const
		{
			const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr;
			return Pawn && Port && FVector::Dist(Pawn->GetActorLocation(), Port->GetActorLocation())
				<= CastChecked<ANGPlayableAsteroid>(Port)->GetExclusionRadius();
		}

		void JumpFinished(bool bLanded)
		{
			bPending = false;
			Status = bLanded ? TEXT("Переход завершён") : TEXT("Посадка недоступна");
			Selected.Reset();
		}

		FBox2D Row(int32 Index) const
		{
			const double Y = 140 + Index * FMath::Min(80.0, 370.0 / FMath::Max(1, Ports.Num()));
			return FBox2D(FVector2D(810, Y), FVector2D(1070, Y + FMath::Min(72.0, 360.0 / FMath::Max(1, Ports.Num()))));
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !Controller.IsValid() || bPending)
				return FReply::Handled();
			const FVector2D Cursor = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
			if (JumpButton.IsInside(Cursor) && Selected.IsValid() && !IsHere(Selected.Get()))
			{
				bPending = true;
				Status = TEXT("Переход…");
				Controller->ServerJumpToAsteroid(FVector_NetQuantize(Selected->GetActorLocation()));
				return FReply::Handled();
			}
			double Best = 25.0;
			for (int32 I = 0; I < Ports.Num(); ++I)
			{
				AActor* Port = Ports[I].Actor.Get();
				if (!Port) continue;
				const double Distance = FVector2D::Distance(Cursor, ProjectBody(Port->GetActorLocation() - Center));
				if (Row(I).IsInside(Cursor) || Distance < Best)
				{
					Best = Distance;
					Selected = Port;
					Status = IsHere(Port) ? TEXT("Вы уже здесь") : TEXT("Маршрут выбран");
				}
			}
			return FReply::Handled();
		}

		virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override;

	private:
		TWeakObjectPtr<ANextgenonePlayerController> Controller;
		TStrongObjectPtr<UTexture2D> Atlas;
		TArray<FSlateBrush> Tiles;
		TArray<FMapBody> Planets;
		TArray<FMapBody> Ports;
		TWeakObjectPtr<AActor> Selected;
		FVector Center;
		double NextRefresh = 0;
		bool bPending = false;
		FString Status = TEXT("Выберите астероид");
	};

	int32 SNGSolarChart::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const
	{
		const auto Box = [&](FVector2D Pos, FVector2D Size, FLinearColor Color, int32 Tile = -1)
		{
			const FSlateBrush* Brush = Tile >= 0 && Atlas.IsValid() ? &Tiles[Tile] : FCoreStyle::Get().GetBrush("WhiteBrush");
			FSlateDrawElement::MakeBox(Out, ++Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Brush, ESlateDrawEffect::None, Color);
		};
		const auto Label = [&](FVector2D Pos, const FString& Value, int32 Size, FLinearColor Color)
		{
			FSlateDrawElement::MakeText(Out, ++Layer, Geo.ToPaintGeometry(FVector2D(280, 35), FSlateLayoutTransform(Pos)),
				Value, FCoreStyle::GetDefaultFontStyle("Bold", Size), ESlateDrawEffect::None, Color);
		};
		const auto Line = [&](const TArray<FVector2D>& Points, FLinearColor Color, float Thickness = 1.f)
		{
			FSlateDrawElement::MakeLines(Out, ++Layer, Geo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
		};
		const auto Ring = [&](FVector2D Pos, double Radius, FLinearColor Color)
		{
			TArray<FVector2D> Points;
			for (int32 I = 0; I <= 80; ++I)
			{
				const double A = I * UE_DOUBLE_PI / 40;
				Points.Add(Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
			}
			Line(Points, Color);
		};

		Box({0, 0}, {1100, 680}, Night);
		const FLinearColor Grid(0.034f, 0.079f, 0.128f);
		FRandomStream Stars(998);
		for (int32 I = 0; I < 195; ++I)
			Box({Stars.FRand() * 780, Stars.FRand() * 680}, FVector2D(1.5), I % 6 ? Grid : Muted);
		for (int32 R = 55; R <= 275; R += 55) Ring(Origin, R, Grid);
		Line({{60, 343}, {720, 343}}, Grid);
		Line({{390, 58}, {390, 628}}, Grid);
		Label({28, 19}, TEXT("СОЛНЕЧНАЯ СИСТЕМА"), 18, FLinearColor::White);
		Label({29, 650}, TEXT("ВИД СВЕРХУ    /    СЖАТЫЙ МАСШТАБ"), 10, Muted);

		const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr;
		const FVector2D Player = Pawn ? ProjectBody(Pawn->GetActorLocation() - Center) : Origin;
		if (Pawn && Selected.IsValid())
			Line({Player, ProjectBody(Selected->GetActorLocation() - Center)}, Gold, 2.f);

		for (const FMapBody& Body : Planets)
		{
			if (!Body.Actor.IsValid()) continue;
			const FVector2D Anchor = ProjectBody(Body.Actor->GetActorLocation() - Center);
			FVector2D Pos = Anchor;
			const bool bNearPort = Ports.ContainsByPredicate([&](const FMapBody& Port)
			{
				return Port.Actor.IsValid() && FVector2D::Distance(Anchor, ProjectBody(Port.Actor->GetActorLocation() - Center)) < 70;
			});
			if (bNearPort)
			{
				const FVector2D Offset = Anchor - Origin;
				Pos += FMath::Abs(Offset.Y) > 160 ? FVector2D(0, FMath::Sign(Offset.Y) * 55)
					: FVector2D(Offset.X < 0 ? -94 : 94, -15);
				Pos.X = FMath::Clamp(Pos.X, 42.0, 715.0);
				Pos.Y = FMath::Clamp(Pos.Y, 83.0, 580.0);
				Line({Anchor, Pos}, Muted);
				Box(Anchor - FVector2D(2), FVector2D(4), Muted);
			}
			const double R = Body.Tile == 0 ? 34 : Body.Tile == 7 ? 27 : 21;
			Box(Pos - FVector2D(R), FVector2D(R * 2), FLinearColor::White, Body.Tile);
			Label(Pos + FVector2D(-19, R + 1), Body.Label, 11, Body.Tile == 0 ? Gold : FLinearColor::White);
		}

		Box({780, 0}, {320, 680}, {0.008f, 0.022f, 0.047f});
		Box({780, 0}, {1, 680}, Grid);
		Label({810, 79}, TEXT("ТЕЛЕПОРТЫ"), 18, Cyan);
		for (int32 I = 0; I < Ports.Num(); ++I)
		{
			const FMapBody& Body = Ports[I];
			const AActor* Port = Body.Actor.Get();
			if (!Port) continue;
			const FVector2D Pos = ProjectBody(Port->GetActorLocation() - Center);
			const bool bActive = Port == Selected.Get();
			const bool bHere = IsHere(Port);
			const FLinearColor Accent = bHere ? Cyan : bActive ? Gold : Muted;
			Ring(Pos, 19, Accent);
			Box(Pos - FVector2D(14), FVector2D(28), FLinearColor::White, Body.Tile);
			Label(Pos + FVector2D(-8, -39), FString::Printf(TEXT("%02d"), I + 1), 10, Accent);
			const FBox2D Bounds = Row(I);
			Box(Bounds.Min, Bounds.GetSize(), bActive ? Grid : FLinearColor(0.013f, 0.037f, 0.069f));
			Box(Bounds.Min, {3, Bounds.GetSize().Y}, Accent);
			Box(Bounds.Min + FVector2D(13, 13), FVector2D(44), FLinearColor::White, Body.Tile);
			Label(Bounds.Min + FVector2D(70, 11), Body.Label, 14, FLinearColor::White);
			if (Pawn)
			{
				const double Km = FVector::Dist(Pawn->GetActorLocation(), Port->GetActorLocation()) / 100000;
				Label(Bounds.Min + FVector2D(70, 39), bHere ? FString(TEXT("ВЫ ЗДЕСЬ")) : FString::Printf(TEXT("%.2f км"), Km), 11, Accent);
			}
		}
		if (Pawn)
		{
			Ring(Player, 23, Cyan);
			Line({Player, Player + FVector2D(0, 35), Player + FVector2D(16, 48)}, Cyan, 2);
			Label(Player + FVector2D(20, 39), TEXT("ВЫ"), 13, Cyan);
			Box(Player - FVector2D(4), FVector2D(8), Cyan);
		}
		const bool bReady = Selected.IsValid() && !IsHere(Selected.Get()) && !bPending && Pawn;
		Box(JumpButton.Min, JumpButton.GetSize(), bReady ? Cyan : Grid);
		Label({858, 556}, TEXT("ПЕРЕМЕСТИТЬСЯ"), 14, bReady ? Night : Muted);
		Label({810, 614}, Status, 12, Muted);
		return Layer;
	}
}

TSharedRef<SWidget> ANextgenonePlayerController::ExtendMap(APlayerController* Owner, TSharedRef<SWidget> LocalMap)
{
	auto* LocalController = Cast<ANextgenonePlayerController>(Owner);
	if (!LocalController) return LocalMap;
	TActorIterator<ANGSolarSystemGenerator> System(LocalController->GetWorld());
	if (!System) return LocalMap;

	TSharedPtr<SWidgetSwitcher> Views;
	TSharedRef<SWidget> Chart = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Night).Padding(0)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[SNew(SNGSolarChart, LocalController, System->GetActorLocation())]
		];
	SAssignNew(Views, SWidgetSwitcher)
		+ SWidgetSwitcher::Slot()[Chart]
		+ SWidgetSwitcher::Slot()[LocalMap];
	return SNew(SOverlay)
		+ SOverlay::Slot()[Views.ToSharedRef()]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(14)
		[
			SNew(SButton).ContentPadding(FMargin(18, 8))
			.Text_Lambda([Views]()
			{
				return FText::FromString(Views->GetActiveWidgetIndex() == 0 ? TEXT("Локальная карта") : TEXT("Система и телепорты"));
			})
			.OnClicked_Lambda([Views]()
			{
				Views->SetActiveWidgetIndex(1 - Views->GetActiveWidgetIndex());
				return FReply::Handled();
			})
		];
}
