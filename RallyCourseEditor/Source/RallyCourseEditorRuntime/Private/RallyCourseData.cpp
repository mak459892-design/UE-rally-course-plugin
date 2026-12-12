#include "RallyCourseData.h"

void URallyCourseData::EnsureValidIds()
{
    for (FRallyCourseNode& Node : Nodes)
    {
        if (!Node.Id.IsValid()) Node.Id = FGuid::NewGuid();
    }
    for (FRallyCourseSegment& Segment : Segments)
    {
        if (!Segment.Id.IsValid()) Segment.Id = FGuid::NewGuid();
    }
    for (FRallyCoursePoint& Point : Points)
    {
        if (!Point.Id.IsValid()) Point.Id = FGuid::NewGuid();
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
