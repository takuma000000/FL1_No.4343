#include "Stage.h"

#include "Camera.h"
#include "Model.h"
#include "ModelManager.h"
#include "Object3dCommon.h"

#include <algorithm>
#include <cmath>
#include <iterator>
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

const char* Stage::GetModelPath(std::size_t index) {
	if (index / 2 >= std::size(kModelPaths)) { return nullptr; }
	const auto& paths = kModelPaths[index / 2];
	return index % 2 == 0 ? paths.floor : paths.folds;
}

void Stage::Initialize(TKM::DirectXCommon* dxCommon) {
	route_ = {};
	brokenChoiceGates_ = {};
	routeRoot_ = std::make_unique<TKM::Object3d>();
	routeRoot_->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
	ResetRoadTransforms();

	// 現役の区間と消える途中の区間の描画枠を使い回す。
	for (std::size_t i = 0; const char* path = GetModelPath(i); ++i) {
		TKM::ModelManager::GetInstance()->LoadModel(path, dxCommon);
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
		models.animation = RoadAnimation::Hidden;
		models.floor = createPart();
		models.folds = createPart();
	}
	// 左は安全、右は危険。ゲートは表示専用で当たり判定には登録しない。
	constexpr const char* gateModels[] = { "routeGate/safe.obj", "routeGate/danger.obj" };
	for (std::size_t i = 0; i < choiceGates_.size(); ++i) {
		choiceGates_[i] = createPart();
		choiceGates_[i]->SetModel(gateModels[i]);
		gateBreaks_[i].Initialize(dxCommon, i == 0);
	}
	ApplyRoute(false);
}

void Stage::ApplyRoute(bool animate) {
	const auto first = route_.Sections().begin();
	const auto last = first + route_.Count();

	// 同じ区間は同じ描画枠に残し、通過していない区間まで再アニメーションさせない。
	for (auto& models : roadModels_) {
		if (models.animation != RoadAnimation::Visible && models.animation != RoadAnimation::Appearing) { continue; }
		if (std::find(first, last, models.section) != last) { continue; }

		models.exitStartY = models.floor->GetTranslate().y;
		models.exitStartScaleY = models.folds->GetScale().y;
		models.animation = RoadAnimation::Disappearing;
		models.elapsed = 0.0f;
	}

	for (auto section = first; section != last; ++section) {
		const auto existing = std::find_if(roadModels_.begin(), roadModels_.end(), [&](const auto& models) {
			return models.animation != RoadAnimation::Hidden && models.section == *section;
		});
		if (existing != roadModels_.end()) {
			// デバッグ移動で消えかけの区間が再び必要になった場合も、枠を重複させない。
			if (existing->animation == RoadAnimation::Disappearing) {
				existing->animation = RoadAnimation::Appearing;
				existing->elapsed = 0.0f;
			}
			continue;
		}

		auto slot = std::find_if(roadModels_.begin(), roadModels_.end(), [](const auto& models) {
			return models.animation == RoadAnimation::Hidden;
		});
		if (slot == roadModels_.end()) {
			// 連続でデバッグ移動した場合だけ、最も消えかけている枠を先に返却する。
			for (auto it = roadModels_.begin(); it != roadModels_.end(); ++it) {
				if (it->animation == RoadAnimation::Disappearing
					&& (slot == roadModels_.end() || it->elapsed > slot->elapsed)) {
					slot = it;
				}
			}
		}
		if (slot == roadModels_.end()) { continue; }

		auto& models = *slot;
		models.section = *section;
		models.animation = animate ? RoadAnimation::Appearing : RoadAnimation::Visible;
		models.elapsed = 0.0f;
		const auto& paths = kModelPaths[static_cast<std::size_t>(section->kind)];
		models.floor->SetModel(paths.floor);
		models.folds->SetModel(paths.folds);
		const Vector3 position{ section->x, 0.0f, section->z };
		// Y字は元の形を使い、手前が一本道になるよう配置時にだけ反転する。
		const Vector3 rotation{ 0.0f, section->kind == Kind::Junction ? std::numbers::pi_v<float> : 0.0f, 0.0f };
		models.floor->SetTranslate(position);
		models.floor->SetRotate(rotation);
		models.folds->SetTranslate(position);
		models.folds->SetRotate(rotation);
		models.folds->SetScale({ 1.0f, 1.0f, 1.0f });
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
		ApplyRoute(true);
	}
}

void Stage::Update(float deltaTime) {
	constexpr float kEnterDuration = 0.72f;
	constexpr float kExitDuration = 0.48f;
	routeRoot_->Update();
	for (auto& models : roadModels_) {
		if (models.animation == RoadAnimation::Hidden) { continue; }

		float height = 0.0f;
		float scaleY = 1.0f;
		float opacity = 1.0f;
		if (models.animation != RoadAnimation::Visible) { models.elapsed += deltaTime; }
		if (models.animation == RoadAnimation::Appearing) {
			const float t = std::clamp(models.elapsed / kEnterDuration, 0.0f, 1.0f);
			// 定位置を少し通り過ぎてから戻る。幅と前後の接続位置は動かさない。
			const float u = t - 1.0f;
			const float rise = 1.0f + u * u * (3.4f * u + 2.4f);
			height = -1.55f * (1.0f - rise);
			opacity = StageRoute::Smooth(std::clamp(t / 0.30f, 0.0f, 1.0f));
			scaleY = std::lerp(0.45f, 1.0f, rise);
			if (t >= 1.0f) { models.animation = RoadAnimation::Visible; }
		} else if (models.animation == RoadAnimation::Disappearing) {
			const float t = std::clamp(models.elapsed / kExitDuration, 0.0f, 1.0f);
			if (t >= 1.0f) {
				models.animation = RoadAnimation::Hidden;
				continue;
			}
			height = std::lerp(models.exitStartY, -2.2f, t * t);
			opacity = 1.0f - StageRoute::Smooth(t);
			scaleY = std::lerp(models.exitStartScaleY, 0.12f, t * t);
		}
		const Vector3 position{ models.section.x, height, models.section.z };
		models.floor->SetTranslate(position);
		models.folds->SetTranslate(position);
		models.folds->SetScale({ 1.0f, scaleY, 1.0f });

		const auto kind = models.section.kind;
		// 遠くからも2本の続きが読めるよう、左右だけ保存色を基準に色合いを変える。
		const Vector3 tint = kind == Kind::Left ? Vector3{ 0.74f, 1.12f, 1.42f }
			: kind == Kind::Right ? Vector3{ 1.0f, 1.30f, 0.82f }
			: Vector3{ 1.0f, 1.0f, 1.0f };
		const auto tinted = [&tint, opacity](const Vector3& color) -> Vector4 {
			return { std::clamp(color.x * tint.x, 0.0f, 1.0f),
				std::clamp(color.y * tint.y, 0.0f, 1.0f),
				std::clamp(color.z * tint.z, 0.0f, 1.0f), opacity };
		};
		models.floor->SetColor(tinted(floorColor_));
		models.floor->Update();
		models.folds->SetColor(tinted(mountainColor_));
		models.folds->Update();
	}
	UpdateChoiceGates();
	for (auto& gateBreak : gateBreaks_) { gateBreak.Update(deltaTime); }
}

void Stage::UpdateChoiceGates() {
	showChoiceGates_.fill(false);
	const auto entrances = route_.ChoiceEntrances();
	for (std::size_t i = 0; i < entrances.size(); ++i) {
		const auto& entrance = entrances[i];
		if (brokenChoiceGates_[i] == entrance) { continue; }
		const auto slot = std::find_if(roadModels_.begin(), roadModels_.end(), [&entrance](const RoadModels& models) {
			return models.section == entrance &&
				(models.animation == RoadAnimation::Visible || models.animation == RoadAnimation::Appearing);
		});
		if (slot == roadModels_.end()) { continue; }

		const float opacity = slot->floor->GetColor().w;
		if (opacity <= 0.0f) { continue; }
		const auto lane = StageRoute::GetCrossSection(entrance.kind, 0.0f).lanes[0];
		auto& gate = *choiceGates_[i];
		gate.SetTranslate({ entrance.x + (lane.left + lane.right) * 0.5f,
			slot->floor->GetTranslate().y + 0.025f, entrance.z });
		gate.SetScale({ lane.right - lane.left, 0.90f, 1.0f });
		gate.SetColor({ 1.0f, 1.0f, 1.0f, opacity });
		gate.Update();
		showChoiceGates_[i] = true;
	}
}

bool Stage::BreakTouchedGate(
	const Vector3& previousCenter, const Vector3& center, const Vector3& size) {
	if (!HasUsableScale(routeRoot_->GetScale())) { return false; }
	auto world = MakeRoadWorld(*routeRoot_);
	const auto inverse = MyMath::Inverse4x4(world);
	const auto start = MyMath::Transform(previousCenter, inverse);
	const auto end = MyMath::Transform(center, inverse);
	const Vector3 displacement = end - start;

	// 自機のワールドAABBをルート空間に移して、ゲートの範囲をその半径だけ広げる。
	const auto xz = LocalHalfSize(inverse, size);
	const float halfY = 0.5f * (size.x * std::abs(inverse.m[0][1])
		+ size.y * std::abs(inverse.m[1][1]) + size.z * std::abs(inverse.m[2][1]));
	const auto clipAxis = [](float origin, float movement, float min, float max, float& first, float& last) {
		if (std::abs(movement) < 0.000001f) { return origin >= min && origin <= max; }
		const float a = (min - origin) / movement;
		const float b = (max - origin) / movement;
		first = (std::max)(first, (std::min)(a, b));
		last = (std::min)(last, (std::max)(a, b));
		return first <= last;
	};

	const auto entrances = route_.ChoiceEntrances();
	for (std::size_t i = 0; i < entrances.size(); ++i) {
		if (!showChoiceGates_[i]) { continue; }
		const auto& gate = *choiceGates_[i];
		const auto& position = gate.GetTranslate();
		const auto& scale = gate.GetScale();
		const float halfWidth = scale.x * 0.5f + xz.x;
		float first = 0.0f;
		float last = 1.0f;
		if (!clipAxis(start.x, displacement.x, position.x - halfWidth, position.x + halfWidth, first, last)
			|| !clipAxis(start.y, displacement.y, position.y - halfY, position.y + scale.y + halfY, first, last)
			|| !clipAxis(start.z, displacement.z, position.z - xz.y, position.z + xz.y, first, last)) {
			continue;
		}

		brokenChoiceGates_[i] = entrances[i];
		showChoiceGates_[i] = false;
		const Vector3 hit = start + displacement * first;
		const Vector3 contact{
			std::clamp(hit.x, position.x - scale.x * 0.5f, position.x + scale.x * 0.5f),
			std::clamp(hit.y, position.y, position.y + scale.y),
			position.z
		};
		gateBreaks_[i].Start(position, scale, *routeRoot_, MyMath::Transform(contact, world), gate.GetColor().w);
		return true;
	}
	return false;
}

void Stage::DrawChoiceGates(TKM::DirectXCommon* dxCommon) {
	if (!showChoiceGates_[0] && !showChoiceGates_[1]
		&& !gateBreaks_[0].IsActive() && !gateBreaks_[1].IsActive()) { return; }
	TKM::Object3dCommon::GetInstance()->DrawSetCommon(false);
	for (std::size_t i = 0; i < choiceGates_.size(); ++i) {
		if (showChoiceGates_[i]) { choiceGates_[i]->Draw(dxCommon); }
		gateBreaks_[i].Draw(dxCommon);
	}
}

void Stage::Draw(TKM::DirectXCommon* dxCommon) {
	// 定位置にある道を先に描いてから、透明度が変わる区間を重ねる。
	for (const auto state : { RoadAnimation::Visible, RoadAnimation::Appearing, RoadAnimation::Disappearing }) {
		for (auto& models : roadModels_) {
			if (models.animation != state) { continue; }
			models.floor->Draw(dxCommon);
			models.folds->Draw(dxCommon);
		}
	}
}

void Stage::SetCamera(TKM::Camera* camera) {
	routeRoot_->SetCamera(camera);
	for (auto& gateBreak : gateBreaks_) { gateBreak.SetCamera(camera); }
	for (auto& gate : choiceGates_) {
		gate->SetCamera(camera);
	}
	for (auto& models : roadModels_) {
		models.floor->SetCamera(camera);
		models.folds->SetCamera(camera);
	}
}

float Stage::GetRequiredFarClip(const TKM::Camera& camera) const {
	float farClip = 200.0f;
	const auto worldView = MyMath::Multiply(MakeRoadWorld(*routeRoot_), camera.GetViewMatrix());
	for (const auto& models : roadModels_) {
		if (models.animation == RoadAnimation::Hidden) { continue; }
		const auto& folds = *models.folds;
		const auto* model = folds.GetModel();
		if (!model || !model->HasLocalBounds()) { continue; }
		const auto sectionView = MyMath::Multiply(MakeRoadWorld(folds), worldView);
		const Vector3 center = MyMath::Transform(model->GetLocalBoundsCenter(), sectionView);
		const Vector3 size = model->GetLocalBoundsSize();
		const float depth = 0.5f * (size.x * std::abs(sectionView.m[0][2])
			+ size.y * std::abs(sectionView.m[1][2]) + size.z * std::abs(sectionView.m[2][2]));
		farClip = (std::max)(farClip, center.z + depth + 16.0f);
	}
	// 部屋の奥に漂う粒子まで描画距離に含める。
	if (const auto swarm = GetDestinationSwarmPosition()) {
		const auto center = MyMath::Transform(*swarm, camera.GetViewMatrix());
		farClip = (std::max)(farClip, center.z + 96.0f);
	}
	return farClip;
}

std::optional<Vector3> Stage::GetDestinationSwarmPosition() const {
	for (std::size_t i = 0; i < route_.Count(); ++i) {
		const auto& section = route_.Sections()[i];
		if (section.kind == Kind::Destination) {
			const auto world = MakeRoadWorld(*routeRoot_);
			return MyMath::Transform(
				{ section.x, 1.70f, section.z + StageRoute::kDestinationLength + 2.0f }, world);
		}
	}
	return std::nullopt;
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
