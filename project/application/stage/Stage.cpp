#include "Stage.h"

#include "Camera.h"
#include "Model.h"
#include "ModelManager.h"
#include "Object3dCommon.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#ifdef _DEBUG
#include "LineRenderer.h"
#endif

#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
	using StageRoute::Kind;

	struct ModelPaths {
		const char* floor;
		const char* folds;
	};
	constexpr ModelPaths kModelPaths[] = {
		{ "straightRoad/floor.obj", "straightRoad/folds.obj" },
		{ "stageRoute/leftFloor.obj", "stageRoute/leftFolds.obj" },
		{ "stageRoute/rightFloor.obj", "stageRoute/rightFolds.obj" },
		{ "stageRoute/destinationFloor.obj", "stageRoute/destinationFolds.obj" },
	};

	Matrix4x4 MakeRoadWorld(const TKM::Object3d& road) {
		return MyMath::MakeAffineMatrix(road.GetScale(), road.GetRotate(), road.GetTranslate());
	}

	bool HasUsableScale(const Vector3& scale) {
		return std::abs(scale.x) > 0.000001f && std::abs(scale.y) > 0.000001f && std::abs(scale.z) > 0.000001f;
	}

	Vector2 LocalHalfSize(const Matrix4x4& inverse, const Vector3& size) {
		return {
			0.5f * (size.x * std::abs(inverse.m[0][0]) + size.z * std::abs(inverse.m[2][0])),
			0.5f * (size.x * std::abs(inverse.m[0][2]) + size.z * std::abs(inverse.m[2][2]))
		};
	}
}

void Stage::Initialize(TKM::DirectXCommon* dxCommon) {
	route_ = {};
	routeRoot_ = std::make_unique<TKM::Object3d>();
	routeRoot_->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
	ResetRoadTransforms();

	// 全区間で4組の描画枠と共有モデルを使い回す。分岐中にモデルを読み込まない。
	for (const auto& paths : kModelPaths) {
		TKM::ModelManager::GetInstance()->LoadModel(paths.floor, dxCommon);
		TKM::ModelManager::GetInstance()->LoadModel(paths.folds, dxCommon);
	}
	const auto createPart = [&] {
		auto part = std::make_unique<TKM::Object3d>();
		part->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
		part->SetParent(routeRoot_.get());
		part->SetUseObjectColor(true);
		part->SetObjectLightingEnabled(false);
		return part;
	};
	for (auto& models : roadModels_) {
		models.floor = createPart();
		models.folds = createPart();
	}
	ApplyRoute();
}

void Stage::ApplyRoute() {
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		const auto& section = route_.Sections()[i];
		const auto& paths = kModelPaths[static_cast<std::size_t>(section.kind)];
		auto& models = roadModels_[i];
		models.floor->SetModel(paths.floor);
		models.folds->SetModel(paths.folds);
		const Vector3 position{ section.x, 0.0f, section.z };
		// Y字は元の形を使い、手前が一本道になるよう配置時にだけ反転する。
		const Vector3 rotation{ 0.0f, section.kind == Kind::Junction ? std::numbers::pi_v<float> : 0.0f, 0.0f };
		models.floor->SetTranslate(position);
		models.floor->SetRotate(rotation);
		models.folds->SetTranslate(position);
		models.folds->SetRotate(rotation);
	}
}

void Stage::ResetRoadTransforms() {
	routeRoot_->SetTranslate({ 0.0f, -3.05f, 13.5f });
	routeRoot_->SetRotate({ 0.0f, 0.0f, 0.0f });
	routeRoot_->SetScale({ 7.792f, 9.1f, 22.0f });
}

void Stage::AdvanceRoute(const Vector3& position, const Vector3& playerSize) {
	if (!HasUsableScale(routeRoot_->GetScale())) { return; }
	auto world = MakeRoadWorld(*routeRoot_);
	const auto inverse = MyMath::Inverse4x4(world);
	const auto local = MyMath::Transform(position, inverse);
	if (route_.Advance(local.x, local.z, LocalHalfSize(inverse, playerSize).y)) {
		ApplyRoute();
	}
}

void Stage::Update() {
	routeRoot_->Update();
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		auto& models = roadModels_[i];
		const auto kind = route_.Sections()[i].kind;
		// 遠くからも2本の続きが読めるよう、左右だけ保存色を基準に色合いを変える。
		const Vector3 tint = kind == Kind::Left ? Vector3{ 0.74f, 1.12f, 1.42f }
			: kind == Kind::Right ? Vector3{ 1.0f, 1.30f, 0.82f }
			: Vector3{ 1.0f, 1.0f, 1.0f };
		const auto tinted = [&tint](const Vector3& color) -> Vector4 {
			return { std::clamp(color.x * tint.x, 0.0f, 1.0f),
				std::clamp(color.y * tint.y, 0.0f, 1.0f),
				std::clamp(color.z * tint.z, 0.0f, 1.0f), 1.0f };
		};
		models.floor->SetColor(tinted(floorColor_));
		models.floor->Update();
		models.folds->SetColor(tinted(mountainColor_));
		models.folds->Update();
	}
}

void Stage::Draw(TKM::DirectXCommon* dxCommon) {
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		roadModels_[i].floor->Draw(dxCommon);
		roadModels_[i].folds->Draw(dxCommon);
	}
}

void Stage::SetCamera(TKM::Camera* camera) {
	routeRoot_->SetCamera(camera);
	for (auto& models : roadModels_) {
		models.floor->SetCamera(camera);
		models.folds->SetCamera(camera);
	}
}

float Stage::GetRequiredFarClip(const TKM::Camera& camera) const {
	float farClip = 200.0f;
	const auto worldView = MyMath::Multiply(MakeRoadWorld(*routeRoot_), camera.GetViewMatrix());
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		const auto& folds = *roadModels_[i].folds;
		const auto* model = folds.GetModel();
		if (!model || !model->HasLocalBounds()) { continue; }
		const auto sectionView = MyMath::Multiply(MakeRoadWorld(folds), worldView);
		const Vector3 center = MyMath::Transform(model->GetLocalBoundsCenter(), sectionView);
		const Vector3 size = model->GetLocalBoundsSize();
		const float depth = 0.5f * (size.x * std::abs(sectionView.m[0][2])
			+ size.y * std::abs(sectionView.m[1][2]) + size.z * std::abs(sectionView.m[2][2]));
		farClip = (std::max)(farClip, center.z + depth + 16.0f);
	}
	return farClip;
}

bool Stage::HasReachedDestination(const Vector3& position) const {
	if (!HasUsableScale(routeRoot_->GetScale())) { return false; }
	auto world = MakeRoadWorld(*routeRoot_);
	const auto local = MyMath::Transform(position, MyMath::Inverse4x4(world));
	return route_.IsAtDestination(local.x, local.z);
}

Vector3 Stage::ResolvePlayerMovement(const Vector3& start, const Vector3& target, const Vector3& playerSize) const {
	if (!HasUsableScale(routeRoot_->GetScale())) { return target; }
	auto world = MakeRoadWorld(*routeRoot_);
	const auto inverse = MyMath::Inverse4x4(world);
	const auto halfSize = LocalHalfSize(inverse, playerSize);
	const auto localStart = MyMath::Transform(start, inverse);
	const auto localTarget = MyMath::Transform(target, inverse);

	const auto fits = [&](const Vector3& point) {
		return route_.Contains(point.x, point.z - halfSize.y, halfSize.x)
			&& route_.Contains(point.x, point.z, halfSize.x)
			&& route_.Contains(point.x, point.z + halfSize.y, halfSize.x);
	};
	const auto delta = localTarget - localStart;
	const int steps = std::clamp(static_cast<int>(std::ceil(std::hypot(delta.x, delta.z) / 0.08f)), 1, 128);
	const Vector3 step = delta * (1.0f / static_cast<float>(steps));
	auto accepted = localStart;
	for (int i = 0; i < steps; ++i) {
		const auto next = accepted + step;
		if (fits(next)) {
			accepted = next;
		} else {
			// 斜めに山へ押しつけたときも、通れる軸へ滑らせる。
			const Vector3 xOnly{ next.x, next.y, accepted.z };
			if (fits(xOnly)) { accepted = xOnly; }
			const Vector3 zOnly{ accepted.x, next.y, next.z };
			if (fits(zOnly)) { accepted = zOnly; }
		}
	}
	return MyMath::Transform(accepted, world);
}

#ifdef _DEBUG
void Stage::AddCollisionDebugLines() const {
	const auto world = MakeRoadWorld(*routeRoot_);
	auto* lines = TKM::LineRenderer::GetInstance();
	constexpr TKM::LineRenderer::Color colors[] = {
		{ 0.1f, 0.9f, 1.0f, 1.0f }, // Y字
		{ 0.25f, 1.0f, 0.35f, 1.0f }, // 左通路
		{ 1.0f, 0.72f, 0.2f, 1.0f }, // 右通路
		{ 0.95f, 0.55f, 1.0f, 1.0f }, // 目的地
	};
	constexpr TKM::LineRenderer::Color seamColor{ 1.0f, 1.0f, 1.0f, 1.0f };
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		const auto& section = route_.Sections()[i];
		const auto& color = colors[static_cast<std::size_t>(section.kind)];
		const float start = section.kind == Kind::Junction ? StageRoute::kJunctionStart : 0.0f;
		const float end = section.kind == Kind::Junction ? StageRoute::kJunctionEnd
			: section.kind == Kind::Destination ? StageRoute::kDestinationLength : StageRoute::kConnectorLength;
		const auto point = [&](float x, float z) {
			return MyMath::Transform({ section.x + x, 0.015f, section.z + z }, world);
		};
		const auto trace = [&](float from, float to, bool split) {
			constexpr int steps = 24;
			for (int j = 0; j < steps; ++j) {
				const float a = std::lerp(from, to, static_cast<float>(j) / steps);
				const float b = std::lerp(from, to, static_cast<float>(j + 1) / steps);
				const auto first = StageRoute::GetCrossSection(section.kind, a);
				const auto last = StageRoute::GetCrossSection(section.kind, b);
				lines->AddLine(point(first.lanes[0].left, a), point(last.lanes[0].left, b), color);
				lines->AddLine(point(first.lanes[first.count - 1].right, a), point(last.lanes[last.count - 1].right, b), color);
				if (split) {
					const float leftInner = first.count == 2 ? first.lanes[0].right : 0.0f;
					const float rightInner = first.count == 2 ? first.lanes[1].left : 0.0f;
					lines->AddLine(point(leftInner, a), point(last.lanes[0].right, b), color);
					lines->AddLine(point(rightInner, a), point(last.lanes[1].left, b), color);
				}
			}
		};
		if (section.kind == Kind::Junction) {
			trace(start, StageRoute::kSplit, false);
			trace(StageRoute::kSplit, end, true);
		} else {
			trace(start, end, false);
			const auto entrance = StageRoute::GetCrossSection(section.kind, start).lanes[0];
			lines->AddLine(point(entrance.left, start), point(entrance.right, start), seamColor);
		}
		if (section.kind == Kind::Destination) {
			const auto lane = StageRoute::GetCrossSection(section.kind, end).lanes[0];
			lines->AddLine(point(lane.left, end), point(lane.right, end), color);
		}
	}
}
#endif

#ifdef USE_IMGUI
void Stage::ImGuiDebug() {
	ImGui::ColorEdit3("地面の色", &floorColor_.x);
	ImGui::ColorEdit3("山の色", &mountainColor_.x);
	ImGui::Separator();
	ImGui::Text("分岐: %d / %d", route_.Choices(), StageRoute::kChoiceCount);
	ImGui::Text("描画中の区間: %zu", route_.Count());

	auto position = routeRoot_->GetTranslate();
	auto rotation = routeRoot_->GetRotate();
	auto scale = routeRoot_->GetScale();
	if (ImGui::DragFloat3("Position", &position.x, 0.1f)) { routeRoot_->SetTranslate(position); }
	if (ImGui::DragFloat3("Rotation", &rotation.x, 0.01f)) { routeRoot_->SetRotate(rotation); }
	if (ImGui::DragFloat3("Scale", &scale.x, 0.1f, 0.001f, 1000.0f, "%.3f")) { routeRoot_->SetScale(scale); }
	if (ImGui::Button("Reset Stage Transform")) { ResetRoadTransforms(); }
}
#endif
