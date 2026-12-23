#include "WRHose.h"

#include "WagonRoutingModule.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 SegmentCount = 32;
	constexpr float HoseDiameter = 70.f;
	constexpr float DrawDistance = 25000.f;

	/** Hauteur de l'embout, du toit du wagon au départ du tuyau. */
	constexpr float NozzleHeight = 100.f;
	/** Pareil pour la hotte. */
	constexpr float HoodHeight = 105.f;
	/** L'embout arrive au-dessus du toit à cette hauteur, puis descend. */
	constexpr float HoverHeight = 100.f;

	const FLinearColor OrangePaint(0.80f, 0.18f, 0.02f);
	const FLinearColor DarkPaint(0.03f, 0.03f, 0.035f);
	const FLinearColor SteelPaint(0.13f, 0.12f, 0.125f);

	constexpr float ExtendTime = 3.2f;
	constexpr float PlugTime = 1.f;
	constexpr float UrgentFactor = 4.f;

	template <typename T>
	T* LoadFirst(std::initializer_list<const TCHAR*> Paths)
	{
		for (const TCHAR* Path : Paths)
		{
			if (T* Asset = LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Asset;
			}
			UE_LOG(LogWagonRouting, Warning, TEXT("Tuyau : %s est absent du jeu"), Path);
		}
		return nullptr;
	}
}

AWRHose::AWRHose()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMeshComponent* AWRHose::AddPart(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCullDistance(DrawDistance);
	Part->SetStaticMesh(Mesh);
	if (Material)
	{
		Part->SetMaterial(0, Material);
	}
	Part->SetupAttachment(RootComponent);
	Part->RegisterComponent();
	return Part;
}

UMaterialInterface* AWRHose::MakePaint(const FLinearColor& Color)
{
	UMaterialInterface* Base = LoadFirst<UMaterialInterface>({ TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial") });
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	return Material;
}

void AWRHose::SetupPipe(const FVector& InAnchor, const FVector& InTowardsTrack)
{
	Anchor = InAnchor;
	TowardsTrack = InTowardsTrack;
	Roof = Anchor + TowardsTrack * 300.f;
	// Au repos, l'embout attend juste à côté du socle, au-dessus du bord du bac.
	Rest = Anchor + TowardsTrack * 110.f + FVector::UpVector * 70.f;

	UStaticMesh* Cylinder = LoadFirst<UStaticMesh>({
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
		TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Mesh/SM_Pipe_Static.SM_Pipe_Static") });
	if (!Cylinder)
	{
		return;
	}
	UMaterialInterface* HoseMaterial = LoadFirst<UMaterialInterface>({
		TEXT("/Game/FactoryGame/Buildable/Factory/TruckStation/Texture/MI_FluidStation_Hose.MI_FluidStation_Hose"),
		TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Material/MI_Pipe_Static.MI_Pipe_Static") });
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		Segments.Add(AddPart(Cylinder, HoseMaterial));
	}
	UMaterialInterface* Orange = MakePaint(OrangePaint);
	UMaterialInterface* Dark = MakePaint(DarkPaint);
	for (UMaterialInterface* Material : { Orange, Dark, Orange, Dark })
	{
		Fittings.Add(AddPart(Cylinder, Material));
	}
	UpdateShape(false);
}

void AWRHose::SetupDuct(const FVector& InAnchor, const FVector& InTowardsTrack, const FVector2D& RoofSize)
{
	bDuct = true;
	Anchor = InAnchor;
	TowardsTrack = InTowardsTrack;
	Roof = Anchor + TowardsTrack * 300.f;
	// On laisse voir le bord du toit : un train arrêté un peu de travers ne se remarque pas.
	HoodSize = RoofSize * FVector2D(0.9, 0.85);
	// Au repos, la hotte est à plat sur le bac, comme un couvercle, et cache la sortie de la gaine.
	Rest = Anchor - TowardsTrack * (HoodSize.Y * 0.5 - 40.0) + FVector::UpVector * 5.f;

	UStaticMesh* Cube = LoadFirst<UStaticMesh>({ TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder") });
	if (!Cube)
	{
		return;
	}
	UMaterialInterface* Orange = MakePaint(OrangePaint);
	UMaterialInterface* Dark = MakePaint(DarkPaint);
	UMaterialInterface* Steel = MakePaint(SteelPaint);
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		Segments.Add(AddPart(Cube, Index % 2 ? Steel : Dark));
	}
	for (UMaterialInterface* Material : { Orange, Dark, Orange, Steel, Dark })
	{
		Fittings.Add(AddPart(Cube, Material));
	}
	UpdateShape(false);
}

void AWRHose::SetTarget(const FVector& InRoof)
{
	if (IsAtRest())
	{
		Roof = InRoof;
	}
}

void AWRHose::Advance(float DeltaTime, bool bPlug, bool bToWagon, bool bUrgent)
{
	if (bPlug)
	{
		Extend = FMath::Min(1.f, Extend + DeltaTime / ExtendTime);
		if (Extend > 0.9f)
		{
			Down = FMath::Min(1.f, Down + DeltaTime / PlugTime);
		}
	}
	else
	{
		if (IsAtRest())
		{
			return;
		}
		const float Step = DeltaTime * (bUrgent ? UrgentFactor : 1.f);
		Down = FMath::Max(0.f, Down - Step / PlugTime);
		if (Down < 0.3f)
		{
			Extend = FMath::Max(0.f, Extend - Step / ExtendTime);
		}
	}
	FlowTime = Down >= 1.f ? FlowTime + DeltaTime : 0.f;
	UpdateShape(bToWagon);
}

void AWRHose::Stretch(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Diameter)
{
	const UStaticMesh* Mesh = Part->GetStaticMesh();
	const FVector Delta = To - From;
	const double Length = Delta.Size();
	if (!Mesh || Length < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Size = Box.GetSize().ComponentMax(FVector(1.0));
	// L'axe du modèle est son côté le plus long ; Z pour le cylindre du moteur, qui est aussi large que haut.
	const int32 Axis = Size.X > Size.Z * 1.01 && Size.X >= Size.Y ? 0 : Size.Y > Size.Z * 1.01 ? 1 : 2;
	FVector AxisVector = FVector::ZeroVector;
	AxisVector[Axis] = 1.0;
	FVector Scale;
	for (int32 I = 0; I < 3; ++I)
	{
		Scale[I] = (I == Axis ? Length : Diameter) / Size[I];
	}
	const FQuat Rotation = FQuat::FindBetweenNormals(AxisVector, Delta / Length);
	const FVector Location = (From + To) * 0.5 - Rotation.RotateVector(Box.GetCenter() * Scale);
	Part->SetWorldTransform(FTransform(Rotation, Location, Scale));
}

void AWRHose::StretchBlock(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Length, float Thickness) const
{
	const UStaticMesh* Mesh = Part->GetStaticMesh();
	const FVector Delta = To - From;
	const double Height = Delta.Size();
	if (!Mesh || Height < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Scale = FVector(Length, Thickness, Height) / Box.GetSize().ComponentMax(FVector(1.0));
	const FVector Along = FVector::UpVector ^ TowardsTrack;
	const FQuat Rotation = FRotationMatrix::MakeFromXZ(Along, Delta / Height).ToQuat();
	Part->SetWorldTransform(FTransform(Rotation, (From + To) * 0.5 - Rotation.RotateVector(Box.GetCenter() * Scale), Scale));
}

void AWRHose::UpdateFittings(const FVector& Tip)
{
	const FVector Up = FVector::UpVector;
	if (bDuct)
	{
		const float L = HoodSize.X;
		const float W = HoodSize.Y;
		StretchBlock(Fittings[0], Anchor - Up * 20.f, Anchor + Up * 4.f, L * 0.95f, W * 0.42f);
		StretchBlock(Fittings[1], Tip, Tip + Up * 12.f, L, W);
		StretchBlock(Fittings[2], Tip + Up * 10.f, Tip + Up * 45.f, L * 0.985f, W * 0.94f);
		StretchBlock(Fittings[3], Tip + Up * 45.f, Tip + Up * 80.f, L * 0.95f, W * 0.72f);
		StretchBlock(Fittings[4], Tip + Up * 80.f, Tip + Up * (HoodHeight + 5.f), L * 0.9f, W * 0.45f);
		return;
	}
	Stretch(Fittings[0], Anchor - Up * 20.f, Anchor + Up * 35.f, 140.f);
	Stretch(Fittings[1], Tip, Tip + Up * 20.f, 170.f);
	Stretch(Fittings[2], Tip + Up * 15.f, Tip + Up * 50.f, 150.f);
	Stretch(Fittings[3], Tip + Up * 45.f, Tip + Up * (NozzleHeight + 5.f), 110.f);
}

void AWRHose::UpdateShape(bool bToWagon)
{
	if (Segments.Num() == 0)
	{
		return;
	}
	const FVector Up = FVector::UpVector;
	const float K = FMath::SmoothStep(0.f, 1.f, Extend);
	const float D = FMath::SmoothStep(0.f, 1.f, Down);

	const FVector Hover = Roof + Up * HoverHeight;
	const float Hop = FMath::Sin(K * UE_PI) * (bDuct ? 110.f : 50.f);
	const FVector Tip = FMath::Lerp(Rest, Hover, static_cast<double>(K)) + Up * (Hop - D * HoverHeight);
	const FVector Outlet = Tip + Up * (bDuct ? HoodHeight : NozzleHeight);
	UpdateFittings(Tip);

	// Repliée, la gaine tient dans le bac.
	const bool bShowSegments = !bDuct || K > 0.03f;
	for (UStaticMeshComponent* Segment : Segments)
	{
		Segment->SetVisibility(bShowSegments);
	}
	if (!bShowSegments)
	{
		return;
	}

	// L'arche suit la distance à franchir, sans monter jusqu'à la grue.
	const double Rise = FMath::Clamp(FVector::Dist(Anchor, Outlet) * 0.25, 90.0, 250.0);
	const FVector C1 = Anchor + Up * Rise + TowardsTrack * (K * 30.0);
	const FVector C2 = Outlet + Up * Rise;
	auto Point = [&](float T)
	{
		const double S = 1.0 - T;
		return Anchor * (S * S * S) + C1 * (3.0 * S * S * T) + C2 * (3.0 * S * T * T) + Outlet * (static_cast<double>(T) * T * T);
	};

	// Deux tailles alternées donnent les anneaux ou les plis. Quand le contenu passe, un renflement parcourt le tout.
	const float FlowSign = bToWagon ? -1.f : 1.f;
	FVector Previous = Point(0.f);
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const FVector Next = Point(static_cast<float>(Index + 1) / SegmentCount);
		const bool bRidge = Index % 2 != 0;
		float Bulge = 1.f;
		if (FlowTime > 0.f)
		{
			const float Wave = FMath::Max(0.f, FMath::Sin(static_cast<float>(Index) / SegmentCount * 10.f + FlowSign * FlowTime * 4.2f));
			Bulge += 0.35f * FMath::Pow(Wave, 4.f);
		}
		// Un léger recouvrement évite les fentes dans les courbes.
		const FVector Overlap = (Next - Previous) * 0.2;
		if (bDuct)
		{
			StretchBlock(Segments[Index], Previous - Overlap, Next + Overlap, HoodSize.X * (bRidge ? 0.88f : 0.85f), HoodSize.Y * (bRidge ? 0.36f : 0.29f) * Bulge);
		}
		else
		{
			Stretch(Segments[Index], Previous - Overlap, Next + Overlap, HoseDiameter * (bRidge ? 1.1f : 1.f) * Bulge);
		}
		Previous = Next;
	}
}
