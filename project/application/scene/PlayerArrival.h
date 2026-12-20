#pragma once

#include "Player.h"

namespace TKM { class Camera; }

// ゲーム開始時の落下・着地演出。
class PlayerArrival {
public:
	void Initialize(const Player& player, const TKM::Camera& camera);
	void PreloadEffects();
	void Advance(float deltaTime, Player& player, TKM::Camera& camera);
	void ApplyDrawPose(Player& player) const;
	bool IsActive() const { return elapsed_ < kArrivalDuration; }

private:
	static constexpr float kArrivalDuration = 3.50f;
	static constexpr char kArrivalImpactEffect[] = "player_arrival";
	static constexpr char kArrivalTrailEffect[] = "player_arrival_trail";
	static float SmoothProgress(float time, float start, float end);

	Vector3 spawnPosition_{};
	Vector3 spawnRotation_{};
	Vector3 spawnScale_{};
	Vector3 cameraPosition_{};
	Vector3 cameraRotation_{};
	float cameraFov_ = 0.0f;
	float elapsed_ = 0.0f;
	Player::ArrivalPose pose_{};
};
