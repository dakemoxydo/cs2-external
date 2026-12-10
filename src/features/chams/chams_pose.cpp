#include "chams_pose.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace Features::ChamsPose {
namespace {

SDK::Vector3 operator+(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}

SDK::Vector3 operator-(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}

float Dot(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

SDK::Vector3 Cross(const SDK::Vector3 &a, const SDK::Vector3 &b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
          a.x * b.y - a.y * b.x};
}

SDK::Vector3 Unit(const SDK::Vector3 &value) {
  const float inverseLength = 1.0f / std::sqrt(Dot(value, value));
  return {value.x * inverseLength, value.y * inverseLength,
          value.z * inverseLength};
}

bool IsPlausibleSegment(const SDK::Vector3 &reference,
                        const SDK::Vector3 &observed) {
  const float length = std::sqrt(Dot(reference, reference));
  const float observedLength = Dot(observed, observed);
  const float minimum = length * 0.35f;
  const float maximum = length * 1.65f + 2.0f;
  return length > 0.01f && observedLength >= minimum * minimum &&
         observedLength <= maximum * maximum;
}

std::optional<BoneMatrix3x4> BodyFrame(const SDK::Vector3 &side,
                                      const SDK::Vector3 &up) {
  const auto z = Unit(up);
  const auto forward = Cross(Unit(side), z);
  if (!(Dot(forward, forward) > 0.05f)) return std::nullopt;
  const auto x = Unit(forward);
  const auto y = Cross(z, x);
  return BoneMatrix3x4{{{x.x, y.x, z.x, 0.0f},
                       {x.y, y.y, z.y, 0.0f},
                       {x.z, y.z, z.z, 0.0f}}};
}

BoneMatrix3x4
TorsoRotation(const BindPositions &bind,
              const BindPositions &observed) {
  const auto bindUp = bind[BONE_NECK] - bind[BONE_PELVIS];
  const auto torsoAxis = observed[BONE_NECK] - observed[BONE_PELVIS];
  const auto observedUp = IsPlausibleSegment(bindUp, torsoAxis)
                              ? torsoAxis
                              : SDK::Vector3{0, 0, 1};

  // Shoulders provide facing. Hips give a usable frame when an arm is stale.
  constexpr std::array pairs{
      std::array{BONE_ARM_UP_L, BONE_ARM_UP_R},
      std::array{BONE_LEG_UP_L, BONE_LEG_UP_R}};
  for (const auto &[left, right] : pairs) {
    const auto bindSide = bind[left] - bind[right];
    const auto observedSide = observed[left] - observed[right];
    if (!IsPlausibleSegment(bindSide, observedSide)) continue;

    const auto bindFrame = BodyFrame(bindSide, bindUp);
    const auto observedFrame = BodyFrame(observedSide, observedUp);
    if (!bindFrame || !observedFrame) continue;

    BoneMatrix3x4 inverseBindFrame{};
    for (int row = 0; row < 3; ++row) {
      for (int col = 0; col < 3; ++col) {
        inverseBindFrame.m[row][col] = bindFrame->m[col][row];
      }
    }
    return observedFrame->Multiply(inverseBindFrame);
  }
  return BoneMatrix3x4::Identity();
}

SDK::Vector3 PelvisPosition(const BindPositions &bind,
                           const BindPositions &observed,
                           const SDK::Vector3 &origin,
                           const BoneMatrix3x4 &torso) {
  const auto plausible = [&](const SDK::Vector3 &point) {
    const auto offset = point - origin;
    return offset.z >= bind[BONE_PELVIS].z * 0.25f &&
           IsPlausibleSegment(bind[BONE_PELVIS], offset);
  };
  if (plausible(observed[BONE_PELVIS])) return observed[BONE_PELVIS];

  for (const int anchor : {BONE_NECK, BONE_HEAD}) {
    const auto estimate =
        observed[anchor] + torso.Rotate(bind[BONE_PELVIS] - bind[anchor]);
    if (plausible(estimate)) return estimate;
  }
  return torso.TransformPoint(bind[BONE_PELVIS]) + origin;
}

constexpr float kMissing = std::numeric_limits<float>::quiet_NaN();
constexpr SDK::Vector3 kMissingPoint{kMissing, kMissing, kMissing};

struct Limb {
  int parent;
  std::array<int, 3> joints;
};

constexpr Limb kLimbs[] = {
    {BONE_NECK, {BONE_ARM_UP_L, BONE_ARM_LO_L, BONE_HAND_L}},
    {BONE_NECK, {BONE_ARM_UP_R, BONE_ARM_LO_R, BONE_HAND_R}},
    {BONE_PELVIS, {BONE_LEG_UP_L, BONE_LEG_LO_L, BONE_ANKLE_L}},
    {BONE_PELVIS, {BONE_LEG_UP_R, BONE_LEG_LO_R, BONE_ANKLE_R}},
};

// Low-detail pose order in animation/skeletons/characters/worldmodel.vnmskel.
// The model skin has jiggle_primary before the legs. The animation rig omits
// it and follows the legs with weapon attachments.
constexpr std::string_view kWorldModelJoints[] = {
    "root_motion", "pelvis", "spine_0", "spine_1", "spine_2", "spine_3",
    "neck_0", "head_0", "clavicle_L", "arm_upper_L", "arm_lower_L", "hand_L",
    "clavicle_R", "arm_upper_R", "arm_lower_R", "hand_R", "leg_upper_L",
    "leg_lower_L", "ankle_L", "leg_upper_R", "leg_lower_R", "ankle_R",
};

constexpr auto kWorldModelOrder = [] {
  ModelBoneOrder order;
  order.fill(-1);
  for (const auto &bone : kBodyBones) {
    const auto joint = std::find(std::begin(kWorldModelJoints),
                                 std::end(kWorldModelJoints), bone.name);
    if (joint != std::end(kWorldModelJoints)) {
      order[bone.index] = static_cast<int>(joint - std::begin(kWorldModelJoints));
    }
  }
  return order;
}();

float SegmentFit(const SDK::Vector3 &rest, const SDK::Vector3 &observed) {
  if (!IsPlausibleSegment(rest, observed)) return 0.0f;
  const float ratio = std::sqrt(Dot(observed, observed) / Dot(rest, rest));
  return 1.0f / (1.0f + 2.0f * std::abs(ratio - 1.0f));
}

float ValidateLimb(const BindPositions &bind, BindPositions &samples,
                   const Limb &limb) {
  const bool leg = limb.parent == BONE_PELVIS;
  const float pelvisHeight = samples[BONE_PELVIS].z;
  const float minFootDrop = 0.18f * (bind[BONE_PELVIS].z - bind[limb.joints.back()].z);
  int parent = limb.parent;
  size_t validJoints = 0;
  float score = 0.0f;
  for (const int joint : limb.joints) {
    const float relativeHeight = samples[joint].z - pelvisHeight;
    const float upperLimit = joint == limb.joints.back() ? -minFootDrop : 8.0f;
    if (leg ? relativeHeight > upperLimit : relativeHeight < -15.0f) break;

    const float fit = SegmentFit(bind[joint] - bind[parent],
                                 samples[joint] - samples[parent]);
    if (fit == 0.0f) break;
    score += fit;
    parent = joint;
    ++validJoints;
  }
  // A stale joint invalidates its descendants. They will inherit the last
  // reliable transform in this chain instead of attaching to another limb.
  for (size_t i = validJoints; i < limb.joints.size(); ++i) {
    samples[limb.joints[i]] = kMissingPoint;
  }
  return score;
}

struct PoseCandidate {
  BindPositions samples;
  BoneMatrix3x4 torso;
  float score;
};

PoseCandidate EvaluatePose(const BindPositions &bind,
                           std::span<const SDK::Vector3> observed,
                           const SDK::Vector3 &playerOrigin,
                           const ModelBoneOrder *order) {
  BindPositions samples;
  samples.fill(kMissingPoint);
  constexpr float maxBoneDistance = 96.0f;
  for (const auto &bone : kBodyBones) {
    const int index = order ? (*order)[bone.index] : bone.index;
    if (index < 0 || static_cast<size_t>(index) >= observed.size()) continue;
    const auto offset = observed[index] - playerOrigin;
    if (Dot(offset, offset) <= maxBoneDistance * maxBoneDistance) {
      samples[bone.index] = observed[index];
    }
  }

  const auto torso = TorsoRotation(bind, samples);
  const float pelvisFit = SegmentFit(bind[BONE_PELVIS],
                                     samples[BONE_PELVIS] - playerOrigin);
  samples[BONE_PELVIS] = PelvisPosition(bind, samples, playerOrigin, torso);
  const auto restNeck = bind[BONE_NECK] - bind[BONE_PELVIS];
  const float neckFit = SegmentFit(restNeck, samples[BONE_NECK] - samples[BONE_PELVIS]);
  const float headFit = SegmentFit(bind[BONE_HEAD] - bind[BONE_NECK],
                                   samples[BONE_HEAD] - samples[BONE_NECK]);
  float score = 2.0f * pelvisFit + 2.0f * neckFit + headFit;
  if (neckFit == 0.0f) {
    samples[BONE_NECK] = samples[BONE_PELVIS] + torso.Rotate(restNeck);
  }
  for (const auto &limb : kLimbs) {
    score += ValidateLimb(bind, samples, limb);
  }
  return {samples, torso, score};
}

BoneMatrix3x4 AlignDirection(const SDK::Vector3 &from, const SDK::Vector3 &to,
                              const BoneMatrix3x4 &parent) {
  using namespace DirectX;
  const auto a = Unit(parent.Rotate(from));
  const auto b = Unit(to);
  const auto axis = Cross(a, b);
  const float cosAngle = std::clamp(Dot(a, b), -1.0f, 1.0f);
  XMVECTOR rotation;
  if (cosAngle < -0.9999f) {
    // At 180 degrees the cross product vanishes. Use an orthogonal axis.
    rotation = XMQuaternionRotationNormal(
        XMVector3Normalize(XMVector3Orthogonal(XMVectorSet(a.x, a.y, a.z, 0))),
        std::numbers::pi_v<float>);
  } else {
    rotation = XMQuaternionNormalize(
        XMVectorSet(axis.x, axis.y, axis.z, 1.0f + cosAngle));
  }
  XMFLOAT3X3 matrix;
  XMStoreFloat3x3(&matrix,
                  XMMatrixTranspose(XMMatrixRotationQuaternion(rotation)));
  const BoneMatrix3x4 rotationMatrix{
      {{matrix._11, matrix._12, matrix._13, 0},
       {matrix._21, matrix._22, matrix._23, 0},
       {matrix._31, matrix._32, matrix._33, 0}}};
  return rotationMatrix.Multiply(parent);
}

} // namespace

BoneMatrix3x4 BoneMatrix3x4::Identity() {
  return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
}

BoneMatrix3x4 BoneMatrix3x4::Multiply(const BoneMatrix3x4 &other) const {
  BoneMatrix3x4 result{};
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 4; ++col) {
      result.m[row][col] = m[row][0] * other.m[0][col] +
                           m[row][1] * other.m[1][col] +
                           m[row][2] * other.m[2][col];
    }
    result.m[row][3] += m[row][3];
  }
  return result;
}

SDK::Vector3 BoneMatrix3x4::Rotate(const SDK::Vector3 &v) const {
  return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
          m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
          m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

SDK::Vector3 BoneMatrix3x4::TransformPoint(const SDK::Vector3 &point) const {
  auto out = Rotate(point);
  out.x += m[0][3];
  out.y += m[1][3];
  out.z += m[2][3];
  return out;
}

SDK::Vector3 BoneMatrix3x4::GetOrigin() const {
  return {m[0][3], m[1][3], m[2][3]};
}

void BoneMatrix3x4::SetOrigin(const SDK::Vector3 &origin) {
  m[0][3] = origin.x;
  m[1][3] = origin.y;
  m[2][3] = origin.z;
}

bool BoneMatrix3x4::IsValid() const {
  for (const auto &row : m) {
    for (float value : row) {
      if (!std::isfinite(value)) return false;
    }
  }
  return std::abs(m[0][3]) < 50000.0f && std::abs(m[1][3]) < 50000.0f &&
         std::abs(m[2][3]) < 50000.0f;
}

void BoneMatrix3x4::To4x4RowMajor(float out[16]) const {
  for (int row = 0; row < 3; ++row) {
    std::copy_n(m[row], 4, out + row * 4);
  }
  out[12] = out[13] = out[14] = 0.0f;
  out[15] = 1.0f;
}

std::optional<SkinMatrices>
BuildSkinMatrices(const BindPositions &bind,
                  std::span<const SDK::Vector3> observed,
                  const SDK::Vector3 &playerOrigin,
                  const ModelBoneOrder *modelOrder) {
  // Compare complete layouts. Mixing slots individually can put weapon
  // or face samples onto the legs when the order differs across rigs.
  auto selected = EvaluatePose(bind, observed, playerOrigin, nullptr);
  if (modelOrder) {
    const auto authored = EvaluatePose(bind, observed, playerOrigin, modelOrder);
    if (authored.score >= selected.score) selected = authored;
    const auto worldModel = EvaluatePose(bind, observed, playerOrigin, &kWorldModelOrder);
    if (worldModel.score >= selected.score) selected = worldModel;
  }
  const auto &samples = selected.samples;
  const auto &torso = selected.torso;

  SkinMatrices skin{};
  for (const auto &bone : kBodyBones) {
    auto matrix = torso;
    auto pivot = samples[bone.index];
    if (bone.parent >= 0) {
      const auto &parent = skin[bone.parent];
      matrix = parent;
      const auto parentPivot = parent.TransformPoint(bind[bone.parent]);
      if (!IsPlausibleSegment(bind[bone.index] - bind[bone.parent],
                              pivot - parentPivot)) {
        pivot = parent.TransformPoint(bind[bone.index]);
      }
    }
    if (bone.index == BONE_ANKLE_L || bone.index == BONE_ANKLE_R) {
      matrix = torso;
    } else if (bone.aimChild >= 0) {
      const auto restDirection = bind[bone.aimChild] - bind[bone.index];
      const auto liveDirection = samples[bone.aimChild] - pivot;
      if (IsPlausibleSegment(restDirection, liveDirection)) {
        matrix = AlignDirection(restDirection, liveDirection, matrix);
      }
    }

    // A rigid transform about the GLB bind pivot, translated to the posed pivot.
    // The projected pose supplies directions and positions but no scale.
    matrix.SetOrigin(pivot - matrix.Rotate(bind[bone.index]));
    if (!matrix.IsValid()) return std::nullopt;
    skin[bone.index] = matrix;
  }
  return skin;
}

} // namespace Features::ChamsPose
