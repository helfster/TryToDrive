#pragma once
#include "CoreMinimal.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "TTDRiderCollision.h"
#include "HybridBikeMovementComponent.generated.h"

UCLASS()
class TRYTODRIVE_API UHybridBikeMovementComponent : public UChaosWheeledVehicleMovementComponent
{
	GENERATED_BODY()

public:
	virtual TUniquePtr<Chaos::FSimpleWheeledVehicle> CreatePhysicsVehicle() override;

	// Set only on the authoritative bike in overworld_chaos.
	enum class EChaosDrive : uint8 { Normal, Sensitive, Inverted, Cruise, SwappedAxes };
	EChaosDrive ChaosDrive = EChaosDrive::Normal;
	bool bWaitingForForwardAfterLoad = false;
#if WITH_EDITOR && TT_ENABLE_PRACTICE
	TOptional<FVector> DriveSample;
#endif
	void SetChaosShape(const FTTDBikeShape& Next);

	// Sparse gameplay accents only. Continuous road feedback stays local.
	UFUNCTION(NetMulticast, Unreliable)
	void RideCue(FName Cue, FVector_NetQuantize Point, float Power);

private:
	FTTDBikeShape Shape;
	FTTDRiderCollision RiderCollision;
	TSharedPtr<struct FTTDBikeCommands, ESPMode::ThreadSafe> ShapeCommands;

protected:
	virtual void UpdateState(float DeltaTime) override;
};
