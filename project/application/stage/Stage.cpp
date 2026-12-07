#include "Stage.h"

#include "Object3dCommon.h"

#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
	struct RoadSetting {
		const char* modelPath;
	};

	constexpr RoadSetting kRoadSettings[] = {
		{ "straightRoad/straightRoad.obj" },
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
	for (auto& road : roadObjects_) {
		road->SetTranslate({ 0.0f, 0.0f, 0.0f });
		road->SetRotate({ 0.0f, 0.0f, 0.0f });
		road->SetScale({ 20.0f, 30.0f, 100.0f });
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
