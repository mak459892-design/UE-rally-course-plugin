#include "RallyCourseData.h"

#if WITH_EDITOR
#include "ScopedTransaction.h"
#endif

void URallyCourseData::EnsureValidIds()
{
    bool bNeedsRepair = false;
    TSet<FGuid> ExistingNodeIds;
    for (const FRallyCourseNode& Node : Nodes)
    {
        if (!Node.Id.IsValid() || ExistingNodeIds.Contains(Node.Id)) bNeedsRepair = true;
        ExistingNodeIds.Add(Node.Id);
    }
    TSet<FGuid> ExistingSegmentIds;
    for (const FRallyCourseSegment& Segment : Segments)
    {
        if (!Segment.Id.IsValid() || ExistingSegmentIds.Contains(Segment.Id) ||
            !ExistingNodeIds.Contains(Segment.StartNodeId) || !ExistingNodeIds.Contains(Segment.EndNodeId)) bNeedsRepair = true;
        ExistingSegmentIds.Add(Segment.Id);
    }
    const FGuid ExpectedStartSegmentId = Segments.Num() > 0 ? Segments[0].Id : FGuid();
    if ((!TraversalStartSegmentId.IsValid() || !ExistingSegmentIds.Contains(TraversalStartSegmentId)) && TraversalStartSegmentId != ExpectedStartSegmentId) bNeedsRepair = true;
    TSet<FGuid> ExistingPointIds;
    for (const FRallyCoursePoint& Point : Points)
    {
        if (!Point.Id.IsValid() || ExistingPointIds.Contains(Point.Id) || !ExistingSegmentIds.Contains(Point.SegmentId)) bNeedsRepair = true;
        ExistingPointIds.Add(Point.Id);
    }
    TArray<FGuid> ExpectedTraversal;
    TSet<FGuid> TraversalIds;
    for (const FGuid& SegmentId : TraversalSegmentOrder)
    {
        if (ExistingSegmentIds.Contains(SegmentId) && !TraversalIds.Contains(SegmentId))
        {
            TraversalIds.Add(SegmentId);
            ExpectedTraversal.Add(SegmentId);
        }
    }
    if (TraversalSegmentOrder != ExpectedTraversal) bNeedsRepair = true;
    for (const FRallyCourseSegment& Segment : Segments)
    {
        TArray<FGuid> ExpectedPointIds;
        TSet<FGuid> SegmentPointIds;
        for (const FGuid& PointId : Segment.PointIds)
        {
            if (SegmentPointIds.Contains(PointId))
            {
                bNeedsRepair = true;
                continue;
            }
            const FRallyCoursePoint* Point = Points.FindByPredicate([&Segment, &PointId](const FRallyCoursePoint& Candidate)
            {
                return Candidate.Id == PointId && Candidate.SegmentId == Segment.Id;
            });
            if (Point)
            {
                SegmentPointIds.Add(PointId);
                ExpectedPointIds.Add(PointId);
            }
            else
            {
                bNeedsRepair = true;
            }
        }
        for (const FRallyCoursePoint& Point : Points)
        {
            if (Point.SegmentId == Segment.Id && !SegmentPointIds.Contains(Point.Id))
            {
                ExpectedPointIds.Add(Point.Id);
                SegmentPointIds.Add(Point.Id);
                bNeedsRepair = true;
            }
        }
        if (Segment.PointIds != ExpectedPointIds) bNeedsRepair = true;
    }
#if WITH_EDITOR
    TUniquePtr<FScopedTransaction> Transaction;
    if (bNeedsRepair)
    {
        Transaction = MakeUnique<FScopedTransaction>(NSLOCTEXT("RallyCourse", "RepairCourseData", "Repair Rally Course Data"));
        Modify();
    }
#endif
    bool bChanged = false;
    TSet<FGuid> NodeIds;
    for (FRallyCourseNode& Node : Nodes)
    {
        if (!Node.Id.IsValid())
        {
            Node.Id = FGuid::NewGuid();
            bChanged = true;
        }
        NodeIds.Add(Node.Id);
    }
    TSet<FGuid> SeenNodeIds;
    const int32 RemovedDuplicateNodes = Nodes.RemoveAll([&SeenNodeIds](const FRallyCourseNode& Node)
    {
        if (SeenNodeIds.Contains(Node.Id)) return true;
        SeenNodeIds.Add(Node.Id);
        return false;
    });
    if (RemovedDuplicateNodes > 0)
    {
        bChanged = true;
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Removed %d duplicate node record(s); the first record is retained."), RemovedDuplicateNodes);
    }

    TSet<FGuid> SegmentIds;
    for (FRallyCourseSegment& Segment : Segments)
    {
        if (!Segment.Id.IsValid())
        {
            Segment.Id = FGuid::NewGuid();
            bChanged = true;
        }
        SegmentIds.Add(Segment.Id);
    }
    TSet<FGuid> SeenSegmentIds;
    const int32 RemovedDuplicateSegments = Segments.RemoveAll([&SeenSegmentIds](const FRallyCourseSegment& Segment)
    {
        if (SeenSegmentIds.Contains(Segment.Id)) return true;
        SeenSegmentIds.Add(Segment.Id);
        return false;
    });
    if (RemovedDuplicateSegments > 0)
    {
        bChanged = true;
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Removed %d duplicate segment record(s); the first record is retained."), RemovedDuplicateSegments);
    }

    const int32 RemovedInvalidSegments = Segments.RemoveAll([&NodeIds](const FRallyCourseSegment& Segment)
    {
        return !NodeIds.Contains(Segment.StartNodeId) || !NodeIds.Contains(Segment.EndNodeId);
    });
    if (RemovedInvalidSegments > 0)
    {
        bChanged = true;
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Removed %d segment(s) with invalid node references."), RemovedInvalidSegments);
    }

    SegmentIds.Reset();
    for (const FRallyCourseSegment& Segment : Segments)
    {
        SegmentIds.Add(Segment.Id);
    }

    if (!TraversalStartSegmentId.IsValid() || !SegmentIds.Contains(TraversalStartSegmentId))
    {
        const FGuid NewStartSegmentId = Segments.Num() > 0 ? Segments[0].Id : FGuid();
        if (TraversalStartSegmentId != NewStartSegmentId)
        {
            TraversalStartSegmentId = NewStartSegmentId;
            bChanged = true;
        }
    }

    TArray<FGuid> NormalizedTraversalOrder;
    TSet<FGuid> NormalizedTraversalIds;
    for (const FGuid& SegmentId : TraversalSegmentOrder)
    {
        if (SegmentIds.Contains(SegmentId) && !NormalizedTraversalIds.Contains(SegmentId))
        {
            NormalizedTraversalIds.Add(SegmentId);
            NormalizedTraversalOrder.Add(SegmentId);
        }
    }
    if (TraversalSegmentOrder != NormalizedTraversalOrder)
    {
        TraversalSegmentOrder = MoveTemp(NormalizedTraversalOrder);
        bChanged = true;
    }

    bChanged |= Points.RemoveAll([&SegmentIds](const FRallyCoursePoint& Point)
    {
        return !SegmentIds.Contains(Point.SegmentId);
    }) > 0;

    TSet<FGuid> PointIds;
    for (FRallyCoursePoint& Point : Points)
    {
        if (!Point.Id.IsValid())
        {
            Point.Id = FGuid::NewGuid();
            bChanged = true;
        }
        PointIds.Add(Point.Id);
    }
    TSet<FGuid> SeenPointIds;
    const int32 RemovedDuplicatePoints = Points.RemoveAll([&SeenPointIds](const FRallyCoursePoint& Point)
    {
        if (SeenPointIds.Contains(Point.Id)) return true;
        SeenPointIds.Add(Point.Id);
        return false;
    });
    if (RemovedDuplicatePoints > 0)
    {
        bChanged = true;
        UE_LOG(LogTemp, Warning, TEXT("RallyCourse: Removed %d duplicate point record(s); the first record is retained."), RemovedDuplicatePoints);
    }

    for (FRallyCourseSegment& Segment : Segments)
    {
        TArray<FGuid> NormalizedPointIds;
        TSet<FGuid> SegmentPointIds;
        for (const FGuid& PointId : Segment.PointIds)
        {
            if (SegmentPointIds.Contains(PointId))
            {
                bChanged = true;
                continue;
            }
            if (Points.ContainsByPredicate([&Segment, &PointId](const FRallyCoursePoint& Point)
            {
                return Point.Id == PointId && Point.SegmentId == Segment.Id;
            }))
            {
                SegmentPointIds.Add(PointId);
                NormalizedPointIds.Add(PointId);
            }
            else
            {
                bChanged = true;
            }
        }
        for (const FRallyCoursePoint& Point : Points)
        {
            if (Point.SegmentId == Segment.Id && !SegmentPointIds.Contains(Point.Id))
            {
                SegmentPointIds.Add(Point.Id);
                NormalizedPointIds.Add(Point.Id);
                bChanged = true;
            }
        }
        if (Segment.PointIds != NormalizedPointIds)
        {
            Segment.PointIds = MoveTemp(NormalizedPointIds);
            bChanged = true;
        }
    }
    if (bChanged)
    {
#if WITH_EDITOR
        MarkPackageDirty();
#endif
        UE_LOG(LogTemp, Verbose, TEXT("RallyCourse: CourseData identifiers, references, traversal, and PointIds were repaired."));
    }
}

const FRallyCourseNode* URallyCourseData::FindNode(const FGuid& Id) const
{
    return Nodes.FindByPredicate([&Id](const FRallyCourseNode& Node) { return Node.Id == Id; });
}

FRallyCourseSegment* URallyCourseData::FindSegment(const FGuid& Id)
{
    return Segments.FindByPredicate([&Id](const FRallyCourseSegment& Segment) { return Segment.Id == Id; });
}

FRallyCoursePoint* URallyCourseData::FindPoint(const FGuid& Id)
{
    return Points.FindByPredicate([&Id](const FRallyCoursePoint& Point) { return Point.Id == Id; });
}
