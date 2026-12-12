#include "RallyCourseActor.h"

namespace RallyCoursePrivate
{
static float ApplyInterpolation(float T, const FRallyInterpolationSettings& Settings)
{
    T = FMath::Clamp(T, 0.0f, 1.0f);
    if (!Settings.bEnabled) return T;

    const float Influence = FMath::Clamp(Settings.Influence, 0.0f, 1.0f);
    if (Influence <= KINDA_SMALL_NUMBER) return T;
    const float Start = (1.0f - Influence) * 0.5f;
    const float LocalT = FMath::Clamp((T - Start) / Influence, 0.0f, 1.0f);

    float Shaped = LocalT;
    switch (Settings.Mode)
    {
    case ERallyInterpolationMode::SmoothStep:
        Shaped = LocalT * LocalT * (3.0f - 2.0f * LocalT);
        break;
    case ERallyInterpolationMode::Cubic:
        Shaped = LocalT * LocalT * LocalT * (LocalT * (LocalT * 6.0f - 15.0f) + 10.0f);
        break;
    default:
        break;
    }
    Shaped = FMath::Lerp(LocalT, Shaped, FMath::Clamp(Settings.Strength, 0.0f, 1.0f));
    return FMath::Lerp(T, Shaped, Influence);
}

static float InterpolateValue(float A, float B, float T, const FRallyInterpolationSettings& Settings)
{
    return FMath::Lerp(A, B, ApplyInterpolation(T, Settings));
}

static float CrownOffset(const FRallyCrownSettings& Crown, float LateralNormalized, float LateralDistance)
{
    if (!Crown.bEnabled || Crown.Shape == ERallyCrownShape::Flat) return 0.0f;

    const float X = FMath::Clamp(LateralNormalized, -1.0f, 1.0f);
    const float ApexX = FMath::GetMappedRangeValueClamped(FVector2D(0.0f, 1.0f), FVector2D(-1.0f, 1.0f), Crown.ApexPosition);
    const float DistanceFromApex = FMath::Abs(X - ApexX);
    const float RoundExponent = FMath::Max(1.0f, 1.0f + Crown.Roundness * 4.0f);
    const float RoundedProfile = 1.0f - FMath::Pow(FMath::Clamp(DistanceFromApex, 0.0f, 1.0f), RoundExponent);

    float Result = 0.0f;
    switch (Crown.Shape)
    {
    case ERallyCrownShape::CenterHigh:
        Result = Crown.Height * RoundedProfile;
        break;
    case ERallyCrownShape::CenterLow:
        Result = -Crown.Height * RoundedProfile;
        break;
    case ERallyCrownShape::OneSideSlope:
        Result = Crown.Height * (1.0f - (X + 1.0f) * 0.5f);
        break;
    case ERallyCrownShape::Custom:
        Result = Crown.Height * RoundedProfile;
        break;
    default:
        break;
    }
    return Result + Crown.Slope * LateralDistance;
}

static FVector ToLocalPosition(const UProceduralMeshComponent* Mesh, const FVector& WorldPosition)
{
    return Mesh->GetComponentTransform().InverseTransformPosition(WorldPosition);
}

static FVector ToLocalNormal(const UProceduralMeshComponent* Mesh, const FVector& WorldNormal)
{
    return Mesh->GetComponentTransform().InverseTransformVectorNoScale(WorldNormal).GetSafeNormal();
}
}

ARallyCourseActor::ARallyCourseActor()
{
    PrimaryActorTick.bCanEverTick = false;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    CenterlineSpline = CreateDefaultSubobject<USplineComponent>(TEXT("CenterlineSpline"));
    CenterlineSpline->SetupAttachment(Root);
    RoadMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RoadMesh"));
    RoadMesh->SetupAttachment(Root);
    LaneMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LaneMesh"));
    LaneMesh->SetupAttachment(Root);
}

void ARallyCourseActor::RebuildCourse()
{
    if (!CourseData) return;
    CourseData->EnsureValidIds();
    RebuildSplineFromNodes();
    RebuildRoadOnly();
    RebuildLanesOnly();
}

void ARallyCourseActor::RebuildRoadOnly()
{
    RebuildSplineFromNodes();
    BuildRoadMesh();
}

void ARallyCourseActor::RebuildLanesOnly()
{
    RebuildSplineFromNodes();
    BuildLaneMesh();
}

void ARallyCourseActor::UpdateAutoTangents()
{
    if (!CourseData) return;
    for (int32 Index = 0; Index < CourseData->Nodes.Num(); ++Index)
    {
        FRallyCourseNode& Node = CourseData->Nodes[Index];
        if (!Node.bAutoTangent) continue;

        const FVector Previous = Index > 0 ? CourseData->Nodes[Index - 1].Location : Node.Location;
        const FVector Next = Index + 1 < CourseData->Nodes.Num() ? CourseData->Nodes[Index + 1].Location : Node.Location;
        FVector Tangent = (Next - Previous) * 0.5f;
        if (Tangent.IsNearlyZero() && Index + 1 < CourseData->Nodes.Num())
        {
            Tangent = CourseData->Nodes[Index + 1].Location - Node.Location;
        }
        Node.ArriveTangent = Tangent;
        Node.LeaveTangent = Tangent;
    }
}

void ARallyCourseActor::RebuildSplineFromNodes()
{
    CenterlineSpline->ClearSplinePoints(false);
    if (!CourseData) return;
    UpdateAutoTangents();
    for (const FRallyCourseNode& Node : CourseData->Nodes)
    {
        const int32 Index = CenterlineSpline->GetNumberOfSplinePoints();
        CenterlineSpline->AddSplinePoint(Node.Location, ESplineCoordinateSpace::World, false);
        CenterlineSpline->SetSplinePointType(Index, ESplinePointType::Curve, false);
        CenterlineSpline->SetTangentsAtSplinePoint(Index, Node.ArriveTangent, Node.LeaveTangent, ESplineCoordinateSpace::World, false);
    }
    CenterlineSpline->UpdateSpline();
}

FGuid ARallyCourseActor::AddNode(const FVector& WorldLocation)
{
    if (!CourseData) return FGuid();
    FRallyCourseNode Node;
    Node.Id = FGuid::NewGuid();
    Node.Location = WorldLocation;
    Node.bAutoTangent = true;
    CourseData->Nodes.Add(Node);
    if (CourseData->Nodes.Num() >= 2)
    {
        FRallyCourseSegment Segment;
        Segment.Id = FGuid::NewGuid();
        Segment.StartNodeId = CourseData->Nodes[CourseData->Nodes.Num() - 2].Id;
        Segment.EndNodeId = CourseData->Nodes.Last().Id;
        CourseData->Segments.Add(Segment);
    }
    RebuildCourse();
    return Node.Id;
}

bool ARallyCourseActor::RemoveNode(const FGuid& NodeId)
{
    if (!CourseData) return false;
    const int32 NodeIndex = CourseData->Nodes.IndexOfByPredicate([&NodeId](const FRallyCourseNode& N) { return N.Id == NodeId; });
    if (NodeIndex == INDEX_NONE) return false;
    CourseData->Nodes.RemoveAt(NodeIndex);
    CourseData->Segments.RemoveAll([&NodeId](const FRallyCourseSegment& S) { return S.StartNodeId == NodeId || S.EndNodeId == NodeId; });
    CourseData->Points.RemoveAll([this](const FRallyCoursePoint& P)
    {
        return !CourseData->Segments.ContainsByPredicate([&P](const FRallyCourseSegment& S) { return S.Id == P.SegmentId; });
    });
    RebuildCourse();
    return true;
}

FGuid ARallyCourseActor::AddPointToSegment(const FGuid& SegmentId, float Alpha)
{
    if (!CourseData) return FGuid();
    FRallyCourseSegment* Segment = CourseData->FindSegment(SegmentId);
    if (!Segment) return FGuid();
    FRallyCoursePoint Point;
    Point.Id = FGuid::NewGuid();
    Point.SegmentId = SegmentId;
    Point.Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    Point.Settings = Segment->BaseSettings;
    Point.LaneSettings = Segment->LaneSettings;
    CourseData->Points.Add(Point);
    Segment->PointIds.Add(Point.Id);
    RebuildCourse();
    return Point.Id;
}

bool ARallyCourseActor::MovePointOnSegment(const FGuid& PointId, float Alpha)
{
    if (!CourseData) return false;
    FRallyCoursePoint* Point = CourseData->FindPoint(PointId);
    if (!Point) return false;
    Point->Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    RebuildCourse();
    return true;
}

FRallyRoadSettings ARallyCourseActor::EvaluateSettings(const FRallyCourseSegment& Segment, float Alpha) const
{
    FRallyRoadSettings Result = Segment.BaseSettings;
    if (!CourseData) return Result;
    const FRallyCoursePoint* Before = nullptr;
    const FRallyCoursePoint* After = nullptr;
    for (const FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != Segment.Id) continue;
        if (Point.Alpha <= Alpha && (!Before || Point.Alpha > Before->Alpha)) Before = &Point;
        if (Point.Alpha >= Alpha && (!After || Point.Alpha < After->Alpha)) After = &Point;
    }
    if (!Before && !After) return Result;
    if (!Before) return After->Settings;
    if (!After || Before == After) return Before->Settings;

    const float T = FMath::Clamp((Alpha - Before->Alpha) / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha - Before->Alpha), 0.0f, 1.0f);
    const FRallyInterpolationSettings& WidthInterp = Before->Settings.WidthInterpolation;
    const FRallyInterpolationSettings& FrictionInterp = Before->Settings.FrictionInterpolation;
    const FRallyInterpolationSettings& RoughnessInterp = Before->Settings.RoughnessInterpolation;
    const FRallyInterpolationSettings& BankInterp = Before->Settings.BankInterpolation;
    const FRallyInterpolationSettings& CrownInterp = Before->Settings.CrownInterpolation;
    Result.Width = RallyCoursePrivate::InterpolateValue(Before->Settings.Width, After->Settings.Width, T, WidthInterp);
    Result.Friction = RallyCoursePrivate::InterpolateValue(Before->Settings.Friction, After->Settings.Friction, T, FrictionInterp);
    Result.Roughness = RallyCoursePrivate::InterpolateValue(Before->Settings.Roughness, After->Settings.Roughness, T, RoughnessInterp);
    Result.BankAngle = RallyCoursePrivate::InterpolateValue(Before->Settings.BankAngle, After->Settings.BankAngle, T, BankInterp);
    Result.Crown.Height = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Height, After->Settings.Crown.Height, T, CrownInterp);
    Result.Crown.Slope = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Slope, After->Settings.Crown.Slope, T, CrownInterp);
    Result.Crown.Roundness = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.Roundness, After->Settings.Crown.Roundness, T, CrownInterp);
    Result.Crown.ApexPosition = RallyCoursePrivate::InterpolateValue(Before->Settings.Crown.ApexPosition, After->Settings.Crown.ApexPosition, T, CrownInterp);
    Result.Crown.bEnabled = T < 0.5f ? Before->Settings.Crown.bEnabled : After->Settings.Crown.bEnabled;
    Result.Crown.Shape = T < 0.5f ? Before->Settings.Crown.Shape : After->Settings.Crown.Shape;
    Result.RoadType = T < 0.5f ? Before->Settings.RoadType : After->Settings.RoadType;
    return Result;
}

FRallyLaneSettings ARallyCourseActor::EvaluateLaneSettings(const FRallyCourseSegment& Segment, float Alpha) const
{
    FRallyLaneSettings Result = Segment.LaneSettings;
    if (!CourseData) return Result;
    const FRallyCoursePoint* Before = nullptr;
    const FRallyCoursePoint* After = nullptr;
    for (const FRallyCoursePoint& Point : CourseData->Points)
    {
        if (Point.SegmentId != Segment.Id) continue;
        if (Point.Alpha <= Alpha && (!Before || Point.Alpha > Before->Alpha)) Before = &Point;
        if (Point.Alpha >= Alpha && (!After || Point.Alpha < After->Alpha)) After = &Point;
    }
    if (!Before && !After) return Result;
    if (!Before) return After->LaneSettings;
    if (!After || Before == After) return Before->LaneSettings;
    const float T = FMath::Clamp((Alpha - Before->Alpha) / FMath::Max(KINDA_SMALL_NUMBER, After->Alpha - Before->Alpha), 0.0f, 1.0f);
    Result.LaneCount = T < 0.5f ? Before->LaneSettings.LaneCount : After->LaneSettings.LaneCount;
    Result.Type = T < 0.5f ? Before->LaneSettings.Type : After->LaneSettings.Type;
    Result.Material = T < 0.5f ? Before->LaneSettings.Material : After->LaneSettings.Material;
    Result.LateralOffset = FMath::Lerp(Before->LaneSettings.LateralOffset, After->LaneSettings.LateralOffset, T);
    Result.Width = FMath::Lerp(Before->LaneSettings.Width, After->LaneSettings.Width, T);
    Result.HeightOffset = FMath::Lerp(Before->LaneSettings.HeightOffset, After->LaneSettings.HeightOffset, T);
    Result.DashLength = FMath::Lerp(Before->LaneSettings.DashLength, After->LaneSettings.DashLength, T);
    Result.DashGap = FMath::Lerp(Before->LaneSettings.DashGap, After->LaneSettings.DashGap, T);
    return Result;
}

bool ARallyCourseActor::GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const
{
    if (!CourseData) return false;
    const FRallyCourseNode* A = CourseData->FindNode(Segment.StartNodeId);
    const FRallyCourseNode* B = CourseData->FindNode(Segment.EndNodeId);
    if (!A || !B) return false;
    const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
    OutLocation = FMath::CubicInterp(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, T);
    const FVector Derivative = FMath::CubicInterpDerivative(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, T);
    OutForward = Derivative.GetSafeNormal();
    if (OutForward.IsNearlyZero()) OutForward = (B->Location - A->Location).GetSafeNormal();
    const FVector ReferenceUp = FMath::Abs(FVector::DotProduct(OutForward, FVector::UpVector)) > 0.98f ? FVector::ForwardVector : FVector::UpVector;
    OutRight = FVector::CrossProduct(ReferenceUp, OutForward).GetSafeNormal();
    return !OutRight.IsNearlyZero();
}

void ARallyCourseActor::BuildRoadMesh()
{
    RoadMesh->ClearAllMeshSections();
    if (!CourseData) return;

    constexpr int32 CrossSectionSamples = 8;
    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    TArray<FVector> Normals;
    TArray<FVector2D> UV0;
    int32 SegmentIndex = 0;

    for (const FRallyCourseSegment& Segment : CourseData->Segments)
    {
        const int32 StartVertex = Vertices.Num();
        for (int32 i = 0; i <= Samples; ++i)
        {
            const float A = static_cast<float>(i) / Samples;
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, A, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, A);
            const float HalfWidth = Settings.Width * 0.5f;
            const float BankRadians = FMath::DegreesToRadians(Settings.BankAngle);
            const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
            const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();

            for (int32 CrossIndex = 0; CrossIndex <= CrossSectionSamples; ++CrossIndex)
            {
                const float LateralNormalized = static_cast<float>(CrossIndex) / CrossSectionSamples * 2.0f - 1.0f;
                const float LateralDistance = LateralNormalized * HalfWidth;
                const float Crown = RallyCoursePrivate::CrownOffset(Settings.Crown, LateralNormalized, LateralDistance);
                const float NoiseInput = static_cast<float>(SegmentIndex) * 37.0f + A * 17.0f + LateralNormalized * 3.0f;
                const float Roughness = FMath::PerlinNoise1D(NoiseInput) * Settings.Roughness * 10.0f;
                const FVector WorldVertex = Location + BankedRight * LateralDistance + SurfaceUp * (Crown + Roughness);
                Vertices.Add(RallyCoursePrivate::ToLocalPosition(RoadMesh, WorldVertex));
                Normals.Add(RallyCoursePrivate::ToLocalNormal(RoadMesh, SurfaceUp));
                UV0.Add(FVector2D(A, static_cast<float>(CrossIndex) / CrossSectionSamples));
            }

            if (i > 0)
            {
                const int32 PreviousRow = StartVertex + (i - 1) * (CrossSectionSamples + 1);
                const int32 CurrentRow = StartVertex + i * (CrossSectionSamples + 1);
                for (int32 CrossIndex = 0; CrossIndex < CrossSectionSamples; ++CrossIndex)
                {
                    const int32 V0 = PreviousRow + CrossIndex;
                    const int32 V1 = PreviousRow + CrossIndex + 1;
                    const int32 V2 = CurrentRow + CrossIndex;
                    const int32 V3 = CurrentRow + CrossIndex + 1;
                    Indices.Append({ V0, V1, V2, V1, V3, V2 });
                }
            }
        }
        ++SegmentIndex;
    }
    if (Vertices.Num() > 0) RoadMesh->CreateMeshSection(0, Vertices, Indices, Normals, UV0, {}, {}, true);
}

void ARallyCourseActor::BuildLaneMesh()
{
    LaneMesh->ClearAllMeshSections();
    if (!CourseData) return;

    const int32 Samples = FMath::Max(1, SamplesPerSegment);
    float DistanceBeforeSegment = 0.0f;
    int32 SectionIndex = 0;

    for (const FRallyCourseSegment& Segment : CourseData->Segments)
    {
        const FRallyCourseNode* StartNode = CourseData->FindNode(Segment.StartNodeId);
        const FRallyCourseNode* EndNode = CourseData->FindNode(Segment.EndNodeId);
        const float SegmentLength = StartNode && EndNode ? FVector::Distance(StartNode->Location, EndNode->Location) : 0.0f;

        const int32 MaxLaneLines = 32;
        for (int32 DoublePass = 0; DoublePass < 2; ++DoublePass)
        {
            for (int32 LineIndex = 0; LineIndex < MaxLaneLines; ++LineIndex)
            {
                TArray<FVector> Vertices;
                TArray<int32> Indices;
                TArray<FVector> Normals;
                TArray<FVector2D> UV0;
                bool bHasAnySample = false;
                int32 PreviousVertex = INDEX_NONE;
                bool bPreviousActive = false;
                UMaterialInterface* SectionMaterial = nullptr;

                for (int32 i = 0; i <= Samples; ++i)
                {
                    const float A = static_cast<float>(i) / Samples;
                    const FRallyLaneSettings LaneSettings = EvaluateLaneSettings(Segment, A);
                    const int32 LaneCount = FMath::Clamp(LaneSettings.LaneCount, 1, MaxLaneLines + 1);
                    const int32 LineCount = LaneCount > 1 ? LaneCount - 1 : 1;
                    if (LineIndex >= LineCount) break;
                    if (DoublePass == 1 && LaneSettings.Type != ERallyLaneType::Double) break;

                    FVector Location, Forward, Right;
                    if (!GetSegmentFrame(Segment, A, Location, Forward, Right)) continue;
                    const FRallyRoadSettings RoadSettings = EvaluateSettings(Segment, A);
                    const float HalfRoadWidth = RoadSettings.Width * 0.5f;
                    const float LineNormalized = LaneCount > 1
                        ? (-1.0f + 2.0f * static_cast<float>(LineIndex + 1) / LaneCount)
                        : 0.0f;
                    const float DoubleOffset = LaneSettings.Type == ERallyLaneType::Double
                        ? (DoublePass == 0 ? -1.0f : 1.0f) * LaneSettings.Width * 1.5f
                        : 0.0f;
                    const float CenterOffset = LineNormalized * HalfRoadWidth + LaneSettings.LateralOffset + DoubleOffset;
                    const float BankRadians = FMath::DegreesToRadians(RoadSettings.BankAngle);
                    const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right).GetSafeNormal();
                    const FVector SurfaceUp = FVector::CrossProduct(Forward, BankedRight).GetSafeNormal();
                    const float Crown = RallyCoursePrivate::CrownOffset(RoadSettings.Crown, LineNormalized, CenterOffset);
                    const FVector Center = Location + BankedRight * CenterOffset + SurfaceUp * (Crown + LaneSettings.HeightOffset);
                    const float HalfLineWidth = LaneSettings.Width * 0.5f;
                    const bool bDashed = LaneSettings.Type == ERallyLaneType::Dashed;
                    const float PatternLength = FMath::Max(1.0f, LaneSettings.DashLength + LaneSettings.DashGap);
                    const float Distance = DistanceBeforeSegment + A * SegmentLength;
                    const bool bPatternActive = !bDashed || FMath::Fmod(FMath::Max(0.0f, Distance), PatternLength) < LaneSettings.DashLength;
                    const FVector Left = Center - BankedRight * HalfLineWidth;
                    const FVector RightVertex = Center + BankedRight * HalfLineWidth;
                    const int32 CurrentVertex = Vertices.Num();
                    Vertices.Append({ RallyCoursePrivate::ToLocalPosition(LaneMesh, Left), RallyCoursePrivate::ToLocalPosition(LaneMesh, RightVertex) });
                    Normals.Append({ RallyCoursePrivate::ToLocalNormal(LaneMesh, SurfaceUp), RallyCoursePrivate::ToLocalNormal(LaneMesh, SurfaceUp) });
                    UV0.Append({ FVector2D(Distance, 0.0f), FVector2D(Distance, 1.0f) });
                    SectionMaterial = LaneSettings.Material;
                    bHasAnySample = true;
                    if (bPatternActive && bPreviousActive && PreviousVertex != INDEX_NONE)
                    {
                        Indices.Append({ PreviousVertex, PreviousVertex + 1, CurrentVertex, PreviousVertex + 1, CurrentVertex + 1, CurrentVertex });
                    }
                    PreviousVertex = CurrentVertex;
                    bPreviousActive = bPatternActive;
                }

                if (bHasAnySample && Vertices.Num() > 0)
                {
                    LaneMesh->CreateMeshSection(SectionIndex, Vertices, Indices, Normals, UV0, {}, {}, true);
                    LaneMesh->SetMaterial(SectionIndex, SectionMaterial);
                    ++SectionIndex;
                }
            }
        }
        DistanceBeforeSegment += SegmentLength;
    }
}

#if WITH_EDITOR
void ARallyCourseActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    Super::PostEditChangeProperty(PropertyChangedEvent);
    RebuildCourse();
}
#endif
