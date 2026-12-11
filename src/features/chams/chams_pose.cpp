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

// AnimGraph 2 worldmodel.vnmskel order. The first 28 joints are sampled at
// low LOD. Finger and toe samples are available on the full-detail pose.
constexpr std::string_view kWorldModelJoints[] = {
    "root_motion", "pelvis", "spine_0", "spine_1", "spine_2", "spine_3",
    "neck_0", "head_0", "clavicle_L", "arm_upper_L", "arm_lower_L", "hand_L",
    "clavicle_R", "arm_upper_R", "arm_lower_R", "hand_R", "leg_upper_L",
    "leg_lower_L", "ankle_L", "leg_upper_R", "leg_lower_R", "ankle_R",
    "wpnPivot", "wpn", "wpnHand_L", "wpnHand_R", "wpnTip", "wpnEnd",
    "finger_middle_meta_L", "finger_middle_0_L", "finger_middle_1_L", "finger_middle_2_L",
    "finger_pinky_meta_L", "finger_pinky_0_L", "finger_pinky_1_L", "finger_pinky_2_L",
    "finger_index_meta_L", "finger_index_0_L", "finger_index_1_L", "finger_index_2_L",
    "finger_thumb_0_L", "finger_thumb_1_L", "finger_thumb_2_L",
    "finger_ring_meta_L", "finger_ring_0_L", "finger_ring_1_L", "finger_ring_2_L",
    "attachHand_L",
    "finger_middle_meta_R", "finger_middle_0_R", "finger_middle_1_R", "finger_middle_2_R",
    "finger_pinky_meta_R", "finger_pinky_0_R", "finger_pinky_1_R", "finger_pinky_2_R",
    "finger_index_meta_R", "finger_index_0_R", "finger_index_1_R", "finger_index_2_R",
    "finger_thumb_0_R", "finger_thumb_1_R", "finger_thumb_2_R",
    "finger_ring_meta_R", "finger_ring_0_R", "finger_ring_1_R", "finger_ring_2_R",
    "attachHand_R", "ball_L", "attachFoot_L", "ball_R", "attachFoot_R",
    "wpnAimIntent", "attachWorld", "camera",
};
static_assert(std::size(kWorldModelJoints) == SDK::kWorldModelPoseSize);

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

constexpr auto kDefaultSkinOrder = [] {
  auto order = kWorldModelOrder;
  for (auto &slot : order) {
    if (slot >= 16) ++slot; // The skin inserts jiggle_primary before the legs.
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
  bool hasPelvis;
  bool hasNeck;
  bool hasHead;
  const ModelBoneOrder *order;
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
  return {samples, torso, score, pelvisFit > 0.0f, neckFit > 0.0f, headFit > 0.0f, order};
}

PoseCandidate SelectPose(const BindPositions &bind,
                         std::span<const SDK::Vector3> observed,
                         const SDK::Vector3 &origin,
                         const ModelBoneOrder *modelOrder) {
  auto selected = EvaluatePose(bind, observed, origin, nullptr);
  if (modelOrder) {
    const auto authored = EvaluatePose(bind, observed, origin, modelOrder);
    if (authored.score >= selected.score) selected = authored;
    const auto worldModel = EvaluatePose(bind, observed, origin, &kWorldModelOrder);
    if (worldModel.score >= selected.score) selected = worldModel;
  }
  return selected;
}

std::optional<BoneMatrix3x4> ReadJoint(std::span<const SDK::BoneTransform> transforms,
                                      int index, const SDK::Vector3 &origin) {
  if (index < 0 || static_cast<size_t>(index) >= transforms.size()) return std::nullopt;
  const auto &joint = transforms[static_cast<size_t>(index)];
  const auto offset = joint.position - origin;
  if (!(Dot(offset, offset) <= 108.0f * 108.0f)) return std::nullopt;

  using namespace DirectX;
  const auto q = XMVectorSet(joint.qx, joint.qy, joint.qz, joint.qw);
  const float lengthSquared = XMVectorGetX(XMVector4LengthSq(q));
  if (!(lengthSquared >= 0.64f && lengthSquared <= 1.44f)) return std::nullopt;
  XMFLOAT4X4 rotation;
  XMStoreFloat4x4(&rotation, XMMatrixTranspose(XMMatrixRotationQuaternion(XMVector4Normalize(q))));
  BoneMatrix3x4 result{};
  for (int i = 0; i < 3; ++i) std::copy_n(rotation.m[i], 3, result.m[i]);
  result.SetOrigin(joint.position);
  return result.IsValid() ? std::optional{result} : std::nullopt;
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

int WorldModelBoneIndex(std::string_view name) {
  const auto joint = std::find(std::begin(kWorldModelJoints), std::end(kWorldModelJoints), name);
  return joint == std::end(kWorldModelJoints) ? -1 : static_cast<int>(joint - std::begin(kWorldModelJoints));
}

VisualSkeleton ResolveVisualSkeleton(std::span<const SDK::Vector3> observed,
                                     std::span<const SDK::BoneTransform> transforms,
                                     const SDK::Vector3 &origin) {
  // Phoenix and SAS share these bind pivots. ESP can resolve the same rig
  // without loading a model into the GPU.
  constexpr auto bind = [] {
    BindPositions points{};
    points[BONE_PELVIS] = {-2.9f, 0, 42.8f};
    points[BONE_SPINE_2] = {-2.3f, 0, 47.8f};
    points[BONE_SPINE_1] = {-3.5f, 0, 58.8f};
    points[BONE_NECK] = {-3.1f, 0, 65.3f};
    points[BONE_HEAD] = {-1.4f, 0, 70.8f};
    points[BONE_ARM_UP_L] = {-3.3f, 7.2f, 61.7f};
    points[BONE_ARM_LO_L] = {-4.5f, 14.7f, 52.7f};
    points[BONE_HAND_L] = {-1.2f, 21.0f, 44.1f};
    points[BONE_ARM_UP_R] = {-3.3f, -7.2f, 61.7f};
    points[BONE_ARM_LO_R] = {-4.5f, -14.7f, 52.7f};
    points[BONE_HAND_R] = {-1.2f, -21.0f, 44.1f};
    points[BONE_LEG_UP_L] = {-1.9f, 3.7f, 39.1f};
    points[BONE_LEG_LO_L] = {-1.7f, 4.4f, 21.2f};
    points[BONE_ANKLE_L] = {-3.5f, 4.5f, 4.3f};
    points[BONE_LEG_UP_R] = {-1.9f, -3.7f, 39.1f};
    points[BONE_LEG_LO_R] = {-1.7f, -4.4f, 21.2f};
    points[BONE_ANKLE_R] = {-3.5f, -4.5f, 4.3f};
    return points;
  }();
  const auto selected = SelectPose(bind, observed, origin, &kDefaultSkinOrder);
  VisualSkeleton result{};
  if (selected.score < 3.0f) return result;
  for (const auto &bone : kBodyBones) {
    const int index = bone.index;
    const auto &point = selected.samples[index];
    if (!std::isfinite(point.x) ||
        (index == BONE_PELVIS && !selected.hasPelvis) ||
        (index == BONE_NECK && !selected.hasNeck) ||
        (index == BONE_HEAD && (!selected.hasNeck || !selected.hasHead))) continue;
    if (bone.parent >= 0 &&
        !IsPlausibleSegment(bind[index] - bind[bone.parent],
                            point - selected.samples[bone.parent])) continue;
    result.joints[index] = point;
  }

  const auto joint = [&](int body) -> std::optional<BoneMatrix3x4> {
    if (!result.joints[body]) return std::nullopt;
    return ReadJoint(transforms, selected.order ? (*selected.order)[body] : body, origin);
  };
  result.head = joint(BONE_HEAD);
  for (size_t side = 0; side < result.toes.size(); ++side) {
    const auto ankle = joint(side == 0 ? BONE_ANKLE_L : BONE_ANKLE_R);
    if (!ankle) continue;

    // The full rig publishes the ball joint. Low LOD stops before it,
    // so use its authored offset in the live ankle frame.
    const SDK::Vector3 offset{side == 0 ? 6.3296f : -6.3296f, 0, 0};
    const auto predicted = ankle->TransformPoint(offset);
    auto ball = selected.order == &kWorldModelOrder
                    ? ReadJoint(transforms, WorldModelBoneIndex(side == 0 ? "ball_L" : "ball_R"), origin)
                    : std::nullopt;
    if (ball) {
      const auto delta = ball->GetOrigin() - predicted;
      if (Dot(delta, delta) <= 9.0f) {
        result.toes[side] = ball->GetOrigin();
        continue;
      }
    }
    result.toes[side] = predicted;
  }
  return result;
}

SkeletonJoints ResolveSkeleton(std::span<const SDK::Vector3> observed,
                               const SDK::Vector3 &origin) {
  return ResolveVisualSkeleton(observed, {}, origin).joints;
}

bool BuildAgentSkinMatrices(const BindPositions &bind, const ModelBoneOrder &modelOrder,
                            std::span<const SkinJoint> rig,
                            std::span<const SDK::Vector3> positions,
                            std::span<const SDK::BoneTransform> transforms,
                            const SDK::Vector3 &origin,
                            std::span<BoneMatrix3x4> skin) {
  if (rig.empty() || rig.size() > kMaxSkinJoints || skin.size() != rig.size()) return false;
  const auto pose = SelectPose(bind, positions, origin, &modelOrder);
  if (!pose.hasPelvis || !pose.hasNeck || !pose.hasHead) return false;

  std::array<bool, kMaxSkinJoints> measured{};
  for (size_t i = 0; i < rig.size(); ++i) {
    const auto &joint = rig[i];
    if (joint.bodyAnchor >= BONE_COUNT || joint.parent >= static_cast<int>(rig.size())) return false;
    int slot = joint.bodyAnchor;
    if (pose.order == &kWorldModelOrder) slot = joint.worldIndex;
    else if (pose.order == &modelOrder) slot = static_cast<int>(i);
    if (joint.bodyAnchor >= 0 && !std::isfinite(pose.samples[joint.bodyAnchor].x)) continue;
    const auto live = ReadJoint(transforms, slot, origin);
    if (!live) continue;
    skin[i] = live->Multiply(joint.inverseBind);
    measured[i] = skin[i].IsValid();
  }

  // Verify that the quaternions describe the same pose as the joint centers.
  // This rejects partial caches and rotations stored in a different space.
  for (const int anchor : {BONE_PELVIS, BONE_HEAD}) {
    const int slot = modelOrder[anchor];
    if (slot < 0 || static_cast<size_t>(slot) >= rig.size() ||
        !measured[static_cast<size_t>(slot)]) return false;
  }
  int checked = 0, matched = 0;
  for (const auto &limb : kLimbs) {
    for (size_t i = 0; i + 1 < limb.joints.size(); ++i) {
      const int parent = limb.joints[i];
      const int child = limb.joints[i + 1];
      const int slot = modelOrder[parent];
      if (slot < 0 || static_cast<size_t>(slot) >= rig.size() || !measured[static_cast<size_t>(slot)] ||
          !std::isfinite(pose.samples[child].x)) continue;
      const auto expected = skin[static_cast<size_t>(slot)].Rotate(bind[child] - bind[parent]);
      const auto actual = pose.samples[child] - pose.samples[parent];
      ++checked;
      if (Dot(expected, Unit(actual)) >= 0.8f * std::sqrt(Dot(expected, expected))) {
        ++matched;
      } else {
        measured[static_cast<size_t>(slot)] = false;
      }
    }
  }
  if (checked < 4 || matched * 4 < checked * 3) return false;

  // Resolve the GLB hierarchy parent-first, even if its skin palette orders a
  // child before its parent. Validate optional joints against the repaired pose.
  const auto pelvis = skin[static_cast<size_t>(modelOrder[BONE_PELVIS])];
  enum class JointState { Unvisited, Resolving, Resolved };
  std::array<JointState, kMaxSkinJoints> states{};
  const auto resolve = [&](auto &self, size_t i) -> bool {
    auto &state = states[i];
    if (state == JointState::Resolved) return true;
    if (state == JointState::Resolving) return false;
    state = JointState::Resolving;
    const auto &joint = rig[i];
    const auto parent = static_cast<size_t>(joint.parent);
    if (joint.parent >= 0 && !self(self, parent)) return false;
    const auto &inherited = joint.parent >= 0 ? skin[parent] : pelvis;

    if (measured[i] && joint.bodyAnchor < 0 && joint.parent >= 0) {
      const auto offset = skin[i].TransformPoint(joint.bindOrigin) -
                          inherited.TransformPoint(joint.bindOrigin);
      const auto rest = joint.bindOrigin - rig[parent].bindOrigin;
      const float tolerance = 1.8f + 0.45f * std::sqrt(Dot(rest, rest));
      measured[i] = Dot(offset, offset) <= tolerance * tolerance;
    }

    if (!measured[i]) {
      skin[i] = inherited;
      const int anchor = joint.bodyAnchor;
      if (anchor >= 0 && std::isfinite(pose.samples[anchor].x)) {
        const auto bone = std::ranges::find(kBodyBones, anchor, &BodyBone::index);
        const auto pivot = pose.samples[anchor];
        if (bone != std::end(kBodyBones) && bone->aimChild >= 0) {
          const auto rest = bind[bone->aimChild] - joint.bindOrigin;
          const auto observed = pose.samples[bone->aimChild] - pivot;
          if (IsPlausibleSegment(rest, observed)) skin[i] = AlignDirection(rest, observed, inherited);
        }
        skin[i].SetOrigin(pivot - skin[i].Rotate(joint.bindOrigin));
      }
    }
    state = JointState::Resolved;
    return skin[i].IsValid();
  };
  for (size_t i = 0; i < rig.size(); ++i) {
    if (!resolve(resolve, i)) return false;
  }
  return true;
}

std::optional<SkinMatrices>
BuildSkinMatrices(const BindPositions &bind,
                  std::span<const SDK::Vector3> observed,
                  const SDK::Vector3 &playerOrigin,
                  const ModelBoneOrder *modelOrder) {
  // Compare whole layouts so a weapon attachment can't become a knee or ankle.
  const auto selected = SelectPose(bind, observed, playerOrigin, modelOrder);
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
