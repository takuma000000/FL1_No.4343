#include "Stage.h"

#include "Object3dCommon.h"
#include "Camera.h"
#include "Model.h"

#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
	struct RoadSetting {
		const char* modelPath;
		Vector3 position;
		Vector3 scale;
	};

	// straightRoad.obj の床面は Y=0、幅 8.710646、奥行き 17.707736。
	// プレイヤーの初期足元 (Y=-3) に直線ステージの床を合わせる。
	constexpr float kRoadWidth = 40.0f;
	constexpr float kRoadBack = -18.0f;
	constexpr float kRoadFront = 45.0f;
	constexpr RoadSetting kRoadSettings[] = {
		{
			"straightRoad/straightRoad.obj",
			{ 0.0f, -3.05f, (kRoadBack + kRoadFront) * 0.5f },
			{ kRoadWidth / 8.710646f, 2.5f, (kRoadFront - kRoadBack) / 17.707736f },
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
}

void Stage::Draw(TKM::DirectXCommon* dxCommon) {
	for (auto& road : roadObjects_) {
		road->Draw(dxCommon);
	}
}

void Stage::SetCamera(TKM::Camera* camera) {
	for (auto& road : roadObjects_) {
		road->SetCamera(camera);
	}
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
		const Matrix4x4 world = MyMath::MakeAffineMatrix(
			road->GetScale(), road->GetRotate(), road->GetTranslate());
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

#ifdef USE_IMGUI
void Stage::ImGuiDebug() {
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
