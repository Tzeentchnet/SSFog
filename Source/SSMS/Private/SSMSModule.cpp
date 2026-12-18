// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSModule.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"

DEFINE_LOG_CATEGORY(LogSSMS);

void FSSMSModule::StartupModule()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("SSMS"));
	if (Plugin.IsValid())
	{
		const FString PluginShaderDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders"));
		AddShaderSourceDirectoryMapping(TEXT("/Plugin/SSMS"), PluginShaderDir);
	}
	else
	{
		UE_LOG(LogSSMS, Error, TEXT("Failed to locate SSMS plugin descriptor for shader directory mapping."));
	}
}

void FSSMSModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FSSMSModule, SSMS)
