#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "RallyCourseHandleComponent.generated.h"

UCLASS(ClassGroup=(RallyCourse), HideCategories=(Mobility,Rendering,Replication,Collision))
class RALLYCOURSEEDITORRUNTIME_API URallyCourseHandleComponent : public UPrimitiveComponent
{
    GENERATED_BODY()

public:
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override { return nullptr; }
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override
    {
        return FBoxSphereBounds(FSphere(LocalToWorld.GetLocation(), 100.0f));
    }
};
