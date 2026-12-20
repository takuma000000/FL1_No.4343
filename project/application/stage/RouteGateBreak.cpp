#define NOMINMAX
#include "RouteGateBreak.h"

#include "ModelManager.h"
#include "Object3dCommon.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <utility>
#include <vector>

void RouteGateBreak::Initialize(TKM::DirectXCommon* dxCommon, bool safe) {
	std::mt19937 random(3391);
	std::uniform_real_distribution<float> jitter(-0.39f, 0.39f);
	std::array<Vector2, kPieceCount> seeds{};
	for (std::size_t i = 0; i < seeds.size(); ++i) {
		// 少しずつずらした細胞の境界を、ガラスの割れ目にする。
		seeds[i] = {
			(static_cast<float>(i % 6) + 0.5f + jitter(random)) / 6.0f,
			(static_cast<float>(i / 6) + 0.5f + jitter(random)) / 4.0f
		};
	}
	const char* name = safe ? "safe" : "danger";
	auto* manager = TKM::ModelManager::GetInstance();
	for (std::size_t i = 0; i < pieces_.size(); ++i) {
		std::vector<Vector2> polygon{ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
		const Vector2 seed = seeds[i];
		// 隣の種点との垂直二等分線で切り、隙間のない不規則な破片を作る。
		for (std::size_t j = 0; j < seeds.size(); ++j) {
			if (j == i) { continue; }
			const Vector2 normal{ seeds[j].x - seed.x, seeds[j].y - seed.y };
			const Vector2 middle{ (seeds[j].x + seed.x) * 0.5f, (seeds[j].y + seed.y) * 0.5f };
			const auto distance = [&](Vector2 point) {
				return (point.x - middle.x) * normal.x + (point.y - middle.y) * normal.y;
			};
			std::vector<Vector2> clipped;
			for (std::size_t k = 0; k < polygon.size(); ++k) {
				const Vector2 a = polygon[k];
				const Vector2 b = polygon[(k + 1) % polygon.size()];
				const float da = distance(a);
				const float db = distance(b);
				if (da <= 0.0f) { clipped.push_back(a); }
				if ((da <= 0.0f) != (db <= 0.0f)) {
					const float t = da / (da - db);
					clipped.push_back({ std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t) });
				}
			}
			polygon = std::move(clipped);
		}

		auto& piece = pieces_[i];
		piece.center = seed;
		const auto vertex = [seed](Vector2 uv) -> VertexData {
			return { { uv.x - seed.x, uv.y - seed.y, 0.0f, 1.0f },
				{ uv.x, 1.0f - uv.y }, { 0.0f, 0.0f, -1.0f } };
		};
		ModelData model;
		model.material_.textureFilePath_ = std::string("resources/obj/routeGate/") + name + ".png";
		for (std::size_t k = 1; k + 1 < polygon.size(); ++k) {
			model.vertices_.push_back(vertex(polygon[0]));
			model.vertices_.push_back(vertex(polygon[k + 1]));
			model.vertices_.push_back(vertex(polygon[k]));
		}
		const auto key = std::string("routeGate/fragment/") + name + "/" + std::to_string(i);
		manager->RegisterPreparedModel(key, std::move(model), dxCommon);
		piece.object = std::make_unique<TKM::Object3d>();
		piece.object->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
		piece.object->SetModel(manager->FindModel(key));
		piece.object->SetUseObjectColor(true);
		piece.object->SetObjectLightingEnabled(false);
	}
	elapsed_ = kDuration;
}

void RouteGateBreak::Start(const Vector3& gatePosition, const Vector3& gateSize,
	const TKM::Object3d& root, const Vector3& contact, float opacity) {
	elapsed_ = 0.0f;
	opacity_ = opacity;
	rotation_ = root.GetRotate();
	const auto world = MyMath::MakeAffineMatrix(root.GetScale(), rotation_, root.GetTranslate());
	const auto forward = MyMath::TransformNormal({ 0.0f, 0.0f, 1.0f }, MyMath::MakeRotateMatrix(rotation_));
	const auto rootScale = root.GetScale();
	for (std::size_t i = 0; i < pieces_.size(); ++i) {
		auto& piece = pieces_[i];
		piece.origin = MyMath::Transform(gatePosition + Vector3{
			(piece.center.x - 0.5f) * gateSize.x, piece.center.y * gateSize.y, 0.0f
		}, world);
		const Vector3 fromHit = piece.origin - contact;
		const float speed = 1.7f + static_cast<float>((i * 7) % 11) * 0.14f;
		piece.velocity = fromHit * speed + forward * (6.0f + static_cast<float>((i * 3) % 8));
		piece.velocity.y += 5.5f;
		piece.spin = { 4.6f + static_cast<float>(i % 5), -7.0f + static_cast<float>(i % 7) * 1.8f,
			(i % 2 == 0 ? 1.0f : -1.0f) * (2.8f + static_cast<float>(i % 4)) };
		piece.object->SetScale({ gateSize.x * rootScale.x, gateSize.y * rootScale.y, 1.0f });
	}
	Update(0.0f);
}

void RouteGateBreak::SetCamera(TKM::Camera* camera) {
	for (auto& piece : pieces_) { piece.object->SetCamera(camera); }
}

void RouteGateBreak::Update(float deltaTime) {
	if (!IsActive()) { return; }
	elapsed_ += deltaTime;
	if (!IsActive()) { return; }
	const float opacity = opacity_ * (1.0f - std::clamp((elapsed_ - 0.39f) / (kDuration - 0.39f), 0.0f, 1.0f));
	for (auto& piece : pieces_) {
		piece.object->SetTranslate(piece.origin + piece.velocity * elapsed_ + Vector3{ 0.0f, -14.0f * elapsed_ * elapsed_, 0.0f });
		piece.object->SetRotate(rotation_ + piece.spin * elapsed_);
		const float glint = 1.0f + 0.7f * std::abs(std::sin(piece.spin.y * elapsed_));
		piece.object->SetColor({ glint, glint, glint, opacity });
		piece.object->Update();
	}
}

void RouteGateBreak::Draw(TKM::DirectXCommon* dxCommon) {
	if (!IsActive()) { return; }
	for (auto& piece : pieces_) { piece.object->Draw(dxCommon); }
}
