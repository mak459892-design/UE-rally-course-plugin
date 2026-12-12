#include "RallyCourseActor.h"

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

void ARallyCourseActor::RebuildSplineFromNodes()
{
    CenterlineSpline->ClearSplinePoints(false);
    if (!CourseData) return;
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
    if (CourseData->Nodes.Num() > 0)
    {
        const FVector Direction = (WorldLocation - CourseData->Nodes.Last().Location).GetSafeNormal();
        Node.ArriveTangent = Direction * 100.0f;
        Node.LeaveTangent = Direction * 100.0f;
    }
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
    Result.Width = FMath::Lerp(Before->Settings.Width, After->Settings.Width, T);
    Result.Friction = FMath::Lerp(Before->Settings.Friction, After->Settings.Friction, T);
    Result.Roughness = FMath::Lerp(Before->Settings.Roughness, After->Settings.Roughness, T);
    Result.BankAngle = FMath::Lerp(Before->Settings.BankAngle, After->Settings.BankAngle, T);
    Result.Crown.Height = FMath::Lerp(Before->Settings.Crown.Height, After->Settings.Crown.Height, T);
    Result.Crown.Slope = FMath::Lerp(Before->Settings.Crown.Slope, After->Settings.Crown.Slope, T);
    Result.Crown.Roundness = FMath::Lerp(Before->Settings.Crown.Roundness, After->Settings.Crown.Roundness, T);
    Result.Crown.ApexPosition = FMath::Lerp(Before->Settings.Crown.ApexPosition, After->Settings.Crown.ApexPosition, T);
    return Result;
}

bool ARallyCourseActor::GetSegmentFrame(const FRallyCourseSegment& Segment, float Alpha, FVector& OutLocation, FVector& OutForward, FVector& OutRight) const
{
    if (!CourseData) return false;
    const FRallyCourseNode* A = CourseData->FindNode(Segment.StartNodeId);
    const FRallyCourseNode* B = CourseData->FindNode(Segment.EndNodeId);
    if (!A || !B) return false;
    OutLocation = FMath::CubicInterp(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, FMath::Clamp(Alpha, 0.0f, 1.0f));
    const FVector Derivative = FMath::CubicInterpDerivative(A->Location, A->LeaveTangent, B->Location, B->ArriveTangent, FMath::Clamp(Alpha, 0.0f, 1.0f));
    OutForward = Derivative.GetSafeNormal();
    OutRight = FVector::CrossProduct(FVector::UpVector, OutForward).GetSafeNormal();
    return !OutRight.IsNearlyZero();
}

void ARallyCourseActor::BuildRoadMesh()
{
    RoadMesh->ClearAllMeshSections();
    if (!CourseData) return;
    TArray<FVector> Vertices; TArray<int32> Indices; TArray<FVector> Normals; TArray<FVector2D> UV0;
    for (const FRallyCourseSegment& Segment : CourseData->Segments)
    {
        const int32 StartVertex = Vertices.Num();
        for (int32 i = 0; i <= SamplesPerSegment; ++i)
        {
            const float A = static_cast<float>(i) / SamplesPerSegment;
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, A, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, A);
            const float HalfWidth = Settings.Width * 0.5f;
            const float BankRadians = FMath::DegreesToRadians(Settings.BankAngle);
            const FVector BankedRight = FQuat(Forward, BankRadians).RotateVector(Right);
            Vertices.Add(Location - BankedRight * HalfWidth);
            Vertices.Add(Location + BankedRight * HalfWidth);
            Normals.Add(FVector::UpVector); Normals.Add(FVector::UpVector);
            UV0.Add(FVector2D(A, 0.0f)); UV0.Add(FVector2D(A, 1.0f));
            if (i > 0)
            {
                const int32 V = StartVertex + (i - 1) * 2;
                Indices.Append({ V, V + 1, V + 2, V + 1, V + 3, V + 2 });
            }
        }
    }
    if (Vertices.Num() > 0) RoadMesh->CreateMeshSection(0, Vertices, Indices, Normals, UV0, {}, {}, true);
}

void ARallyCourseActor::BuildLaneMesh()
{
    LaneMesh->ClearAllMeshSections();
    if (!CourseData) return;
    TArray<FVector> Vertices; TArray<int32> Indices; TArray<FVector> Normals; TArray<FVector2D> UV0;
    for (const FRallyCourseSegment& Segment : CourseData->Segments)
    {
        for (int32 i = 0; i <= SamplesPerSegment; ++i)
        {
            const float A = static_cast<float>(i) / SamplesPerSegment;
            FVector Location, Forward, Right;
            if (!GetSegmentFrame(Segment, A, Location, Forward, Right)) continue;
            const FRallyRoadSettings Settings = EvaluateSettings(Segment, A);
            const float Offset = Segment.LaneSettings.LateralOffset;
            const FVector Center = Location + Right * Offset + FVector::UpVector * Segment.LaneSettings.HeightOffset;
            const float Half = Segment.LaneSettings.Width * 0.5f;
            const int32 V = Vertices.Num();
            Vertices.Append({ Center - Right * Half, Center + Right * Half });
            Normals.Append({ FVector::UpVector, FVector::UpVector });
            UV0.Append({ FVector2D(A, 0), FVector2D(A, 1) });
            if (i > 0) Indices.Append({ V - 2, V - 1, V, V - 1, V + 1, V });
            (void)Settings;
        }
    }
    if (Vertices.Num() > 0) LaneMesh->CreateMeshSection(0, Vertices, Indices, Normals, UV0, {}, {}, true);
}

#if WITH_EDITOR
void ARallyCourseActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    Super::PostEditChangeProperty(PropertyChangedEvent);
    RebuildCourse();
}
#endif
