#pragma once

#include "Object3d.h"

#include <array>
#include <memory>

// ゲートの面を分割し、元の絵柄を持つガラス片として飛ばす。
class RouteGateBreak {
public:
	void Initialize(TKM::DirectXCommon* dxCommon, bool safe);
	void Start(const Vector3& gatePosition, const Vector3& gateSize, const TKM::Object3d& root,
		const Vector3& contact, float opacity);
	void SetCamera(TKM::Camera* camera);
	void Update(float deltaTime);
	void Draw(TKM::DirectXCommon* dxCommon);
	bool IsActive() const { return elapsed_ < kDuration; }

private:
	static constexpr std::size_t kPieceCount = 22;
	static constexpr float kDuration = 0.86f;

	struct Piece {
		std::unique_ptr<TKM::Object3d> object;
		Vector2 center{};
		Vector3 origin{};
		Vector3 velocity{};
		Vector3 spin{};
	};

	std::array<Piece, kPieceCount> pieces_;
	Vector3 rotation_{};
	float opacity_ = 1.0f;
	float elapsed_ = kDuration;
};
