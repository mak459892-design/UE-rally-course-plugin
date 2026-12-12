#pragma once

#include "Modules/ModuleManager.h"

class FRallyCourseEditorRuntimeModule : public IModuleInterface
{
public:
    virtual void StartupModule() override {}
    virtual void ShutdownModule() override {}
};
