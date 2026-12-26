// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class TryToDrive : ModuleRules
{
	public TryToDrive(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // Explicit opt-in for private Shipping tests only.
        const bool testShipping = false;
        PrivateDefinitions.Add("TT_ENABLE_PRACTICE=" +
            ((Target.Configuration != UnrealTargetConfiguration.Shipping || testShipping) ? "1" : "0"));
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ChaosVehicles", "ChaosVehiclesCore", "PhysicsCore", "Chaos", "ChaosSolverEngine" });



		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils", "Json", "EnhancedInput", "Slate", "SlateCore" });

		DynamicallyLoadedModuleNames.Add("OnlineSubsystemSteam");

        // Uncomment if you are using Slate UI
        // PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

        // Uncomment if you are using online features
        // PrivateDependencyModuleNames.Add("OnlineSubsystem");
        //PublicDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemNull", "OnlineSubsystemSteam" });
        // To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
    }
}
