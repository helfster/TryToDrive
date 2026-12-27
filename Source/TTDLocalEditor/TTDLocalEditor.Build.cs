using UnrealBuildTool;

public class TTDLocalEditor : ModuleRules
{
    public TTDLocalEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.Add("Core");
    }
}
