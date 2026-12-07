#include "Stage.h"

#include "Object3dCommon.h"
#include "Camera.h"
#include "Model.h"

#include <algorithm>
#include <cmath>

#ifdef _DEBUG
#include "LineRenderer.h"
#endif

#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
	struct MountainBounds {
		float minX;
		float maxX;
		float minZ;
		float maxZ;
	};

	// straightRoad.obj の山の裾を、左右の列と手前中央の列に分けたローカル範囲。
	// 路面は含めず、プレイヤーはXZ平面上でこの範囲を横切れない。
	constexpr MountainBounds kMountainBounds[] = {
		{ -5.00f, -3.17f, -9.59f, -8.0f },
		{ -5.04f, -3.23f, -8.0f, -4.0f },
		{ -5.04f, -2.85f, -4.0f,  0.0f },
		{ -5.04f, -2.34f,  0.0f,  2.0f },
		{ -5.04f, -2.20f,  2.0f,  4.0f },
		{ -5.04f, -2.40f,  4.0f,  6.0f },
		{ -5.04f, -2.48f,  6.0f,  9.18f },

		{ 3.23f, 5.04f, -9.59f, -8.0f },
		{ 2.95f, 5.04f, -8.0f, -6.0f },
		{ 2.85f, 5.04f, -6.0f, -4.0f },
		{ 2.05f, 5.04f, -4.0f,  4.0f },
		{ 2.66f, 5.04f,  4.0f,  6.0f },
		{ 2.73f, 5.04f,  6.0f,  9.18f },

		{ -1.77f, 1.50f, -9.59f, -6.0f },
		{ -1.26f, 1.00f, -6.0f,  -4.0f },
	};

	// 線分が各軸の範囲に入っている時間の共通部分を求める。
	bool ClipMovementAxis(float start, float delta, float min, float max, float& entry, float& exit) {
		if (std::abs(delta) < 0.000001f) {
			return start >= min && start <= max;
		}

		const float first = (min - start) / delta;
		const float last = (max - start) / delta;
		entry = (std::max)(entry, (std::min)(first, last));
		exit = (std::min)(exit, (std::max)(first, last));
		return entry <= exit;
	}

	Matrix4x4 MakeRoadWorld(const TKM::Object3d& road) {
		return MyMath::MakeAffineMatrix(road.GetScale(), road.GetRotate(), road.GetTranslate());
	}

	struct RoadSetting {
		const char* modelPath;
		Vector3 position;
		Vector3 scale;
	};

	constexpr RoadSetting kRoadSettings[] = {
		{
			"straightRoad/straightRoad.obj",
			{ 0.0f, -3.05f, 13.5f },
			{ 7.792f, 9.1f, 22.0f },
		},
	};
}

void Stage::Initialize(TKM::DirectXCommon* dxCommon) {
	roadObjects_.clear();

	for (const auto& setting : kRoadSettings) {
		auto road = std::make_unique<TKM::Object3d>();
		road->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
		road->SetModel(setting.modelPath);
		roadObjects_.push_back(std::move(road));
	}

	// 全体モデルは寸法と配置の基準にし、地面と山は別々に着色して描画する。
	const auto createPart = [&](const char* path) {
		auto part = std::make_unique<TKM::Object3d>();
		part->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
		part->SetModel(path);
		part->SetParent(GetRoadObject());
		part->SetUseObjectColor(true);
		part->SetObjectLightingEnabled(false);
		return part;
	};
	floor_ = createPart("straightRoad/floor.obj");
	mountains_ = createPart("straightRoad/folds.obj");

	ResetRoadTransforms();
}

void Stage::ResetRoadTransforms() {
	for (std::size_t i = 0; i < roadObjects_.size(); ++i) {
		const auto& setting = kRoadSettings[i];
		const auto& road = roadObjects_[i];
		road->SetTranslate(setting.position);
		road->SetRotate({ 0.0f, 0.0f, 0.0f });
		road->SetScale(setting.scale);
	}
}

void Stage::Update() {
	for (auto& road : roadObjects_) {
		road->Update();
	}
	floor_->SetColor({ floorColor_.x, floorColor_.y, floorColor_.z, 1.0f });
	floor_->Update();
	mountains_->SetColor({ mountainColor_.x, mountainColor_.y, mountainColor_.z, 1.0f });
	mountains_->Update();
}

void Stage::Draw(TKM::DirectXCommon* dxCommon) {
	floor_->Draw(dxCommon);
	mountains_->Draw(dxCommon);
}

void Stage::SetCamera(TKM::Camera* camera) {
	for (auto& road : roadObjects_) {
		road->SetCamera(camera);
	}
	floor_->SetCamera(camera);
	mountains_->SetCamera(camera);
}

float Stage::GetRequiredFarClip(const TKM::Camera& camera) const {
	constexpr float kMinimumFarClip = 200.0f;
	constexpr float kDepthMargin = 16.0f;
	float farClip = kMinimumFarClip;

	for (const auto& road : roadObjects_) {
		const auto* model = road->GetModel();
		if (!model || !model->HasLocalBounds()) {
			continue;
		}

		// ImGuiで編集した位置・回転・スケールから、ビュー空間の奥端を求める。
		const Matrix4x4 world = MakeRoadWorld(*road);
		const Matrix4x4 worldView = MyMath::Multiply(world, camera.GetViewMatrix());
		const Vector3 center = MyMath::Transform(model->GetLocalBoundsCenter(), worldView);
		const Vector3 size = model->GetLocalBoundsSize();
		const float halfDepth = 0.5f * (
			size.x * std::abs(worldView.m[0][2]) +
			size.y * std::abs(worldView.m[1][2]) +
			size.z * std::abs(worldView.m[2][2]));

		farClip = (std::max)(farClip, center.z + halfDepth + kDepthMargin);
	}

	return farClip;
}

bool Stage::HasPassedEnd(const Vector3& position) const {
	const auto* road = GetRoadObject();
	const auto* model = road ? road->GetModel() : nullptr;
	if (!model || !model->HasLocalBounds()) {
		return false;
	}

	const auto& scale = road->GetScale();
	if (std::abs(scale.x) < 0.000001f || std::abs(scale.y) < 0.000001f || std::abs(scale.z) < 0.000001f) {
		return false;
	}

	// 保存した道路の位置、回転、スケールに合わせて出口を判定する。
	auto world = MakeRoadWorld(*road);
	const Vector3 local = MyMath::Transform(position, MyMath::Inverse4x4(world));
	const auto& center = model->GetLocalBoundsCenter();
	const auto& size = model->GetLocalBoundsSize();
	return std::abs(local.x - center.x) <= size.x * 0.5f &&
		local.z > center.z + size.z * 0.5f;
}

Vector3 Stage::ResolvePlayerMovement(const Vector3& start, const Vector3& target, const Vector3& playerSize) const {
	const auto* road = GetRoadObject();
	if (!road) {
		return target;
	}

	const auto& scale = road->GetScale();
	if (std::abs(scale.x) < 0.000001f || std::abs(scale.y) < 0.000001f || std::abs(scale.z) < 0.000001f) {
		return target;
	}

	Matrix4x4 world = MakeRoadWorld(*road);
	const Matrix4x4 inverse = MyMath::Inverse4x4(world);
	// プレイヤー本体のXZの大きさを、道路と同じ座標系に換算する。
	const float halfX = 0.5f * (playerSize.x * std::abs(inverse.m[0][0]) + playerSize.z * std::abs(inverse.m[2][0]));
	const float halfZ = 0.5f * (playerSize.x * std::abs(inverse.m[0][2]) + playerSize.z * std::abs(inverse.m[2][2]));

	const auto sweep = [&](const Vector3& from, const Vector3& to) {
		const Vector3 localStart = MyMath::Transform(from, inverse);
		const Vector3 localDelta = MyMath::TransformNormal(to - from, inverse);
		float allowed = 1.0f;
		for (const auto& mountain : kMountainBounds) {
			const float minX = mountain.minX - halfX;
			const float maxX = mountain.maxX + halfX;
			const float minZ = mountain.minZ - halfZ;
			const float maxZ = mountain.maxZ + halfZ;

			// すでに重なっているときは、最寄りの面から抜ける方向だけ許可する。
			if (localStart.x > minX && localStart.x < maxX && localStart.z > minZ && localStart.z < maxZ) {
				const float left = localStart.x - minX;
				const float right = maxX - localStart.x;
				const float back = localStart.z - minZ;
				const float front = maxZ - localStart.z;
				const float nearest = (std::min)({ left, right, back, front });
				if ((left == nearest && localDelta.x < 0.0f) ||
					(right == nearest && localDelta.x > 0.0f) ||
					(back == nearest && localDelta.z < 0.0f) ||
					(front == nearest && localDelta.z > 0.0f)) {
					continue;
				}
				return from;
			}

			float entry = 0.0f;
			float exit = allowed;
			if (ClipMovementAxis(localStart.x, localDelta.x, minX, maxX, entry, exit) &&
				ClipMovementAxis(localStart.z, localDelta.z, minZ, maxZ, entry, exit) && exit > 0.0f) {
				allowed = (std::max)(0.0f, entry - 0.001f);
			}
		}
		return from + (to - from) * allowed;
	};

	// 斜めの移動線分で最初の接触まで進み、残りは各軸で再判定して壁沿いに滑らせる。
	const Vector3 contact = sweep(start, target);
	if (contact.x == target.x && contact.z == target.z) {
		return target;
	}

	const Vector3 afterX = sweep(contact, { target.x, contact.y, contact.z });
	return sweep(afterX, { afterX.x, target.y, target.z });
}

#ifdef _DEBUG
void Stage::AddCollisionDebugLines() const {
	const auto* road = GetRoadObject();
	if (!road) {
		return;
	}

	const Matrix4x4 world = MakeRoadWorld(*road);
	auto* lines = TKM::LineRenderer::GetInstance();
	constexpr TKM::LineRenderer::Color kWallColor{ 0.1f, 0.9f, 1.0f, 1.0f };
	for (const auto& mountain : kMountainBounds) {
		const Vector3 corners[] = {
			{ mountain.minX, 0.01f, mountain.minZ },
			{ mountain.maxX, 0.01f, mountain.minZ },
			{ mountain.maxX, 0.01f, mountain.maxZ },
			{ mountain.minX, 0.01f, mountain.maxZ },
		};
		for (int i = 0; i < 4; ++i) {
			lines->AddLine(MyMath::Transform(corners[i], world),
				MyMath::Transform(corners[(i + 1) % 4], world), kWallColor);
		}
	}
}
#endif

#ifdef USE_IMGUI
void Stage::ImGuiDebug() {
	ImGui::ColorEdit3("地面の色", &floorColor_.x);
	ImGui::ColorEdit3("山の色", &mountainColor_.x);
	ImGui::Separator();
	ImGui::Text("Road Count: %d", static_cast<int>(roadObjects_.size()));

	if (ImGui::Button("Reset Stage Transform")) {
		ResetRoadTransforms();
	}

	ImGui::Separator();

	for (std::size_t i = 0; i < roadObjects_.size(); ++i) {
		auto& road = roadObjects_[i];
		const char* modelName = kRoadSettings[i].modelPath;

		if (ImGui::TreeNode(modelName)) {
			Vector3 position = road->GetTranslate();
			float p[3] = { position.x, position.y, position.z };
			if (ImGui::DragFloat3("Position", p, 0.1f)) {
				road->SetTranslate({ p[0], p[1], p[2] });
			}

			Vector3 rotation = road->GetRotate();
			float r[3] = { rotation.x, rotation.y, rotation.z };
			if (ImGui::DragFloat3("Rotation", r, 0.01f)) {
				road->SetRotate({ r[0], r[1], r[2] });
			}

			Vector3 scale = road->GetScale();
			float s[3] = { scale.x, scale.y, scale.z };
			if (ImGui::DragFloat3("Scale", s, 0.1f, 0.001f, 1000.0f, "%.3f")) {
				road->SetScale({ s[0], s[1], s[2] });
			}

			if (ImGui::Button("Reset This Road")) {
				ResetRoadTransforms();
			}

			ImGui::TreePop();
		}
	}
}
#endif
