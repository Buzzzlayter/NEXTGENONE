#pragma once

#include "Modules/ModuleManager.h"

class FNextGenOneTestsRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};
