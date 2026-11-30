#include "Enemies/RevenantAnimInstance.h"
#include "Enemies/RevenantEnemy.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	class FRevenantAnimProxy final : public FAnimInstanceProxy
	{
	public:
		using FAnimInstanceProxy::FAnimInstanceProxy;

		virtual void Initialize(UAnimInstance* Instance) override
		{
			FAnimInstanceProxy::Initialize(Instance);
			const auto* Mesh = Instance->GetSkelMeshComponent();
			HeadIndex = Mesh->GetBoneIndex(TEXT("head"));
			if (HeadIndex != INDEX_NONE)
			{
				const FVector Forward = Mesh->GetRelativeRotation().UnrotateVector(FVector::ForwardVector);
				LookDirection = Forward;
				const FTransform HeadBasis(Mesh->GetSkeletalMeshAsset()->GetComposedRefPoseMatrix(HeadIndex));
				HeadForward = HeadBasis.InverseTransformVectorNoScale(Forward).GetSafeNormal();
			}
		}

		virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
			const auto* Enemy = Cast<ARevenantEnemy>(Instance->GetOwningActor());
			UAnimSequence* Next = Enemy ? Enemy->GetMotionClip() : nullptr;
			const ERevenantMotion Motion = Enemy ? Enemy->GetMotion() : ERevenantMotion::Idle;
			auto* Mesh = Instance->GetSkelMeshComponent();
			if (Clip != Next)
			{
				// Capture the displayed pose, including an interrupted blend, once per transition.
				if (Clip) BlendFrom = Mesh->GetBoneSpaceTransforms();
				const bool bImpact = Motion == ERevenantMotion::Flinch || Motion == ERevenantMotion::Trip;
				BlendDuration = bImpact ? .075f : .15f;
				BlendTime = 0.f;
				Clip = Next;
			}
			else
			{
				BlendTime += DeltaSeconds;
				if (BlendTime >= BlendDuration) BlendFrom.Reset();
			}
			if (!Clip) return;

			const bool bGait = Motion == ERevenantMotion::Walk || Motion == ERevenantMotion::Run || Motion == ERevenantMotion::Sprint;
			bLoop = bGait || Motion == ERevenantMotion::Idle || Motion == ERevenantMotion::Crouch;
			const APawn* Target = Enemy->GetLookTarget();
			const bool bAttend = Target && (bLoop || Motion == ERevenantMotion::Attack || Motion == ERevenantMotion::AlternateAttack);
			if (bAttend)
			{
				const FVector Bearing = Target->GetPawnViewLocation() - Mesh->GetSocketLocation(TEXT("head"));
				const FVector Desired = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Bearing).GetSafeNormal();
				if (!Desired.IsNearlyZero())
					LookDirection = FMath::VInterpNormalRotationTo(LookDirection, Desired, DeltaSeconds, 230.f);
			}
			LookWeight = FMath::FInterpTo(LookWeight, bAttend ? 1.f : 0.f, DeltaSeconds, 10.f);

			const float Length = Clip->GetPlayLength();
			Position = Enemy->GetMotionAge();
			if (bGait && Enemy->Loadout->Run)
			{
				// Right foot contact is phase zero across all three authored strides (cm).
				const float Stride = Motion == ERevenantMotion::Walk ? 116.f : Motion == ERevenantMotion::Run ? 196.f : 254.f;
				StridePhase = FMath::Fmod(StridePhase + DeltaSeconds * Enemy->GetVelocity().Size2D() / Stride, 1.);
				Position = StridePhase * Length;
			}
			else if (bLoop && Length > 0.f)
			{
				Position = FMath::Fmod(Position, Length);
			}
			else
			{
				Position = FMath::Min(Position, Length);
			}
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			Output.ResetToRefPose();
			if (!Clip) return true;
			FAnimationPoseData Data(Output);
			Clip->GetAnimationPose(Data, FAnimExtractContext(Position, false, {}, bLoop));
			ApplyGaze(Output.Pose);
			if (!BlendFrom.IsEmpty())
			{
				const float Weight = FMath::SmoothStep(0.f, BlendDuration, BlendTime);
				for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
				{
					const int32 Index = Output.Pose.GetBoneContainer().MakeMeshPoseIndex(Bone).GetInt();
					if (BlendFrom.IsValidIndex(Index))
						Output.Pose[Bone].BlendWith(BlendFrom[Index], 1.f - Weight);
				}
			}
			return true;
		}

	private:
		void ApplyGaze(FCompactPose& Pose) const
		{
			if (LookWeight < .001f || HeadIndex == INDEX_NONE) return;
			const auto Head = Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(HeadIndex));
			if (!Pose.IsValidIndex(Head)) return;
			FQuat ParentCS = FQuat::Identity;
			for (auto Parent = Pose.GetParentBoneIndex(Head); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
				ParentCS = Pose[Parent].GetRotation() * ParentCS;
			FTransform& Local = Pose[Head];
			const FQuat HeadCS = ParentCS * Local.GetRotation();
			FQuat Delta = FQuat::FindBetweenNormals(HeadCS.RotateVector(HeadForward), LookDirection);
			Delta.EnforceShortestArcWith(FQuat::Identity);
			const double Angle = FMath::Max(Delta.GetAngle(), UE_SMALL_NUMBER);
			const double Weight = LookWeight * FMath::Min(1., FMath::DegreesToRadians(45.) / Angle);
			Delta = FQuat::Slerp(FQuat::Identity, Delta, Weight);
			Local.SetRotation((ParentCS.Inverse() * Delta * HeadCS).GetNormalized());
		}

		// The owner's loadout holds all clips while this proxy evaluates on a worker.
		UAnimSequence* Clip = nullptr;
		TArray<FTransform> BlendFrom;
		FVector HeadForward = FVector::ForwardVector;
		FVector LookDirection = FVector::ForwardVector;
		int32 HeadIndex = INDEX_NONE;
		float LookWeight = 0.f;
		float BlendTime = 0.f;
		float BlendDuration = .15f;
		float Position = 0.f;
		float StridePhase = 0.f;
		bool bLoop = false;
	};
}

FAnimInstanceProxy* URevenantAnimInstance::CreateAnimInstanceProxy()
{
	return new FRevenantAnimProxy(this);
}

void URevenantAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
	delete static_cast<FRevenantAnimProxy*>(Proxy);
}
