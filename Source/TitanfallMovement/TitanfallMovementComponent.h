// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TitanfallMovementComponent.generated.h"


UENUM(BlueprintType)
enum class ETitanFallMovementMode : uint8
{
	None        UMETA(DisplayName = "None"),
	WallRunning UMETA(DisplayName = "Wall Running"),
	Grappling   UMETA(DisplayName = "Grappling"),
};

UCLASS()
class TITANFALLMOVEMENT_API UTitanfallMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UTitanfallMovementComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual float GetMaxSpeed() const override;
	virtual void ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations) override;

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Slide")
	void StartSlide();

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Slide")
	void StopSlide();

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Grapple")
	void StartGrapple();

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Grapple")
	void ReleaseGrapple();

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|WallRun")
	bool IsWallRunning() const { return CustomMovementMode == (uint8)ETitanFallMovementMode::WallRunning && MovementMode == MOVE_Custom; }

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Slide")
	bool IsSliding() const { return bIsSliding; }

	UFUNCTION(BlueprintCallable, Category = "TF2Movement|Grapple")
	bool IsGrappling() const { return bIsGrappling; }


	//Ground Momentum
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Momentum")
	float SprintMultiplier = 1.6f;

	/** How quickly speed builds when accelerating */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Momentum")
	float MomentumAccelMultiplier = 1.3f;

	/** Fraction of speed preserved when transitioning surface to air */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Momentum")
	float MomentumPreservation = 0.92f;

	//Slide
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Slide")
	float SlideInitialImpulse = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Slide")
	float SlideGroundFriction = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Slide")
	float SlideBrakingDeceleration = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Slide")
	float SlideMinSpeed = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Slide")
	float SlideCapsuleHalfHeight = 44.f;

	//Wall run
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float WallRunSpeed = 850.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float WallRunGravityScale = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float WallRunJumpOffForce = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float WallRunJumpUpForce = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float WallCheckDistance = 70.f;

	/** Maximum time allowed on a single wall segment before forced detach */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float MaxWallRunTime = 2.5f;

	/** Minimum horizontal speed required to begin / sustain a wall run */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|WallRun")
	float MinWallRunSpeed = 400.f;

	//Double jump
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|DoubleJump")
	int32 MaxJumpCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|DoubleJump")
	float DoubleJumpVelocity = 600.f;

	//Grapple
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Grapple")
	float GrappleMaxRange = 3000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Grapple")
	float GrapplePullStrength = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Grapple")
	float GrappleSwingStrength = 2200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Grapple")
	float GrappleArrivalDistance = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TF2Movement|Grapple")
	float GrappleCooldown = 2.5f;

	//State queries
	UFUNCTION(BlueprintPure, Category = "TF2Movement")
	FVector GetGrapplePoint() const { return GrapplePoint; }

	UFUNCTION(BlueprintPure, Category = "TF2Movement")
	bool CanGrapple() const { return GrappleCooldownRemaining <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "TF2Movement")
	float GetGrappleCooldownPercent() const { return FMath::Clamp(GrappleCooldownRemaining / GrappleCooldown, 0.f, 1.f); }

protected:
	//Custom movement ticks
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;

	void PhysWallRun(float DeltaTime, int32 Iterations);
	void PhysGrapple(float DeltaTime, int32 Iterations);

	//Wall run internals
	bool TryBeginWallRun();
	bool CheckWallRunConditions() const;
	FVector GetWallRunDirection() const;
	void EndWallRun(bool bJumpedOff = false);

	FHitResult WallHit;
	bool bWallOnLeft = false;
	float WallRunTimer = 0.f;

	//Slide internals
	void UpdateSlide(float DeltaTime);
	bool bIsSliding = false;
	float DefaultGroundFriction = 8.f;
	float DefaultBrakingDeceleration = 2048.f;
	float DefaultCapsuleHalfHeight = 88.f;

	//Grapple internals
	bool bIsGrappling = false;
	FVector GrapplePoint = FVector::ZeroVector;
	float GrappleCooldownRemaining = 0.f;

	bool FindGrappleTarget(FVector& OutPoint) const;

	//Double jump tracking
	int32 JumpCount = 0;

private:
	class ACharacter* OwnerCharacter = nullptr;
};
