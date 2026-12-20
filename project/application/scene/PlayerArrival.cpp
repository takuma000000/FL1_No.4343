#define NOMINMAX
#include "PlayerArrival.h"

#include "Camera.h"
#include "Logger.h"
#include "ParticleEffects.h"

#include <algorithm>
#include <cmath>

void PlayerArrival::Initialize(const Player& player, const TKM::Camera& camera) {
	spawnPosition_ = player.GetPos();
	spawnRotation_ = player.GetRotation();
	spawnScale_ = player.GetScale();
	cameraPosition_ = camera.GetTranslate();
	cameraRotation_ = camera.GetRotate();
	cameraFov_ = camera.GetFovY();
	elapsed_ = 0.0f;
}

void PlayerArrival::PreloadEffects() {
	auto* effects = TKM::ParticleEffects::GetInstance();
	for (const char* name : { kArrivalImpactEffect, kArrivalTrailEffect }) {
		if (!effects->Preload(name)) {
			Logger::Log(std::string("[Game] Could not preload particle effect ") + name
				+ ": " + effects->GetLastError() + "\n");
		}
	}
}

float PlayerArrival::SmoothProgress(float time, float start, float end) {
	const float t = std::clamp((time - start) / (end - start), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void PlayerArrival::Advance(float deltaTime, Player& player, TKM::Camera& camera) {
	constexpr float kTouchdownTime = 1.62f;
	constexpr float kFallHeight = 53.0f;
	constexpr float kTrailInterval = 0.055f;

	const float previousTime = elapsed_;
	elapsed_ = (std::min)(previousTime + deltaTime, kArrivalDuration);
	const float time = elapsed_;
	const auto fallingPosition = [this](float t) {
		const float progress = std::clamp(t / kTouchdownTime, 0.0f, 1.0f);
		const float drop = progress * (0.14f + 0.86f * progress);
		const float drift = 1.0f - SmoothProgress(t, 0.0f, kTouchdownTime - 0.12f);
		return spawnPosition_ + Vector3{ -8.0f * drift, kFallHeight * (1.0f - drop), 11.0f * drift };
	};
	const float remaining = 1.0f - SmoothProgress(time, 0.45f, kTouchdownTime);
	const float brace = SmoothProgress(time, 1.08f, 1.47f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.15f, kTouchdownTime + 0.53f));
	const float compression = SmoothProgress(time, kTouchdownTime, kTouchdownTime + 0.075f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.15f, kTouchdownTime + 0.69f));
	const float relief = SmoothProgress(time, kTouchdownTime + 0.40f, kTouchdownTime + 0.63f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.65f, kTouchdownTime + 0.91f));

	const Vector3 position = fallingPosition(time);
	Vector3 rotation = spawnRotation_;
	rotation.x += (0.34f + 0.14f * std::sin(time * 5.0f)) * remaining;
	rotation.y -= 0.87f * remaining;
	rotation.z += 0.36f * remaining * std::cos(time * 4.8f);
	player.SetPos(position);
	player.SetRotation(rotation);
	pose_ = { remaining, brace, compression - 0.13f * relief, time };

	// 最初は着地点から見上げ、画面上から入った自機が足を伸ばすところで低い視点へ切り返す。
	const Vector3 landing = spawnPosition_;
	const float tracking = SmoothProgress(time, 0.10f, 0.56f);
	const float lowerView = SmoothProgress(time, 0.59f, 1.46f);
	const Vector3 openingEye = landing + Vector3{ 18.0f, 11.0f, -23.0f };
	const Vector3 trackingEye = position + Vector3{ 17.0f, -5.5f, -22.0f };
	const Vector3 landingEye = landing + Vector3{ 12.1f, 3.4f, -15.8f };
	Vector3 eye = MyMath::Vector3Lerp(openingEye, trackingEye, tracking);
	eye = MyMath::Vector3Lerp(eye, landingEye, lowerView);
	Vector3 focus = MyMath::Vector3Lerp(landing + Vector3{ -5.0f, 28.0f, 5.5f },
		position + Vector3{ 0.0f, 1.2f, 0.0f }, tracking);
	focus = MyMath::Vector3Lerp(focus, landing + Vector3{ 0.0f, 0.65f, 0.0f }, lowerView);
	const float shakeTime = (std::max)(0.0f, time - kTouchdownTime);
	const float shake = std::sin(shakeTime * 37.0f) *
		(1.0f - SmoothProgress(shakeTime, 0.0f, 0.28f));
	eye.y -= 0.52f * shake;
	focus.y -= 0.32f * compression;

	// 着地を見せてからカメラを引き、通常視点と同じ位置・向きに接続する。
	const float settle = SmoothProgress(time, kTouchdownTime + 0.64f, kArrivalDuration);
	const Vector3 direction = focus - eye;
	Vector3 cameraRotation{
		-std::atan2(direction.y, std::hypot(direction.x, direction.z)),
		std::atan2(direction.x, direction.z),
		-0.10f * tracking * (1.0f - lowerView) + 0.025f * shake
	};
	constexpr float kFullTurn = 6.28318530718f;
	cameraRotation.y += std::remainder(cameraRotation_.y - cameraRotation.y, kFullTurn) * settle;
	cameraRotation.x = MyMath::Lerp(cameraRotation.x, cameraRotation_.x, settle);
	cameraRotation.z = MyMath::Lerp(cameraRotation.z, cameraRotation_.z, settle);
	camera.SetTranslate(MyMath::Vector3Lerp(eye, cameraPosition_, settle));
	camera.SetRotate(time >= kArrivalDuration ? cameraRotation_ : cameraRotation);
	camera.SetFovY(MyMath::Lerp(MyMath::Lerp(0.69f, 0.54f, lowerView), cameraFov_, settle));
	// 時間間隔で軌跡を打つので、フレームレートで粒子の密度が変わらない。
	auto* effects = TKM::ParticleEffects::GetInstance();
	const int trailFirst = static_cast<int>(previousTime / kTrailInterval) + 1;
	const int trailLast = static_cast<int>((std::min)(time, kTouchdownTime - 0.10f) / kTrailInterval);
	for (int sample = trailFirst; sample <= trailLast; ++sample) {
		effects->Play(kArrivalTrailEffect, fallingPosition(sample * kTrailInterval) + Vector3{ 0.0f, 2.6f, 0.0f });
	}
	if (previousTime < kTouchdownTime && time >= kTouchdownTime) {
		constexpr float kBootSoleLocalY = -3.0f;
		const Vector3 impact = landing + Vector3{ 0.0f, kBootSoleLocalY * spawnScale_.y + 0.12f, 0.0f };
		effects->Play(kArrivalImpactEffect, impact);
	}
}

void PlayerArrival::ApplyDrawPose(Player& player) const {
	player.RefreshDrawPose(0.0f, 0.0f, IsActive() ? &pose_ : nullptr);
}
