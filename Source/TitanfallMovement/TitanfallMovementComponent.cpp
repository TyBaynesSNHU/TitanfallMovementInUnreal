// Fill out your copyright notice in the Description page of Project Settings.


#include "TitanfallMovementComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"

UTitanfallMovementComponent::UTitanfallMovementComponent()
{
	//New base values -- adjust as needed
	MaxWalkSpeed = 600.f;
	MaxAcceleration = 2048.f;
	BrakingDecelerationWalking = 2048.f;
	GravityScale = 1.75f;
	AirControl = 0.35f;
	JumpZVelocity = 700.f;
	NavAgentProps.bCanCrouch = true;
}

void UTitanfallMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerCharacter = Cast<ACharacter>(GetOwner());

	// Cache defaults so we can restore them
	DefaultGroundFriction = GroundFriction;
	DefaultBrakingDeceleration = BrakingDecelerationWalking;
	if (OwnerCharacter)
		DefaultCapsuleHalfHeight = OwnerCharacter->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
}

void UTitanfallMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	//Grapple cool down
	if (GrappleCooldownRemaining > 0.f)
		GrappleCooldownRemaining = FMath::Max(0.f, GrappleCooldownRemaining - DeltaTime);

	//Try wall run whenever airbourne
	if (IsFalling() && !IsWallRunning() && !bIsGrappling)
		TryBeginWallRun();

	//Slide
	if (bIsSliding)
		UpdateSlide(DeltaTime);
}

//max speed override
float UTitanfallMovementComponent::GetMaxSpeed() const
{
	if (IsWallRunning()) return WallRunSpeed;
	if (bIsSliding) return MaxWalkSpeed * 1.5f;
	if (IsMovingOnGround() && Velocity.SizeSquared2D() > FMath::Square(MaxWalkSpeed))
		return MaxWalkSpeed * SprintMultiplier;
	return Super::GetMaxSpeed();
}

//double jump
bool UTitanfallMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	//Wall run jump
	if (IsWallRunning())
	{
		const FVector WallNormal = WallHit.Normal;
		const FVector JumpDir = (WallNormal * WallRunJumpOffForce + FVector::UpVector * WallRunJumpUpForce).GetSafeNormal();
		Velocity = JumpDir * FMath::Max(Velocity.Size(), WallRunSpeed);
		EndWallRun(true);
		JumpCount = 1;
		SetMovementMode(MOVE_Falling);
		return true;
	}

	//slide jump
	if (bIsSliding)
	{
		StopSlide();
		Velocity.Z = JumpZVelocity * 1.1f;
		JumpCount = 1;
		SetMovementMode(MOVE_Falling);
		return true;
	}

	//Ground jump
	if (IsMovingOnGround())
	{
		JumpCount = 1;
		return Super::DoJump(bReplayingMoves);
	}

	//Double jump
	if (JumpCount < MaxJumpCount)
	{
		++JumpCount;
		//Preserve XY momentum
		Velocity.Z = DoubleJumpVelocity;
		//Small boost forward
		const FVector HorizontalVel = FVector(Velocity.X, Velocity.Y, 0.f);
		if (!HorizontalVel.IsNearlyZero())
			Velocity += HorizontalVel.GetSafeNormal() * 100.f;
		SetMovementMode(MOVE_Falling);
		return true;
	}

	return false;
}

//Landed
void UTitanfallMovementComponent::ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations)
{
	Super::ProcessLanded(Hit, remainingTime, Iterations);

	JumpCount = 0;

	//Preserve momentum
	const float HSpeed = Velocity.Size2D();
	if (HSpeed > MaxWalkSpeed)
	{
		const FVector2D HDir = FVector2D(Velocity.X, Velocity.Y).GetSafeNormal();
		Velocity.X = HDir.X * HSpeed * MomentumPreservation;
		Velocity.Y = HDir.Y * HSpeed * MomentumPreservation;
	}

	//Auto slide if landing fast while crouched
	if (HSpeed > MaxWalkSpeed * 1.2f && IsCrouching())
		StartSlide();
}

//Movement mode change
void UTitanfallMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	//Entering air from ground
	if (PreviousMovementMode == MOVE_Walking && MovementMode == MOVE_Falling)
	{
		const float HSpeed = Velocity.Size2D();
		if (HSpeed > MaxWalkSpeed)
		{
			Velocity.X *= MomentumPreservation;
			Velocity.Y *= MomentumPreservation;
		}
	}

	//Clean up grapple/Wall run mode just in case
	if (MovementMode != MOVE_Custom)
	{
		if (bIsGrappling)
			ReleaseGrapple();
	}
}

//Physics dispatcher
void UTitanfallMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	switch ((ETitanFallMovementMode)CustomMovementMode)
	{
	case ETitanFallMovementMode::WallRunning:
		PhysWallRun(DeltaTime, Iterations);
		break;
	case ETitanFallMovementMode::Grappling:
		PhysGrapple(DeltaTime, Iterations);
		break;
	default:
		Super::PhysCustom(DeltaTime, Iterations);
		break;
	}
}

//wall run
bool UTitanfallMovementComponent::TryBeginWallRun()
{
	if (!OwnerCharacter) return false;

	// Need minimum horizontal speed to stick to a wall
	if (Velocity.Size2D() < MinWallRunSpeed) return false;

	const FVector ActorLoc = OwnerCharacter->GetActorLocation();
	const FVector Right = OwnerCharacter->GetActorRightVector();

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(OwnerCharacter);

	// Check right wall
	FHitResult HitRight;
	if (GetWorld()->LineTraceSingleByChannel(HitRight, ActorLoc, ActorLoc + Right * WallCheckDistance, ECC_WorldStatic, Params))
	{
		WallHit = HitRight;
		bWallOnLeft = false;
		WallRunTimer = 0.f;
		SetMovementMode(MOVE_Custom, (uint8)ETitanFallMovementMode::WallRunning);
		return true;
	}

	// Check left wall
	FHitResult HitLeft;
	if (GetWorld()->LineTraceSingleByChannel(HitLeft, ActorLoc, ActorLoc - Right * WallCheckDistance, ECC_WorldStatic, Params))
	{
		WallHit = HitLeft;
		bWallOnLeft = true;
		WallRunTimer = 0.f;
		SetMovementMode(MOVE_Custom, (uint8)ETitanFallMovementMode::WallRunning);
		return true;
	}

	return false;
}

bool UTitanfallMovementComponent::CheckWallRunConditions() const
{
	if (!OwnerCharacter) return false;

	const FVector ActorLoc = OwnerCharacter->GetActorLocation();
	const FVector Right = OwnerCharacter->GetActorRightVector();
	const FVector TraceDir = bWallOnLeft ? -Right : Right;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(OwnerCharacter);

	FHitResult Hit;
	return GetWorld()->LineTraceSingleByChannel(Hit, ActorLoc, ActorLoc + TraceDir * WallCheckDistance, ECC_WorldStatic, Params);
}

FVector UTitanfallMovementComponent::GetWallRunDirection() const
{
	// Project player forward vector onto the wall plane
	const FVector WallNormal = WallHit.Normal;
	const FVector Forward = OwnerCharacter->GetActorForwardVector();
	return FVector::VectorPlaneProject(Forward, WallNormal).GetSafeNormal();
}

void UTitanfallMovementComponent::PhysWallRun(float DeltaTime, int32 Iterations)
{
	WallRunTimer += DeltaTime;

	//end cond
	const bool bTimedOut = WallRunTimer > MaxWallRunTime;
	const bool bWallGone = !CheckWallRunConditions();
	const bool bTooSlow = Velocity.Size2D() < MinWallRunSpeed * 0.75f;

	if (bTimedOut || bWallGone || bTooSlow)
	{
		EndWallRun();
		return;
	}

	//move on wall
	const FVector RunDir = GetWallRunDirection();
	const float   Speed = FMath::Max(Velocity.Size2D(), WallRunSpeed);

	// Minimal gravity during wall run (creates that sticky running feel)
	Velocity = RunDir * Speed;
	Velocity.Z = FMath::Max(Velocity.Z - (GravityScale * WallRunGravityScale * GetGravityZ() * DeltaTime), -100.f);

	// Stick character to wall via a small lateral impulse
	const FVector Toward = bWallOnLeft ? -OwnerCharacter->GetActorRightVector() : OwnerCharacter->GetActorRightVector();
	Velocity += Toward * 50.f;

	FHitResult MoveHit;
	SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), true, MoveHit);

	if (MoveHit.IsValidBlockingHit())
		HandleImpact(MoveHit, DeltaTime, Velocity);

	// Refresh wall hit each frame
	const FVector ActorLoc = OwnerCharacter->GetActorLocation();
	const FVector TraceDir = bWallOnLeft ? -OwnerCharacter->GetActorRightVector() : OwnerCharacter->GetActorRightVector();
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(OwnerCharacter);
	GetWorld()->LineTraceSingleByChannel(WallHit, ActorLoc, ActorLoc + TraceDir * WallCheckDistance, ECC_WorldStatic, Params);

	// Reset double-jump while on wall so the player gets it back on dismount
	JumpCount = 1;
}

void UTitanfallMovementComponent::EndWallRun(bool bJumpedOff)
{
	if (!bJumpedOff)
	{
		// Give a small pop away from wall
		Velocity += WallHit.Normal * 150.f;
	}
	SetMovementMode(MOVE_Falling);
}

//Slide
void UTitanfallMovementComponent::StartSlide()
{
	if (!OwnerCharacter || bIsSliding) return;
	if (!IsMovingOnGround())           return;

	bIsSliding = true;

	// Lower the capsule
	OwnerCharacter->GetCapsuleComponent()->SetCapsuleHalfHeight(SlideCapsuleHalfHeight);

	// Reduce friction / deceleration so we glide
	GroundFriction = SlideGroundFriction;
	BrakingDecelerationWalking = SlideBrakingDeceleration;

	// Initial slide impulse in movement direction
	const FVector SlideDir = Velocity.GetSafeNormal2D();
	Velocity += SlideDir * SlideInitialImpulse;
}

void UTitanfallMovementComponent::StopSlide()
{
	if (!bIsSliding) return;

	bIsSliding = false;

	if (OwnerCharacter)
		OwnerCharacter->GetCapsuleComponent()->SetCapsuleHalfHeight(DefaultCapsuleHalfHeight);

	GroundFriction = DefaultGroundFriction;
	BrakingDecelerationWalking = DefaultBrakingDeceleration;
}

void UTitanfallMovementComponent::UpdateSlide(float DeltaTime)
{
	if (!IsMovingOnGround())
	{
		StopSlide();
		return;
	}

	// Add slope boost (downhill = faster, uphill = slower naturally via decel)
	const FVector FloorNormal = CurrentFloor.HitResult.Normal;
	const FVector SlopeForce = FVector::VectorPlaneProject(FVector(0, 0, -1) * GetGravityZ(), FloorNormal);
	Velocity += SlopeForce * DeltaTime * 0.5f;

	// Auto-stop when too slow
	if (Velocity.Size2D() < SlideMinSpeed)
		StopSlide();
}

bool UTitanfallMovementComponent::FindGrappleTarget(FVector& OutPoint) const
{
	if (!OwnerCharacter) return false;

	const AController* PC = OwnerCharacter->GetController();
	if (!PC) return false;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	const FVector TraceEnd = CamLoc + CamRot.Vector() * GrappleMaxRange;

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(OwnerCharacter);

	if (GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_WorldStatic, Params))
	{
		OutPoint = Hit.ImpactPoint;
		return true;
	}
	return false;
}

void UTitanfallMovementComponent::StartGrapple()
{
	if (GrappleCooldownRemaining > 0.f) return;
	if (bIsGrappling)                   return;

	FVector Target;
	if (!FindGrappleTarget(Target)) return;

	GrapplePoint = Target;
	bIsGrappling = true;

	// Stop wall run if active
	if (IsWallRunning())
		EndWallRun();

	SetMovementMode(MOVE_Custom, (uint8)ETitanFallMovementMode::Grappling);
}

void UTitanfallMovementComponent::ReleaseGrapple()
{
	if (!bIsGrappling) return;

	bIsGrappling = false;
	GrappleCooldownRemaining = GrappleCooldown;
	SetMovementMode(MOVE_Falling);
}

void UTitanfallMovementComponent::PhysGrapple(float DeltaTime, int32 Iterations)
{
	if (!bIsGrappling)
	{
		SetMovementMode(MOVE_Falling);
		return;
	}

	const FVector Origin = UpdatedComponent->GetComponentLocation();
	FVector       ToPoint = GrapplePoint - Origin;
	const float   Dist = ToPoint.Size();

	// Arrived – release and let momentum carry the player
	if (Dist < GrappleArrivalDistance)
	{
		ReleaseGrapple();
		return;
	}

	const FVector Dir = ToPoint.GetSafeNormal();

	//Pull towards anchor
	const FVector PullForce = Dir * GrapplePullStrength;

	//Swing component: centripetal perpendicular to velocity
	// This gives the pendulum arc feel of Titanfall's grapple
	const FVector VelDir = Velocity.GetSafeNormal();
	const FVector SwingPerp = FVector::CrossProduct(FVector::CrossProduct(Dir, VelDir), Dir).GetSafeNormal();
	const FVector SwingForce = SwingPerp * GrappleSwingStrength * (Velocity.Size() / 1000.f);

	// Apply light gravity so players feel weight
	Velocity += (PullForce + SwingForce) * DeltaTime;
	Velocity.Z -= 9.8f * 250.f * DeltaTime; // partial gravity during grapple

	FHitResult Hit;
	SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);

	if (Hit.IsValidBlockingHit())
	{
		// If we smack into a surface, release
		HandleImpact(Hit, DeltaTime, Velocity);
		ReleaseGrapple();
	}
}