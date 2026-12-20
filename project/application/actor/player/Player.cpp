#include "Player.h"
#include "../../stage/Stage.h"
#include "Input.h"
#include "DeltaTimeManager.h"
#include "Model.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdio>

namespace {
	constexpr float kShotReachTime = 0.055f;
	constexpr float kShotHoldTime = 0.045f;
	constexpr float kShotReturnTime = 0.16f;
	constexpr float kShotPoseDuration = kShotReachTime + kShotHoldTime + kShotReturnTime;

	float SmoothPose(float t) {
		return t * t * (3.0f - 2.0f * t);
	}

	enum class WalkPart { Body, Arm, Boot };

	struct WalkPartSetting {
		const char* model;
		Vector3 pivot;
		WalkPart kind;
		float side;
	};

	// モデルの原点は各パーツの支点に揃えてある。+Zが正面。
	constexpr WalkPartSetting kWalkParts[] = {
		{ "player/walk_body.obj",       {},                    WalkPart::Body,  0.0f },
		{ "player/walk_left_arm.obj",   {-1.83f, 1.76f, 0.02f}, WalkPart::Arm,  -1.0f },
		{ "player/walk_right_arm.obj",  { 1.83f, 1.76f, 0.02f}, WalkPart::Arm,   1.0f },
		{ "player/walk_left_boot.obj",  {-0.94f,-2.57f, 0.49f}, WalkPart::Boot, -1.0f },
		{ "player/walk_right_boot.obj", { 0.94f,-2.57f, 0.49f}, WalkPart::Boot,  1.0f },
	};
}

Player::Player()
	: pos_(0.0f, 0.0f, 0.0f)
	, rotation_(0.0f, 0.0f, 0.0f)
	, size_(0.01f, 0.01f, 0.01f) {
}

Player::~Player() {
}

void Player::Initialize(TKM::DirectXCommon* dxCommon) {

	dxCommon_ = dxCommon;

	pos_ = { 0.0f, 0.0f, 0.0f };
	SetRotation({ 0.0f, 0.0f, 0.0f });
	size_ = { 1.0f, 1.0f, 1.0f };
	isVisible_ = true;

	// HP・無敵時間・移動ゲージ（体温）の初期化
	maxHp_ = 5;
	hp_ = maxHp_;
	invincibleTimer_ = 0;
	isTempChangeEnabled_ = true;
	moveGauge_ = 0.0f;
	coolDownDelayTimer_ = 0.0f;
	overheatDamageTimer_ = 0.0f;

	object_ = std::make_unique<TKM::Object3d>();
	object_->Initialize(
		TKM::Object3dCommon::GetInstance(),
		dxCommon
	);

	object_->SetModel("player/player.obj");

	// トランスフォーム適用
	object_->SetTranslate(pos_);
	object_->SetRotate(rotation_);
	object_->SetScale(size_);
	object_->Update();

	visualParts_.clear();
	walkPhase_ = 0.0f;
	walkBlend_ = 0.0f;
	shotPoseTime_ = kShotPoseDuration;
	shotPoseStart_ = 0.0f;
	shotPoseWeight_ = 0.0f;
	for (const auto& setting : kWalkParts) {
		auto part = std::make_unique<TKM::Object3d>();
		part->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
		part->SetModel(setting.model);
		part->SetParent(object_.get());
		part->SetCamera(camera_);
		visualParts_.push_back(std::move(part));
	}
	UpdateVisualPose(0.0f, 0.0f, nullptr);

	auto warmupBullet = std::make_unique<PlayerBullet>();
	warmupBullet->Initialize(dxCommon_, { 0.0f, -1000.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
	warmupBullet->Update();
}

void Player::SetCamera(TKM::Camera* camera) {

	camera_ = camera;

	if (object_) {
		object_->SetCamera(camera);
	}

	for (const auto& part : visualParts_) {
		part->SetCamera(camera);
	}

	// すでに飛んでいる弾にもカメラを適用（デバッグカメラ切り替え対応）
	for (auto& bullet : bullets_) {
		bullet->SetCamera(camera);
	}
}

void Player::Attack() {

	if (!dxCommon_ || hp_ <= 0) {
		return;
	}

	// モデルの正面（ローカル +Z）に合わせ、水平に発射する。
	const Vector3 direction{ std::sin(rotation_.y), 0.0f, std::cos(rotation_.y) };
	const Vector3 spawnPos = pos_ + direction * 2.0f;
	const Vector3 velocity = direction * bulletSpeed_;

	auto newBullet = std::make_unique<PlayerBullet>();
	newBullet->Initialize(dxCommon_, spawnPos, velocity);
	if (camera_) {
		newBullet->SetCamera(camera_);
	}

	bullets_.push_back(std::move(newBullet));

	// 連射で姿勢をリセットせず、今の腕の位置から再び前へ伸ばす。
	shotPoseStart_ = shotPoseWeight_;
	shotPoseTime_ = 0.0f;

	// 命中の有無にかかわらず、実際に発射した弾だけ体温を上げる。
	if (isTempChangeEnabled_) {
		constexpr float kHeatPerShot = 0.20f; // ℃
		constexpr float kDegreesPerGauge = (kMaxBodyTemp - kMinBodyTemp) / kMaxMoveGauge;
		moveGauge_ = (std::min)(moveGauge_ + kHeatPerShot / kDegreesPerGauge, kMaxMoveGauge);
		coolDownDelayTimer_ = 0.0f;
	}
}

void Player::Damage(int amount) {

	// すでにHPが0以下か、無敵時間中ならダメージを受けない
	if (hp_ <= 0 || invincibleTimer_ > 0 || amount <= 0) {
		return;
	}

	hp_ -= amount;
	if (hp_ <= 0) {
		hp_ = 0;
		invincibleTimer_ = 0;
		isVisible_ = false;
		return;
	}

	// ダメージを受けたら無敵時間を開始
	invincibleTimer_ = kMaxInvincibleTime;
}

void Player::Update(const Stage* stage, bool allowShooting) {
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
	const Vector3 prevPos = pos_;

	if (hp_ > 0) {

		// 無敵タイマーの更新と被弾中の点滅演出
		if (invincibleTimer_ > 0) {
			invincibleTimer_--;
			isVisible_ = (invincibleTimer_ % 8) < 4;
			if (invincibleTimer_ == 0) {
				isVisible_ = true;
			}
		}

		TKM::Input* input = TKM::Input::GetInstance();
		if (input != nullptr) {
			// A / D キー、または左右矢印キーで X 軸移動
			if (input->PushKey(DIK_A) || input->PushKey(DIK_LEFT)) {
				pos_.x -= moveSpeed_;
			}
			if (input->PushKey(DIK_D) || input->PushKey(DIK_RIGHT)) {
				pos_.x += moveSpeed_;
			}

			// W / S キーで Z軸（前後）移動
			if (input->PushKey(DIK_W)) { pos_.z += moveSpeed_; }
			if (input->PushKey(DIK_S)) { pos_.z -= moveSpeed_; }

			// 上下矢印キーで Z軸（前後）移動
			if (input->PushKey(DIK_UP)) { pos_.z += moveSpeed_; }
			if (input->PushKey(DIK_DOWN)) { pos_.z -= moveSpeed_; }

			if (stage && object_ && (pos_.x != prevPos.x || pos_.z != prevPos.z)) {
				Vector3 collisionSize = object_->GetWorldBoundsSize();
				if (const auto* model = object_->GetModel(); model && model->HasLocalBounds()) {
					// 旋回中に幅が変わって壁に入り込まないよう、XZの回転を包むサイズを使う。
					const Vector3 half = model->GetLocalBoundsSize() * 0.5f;
					const Vector3 center = model->GetLocalBoundsCenter();
					const float diameter = 2.0f * std::hypot(
						(half.x + std::abs(center.x)) * size_.x,
						(half.z + std::abs(center.z)) * size_.z);
					collisionSize.x = diameter;
					collisionSize.z = diameter;
				}
				pos_ = stage->ResolvePlayerMovement(prevPos, pos_, collisionSize);
			}

			// 実際に進んだ方向を目標にし、最短方向へ一定の速さで旋回する。
			const Vector3 movement = pos_ - prevPos;
			if (movement.x != 0.0f || movement.z != 0.0f) {
				targetYaw_ = std::atan2(movement.x, movement.z);
			}
			constexpr float kPi = std::numbers::pi_v<float>;
			constexpr float kTurnSpeed = 5.0f * kPi; // 180度を約0.2秒で回る
			const float difference = std::remainder(targetYaw_ - rotation_.y, 2.0f * kPi);
			const float step = kTurnSpeed * (std::max)(0.0f, deltaTime);
			rotation_.y = std::remainder(
				rotation_.y + std::clamp(difference, -step, step), 2.0f * kPi);

			// スペースキーで弾発射
			if (shotCooldown_ > 0) {
				shotCooldown_--;
			}
			if (allowShooting && input->PushKey(DIK_SPACE) && shotCooldown_ <= 0) {
				Attack();
				shotCooldown_ = 10; // 10フレーム間隔で連射（単発にしたい場合はTriggerKeyに変更）
			}
		}

		UpdateBodyTemperature(deltaTime);
	}

	// 追従カメラが設定されていれば、遅れなしで即座に一定距離を保って追従させる
	followCamera_.Update(pos_);

	// 山に阻まれた分を除き、実際に進んだ距離で足運びを更新する。
	RefreshDrawPose(std::hypot(pos_.x - prevPos.x, pos_.z - prevPos.z), deltaTime);

	// 弾の更新と、消滅した弾の削除
	for (auto& bullet : bullets_) {
		bullet->Update();
	}
	bullets_.remove_if([](const std::unique_ptr<PlayerBullet>& bullet) {
		return !bullet->IsAlive();
		});
}

void Player::UpdateBodyTemperature(float deltaTime) {
	if (!isTempChangeEnabled_ || deltaTime <= 0.0f) {
		return;
	}

	overheatDamageTimer_ = (std::max)(0.0f, overheatDamageTimer_ - deltaTime);
	if (moveGauge_ >= kMaxMoveGauge && overheatDamageTimer_ <= 0.0f) {
		Damage(1);
		overheatDamageTimer_ = kOverheatDamageInterval;
	}

	// 冷却開始をまたぐフレームは、待機時間を過ぎた分だけ冷やす。
	const float waitRemaining = (std::max)(0.0f, coolDownDelay_ - coolDownDelayTimer_);
	coolDownDelayTimer_ = (std::min)(coolDownDelay_, coolDownDelayTimer_ + deltaTime);
	const float coolingTime = (std::max)(0.0f, deltaTime - waitRemaining);
	if (coolingTime == 0.0f || moveGauge_ == 0.0f) {
		return;
	}

	// 高温では速めに逃がし、平熱に近づくほどゆっくり下がる。
	constexpr float kDegreesPerGauge = (kMaxBodyTemp - kMinBodyTemp) / kMaxMoveGauge;
	constexpr float kCoolingAtNormal = 0.12f; // ℃/秒
	constexpr float kCoolingAtLimit = 0.60f;  // ℃/秒
	const float coolingRate = std::lerp(kCoolingAtNormal, kCoolingAtLimit, GetMoveGaugeRatio());
	moveGauge_ = (std::max)(0.0f, moveGauge_ - coolingRate * coolingTime / kDegreesPerGauge);
}

void Player::RefreshDrawPose(float distance, float deltaTime, const ArrivalPose* arrival) {
	// 位置・回転・スケールの最新値を 3D オブジェクトへセットして行列更新
	if (object_) {
		object_->SetTranslate(pos_);
		object_->SetRotate(rotation_);
		object_->SetScale(size_);
		object_->Update();
	}
	UpdateVisualPose(distance, deltaTime, arrival);
}

void Player::UpdateVisualPose(float distance, float deltaTime, const ArrivalPose* arrival) {
	constexpr float kCycleDistance = 11.0f; // 左右の足で1周する距離
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
	const bool moving = distance > 0.001f;
	const float target = moving ? 1.0f : 0.0f;
	const float blendStep = 8.0f * (std::max)(deltaTime, 0.0f);
	walkBlend_ += std::clamp(target - walkBlend_, -blendStep, blendStep);
	if (moving) {
		walkPhase_ = std::fmod(walkPhase_ + distance * kTwoPi / kCycleDistance, kTwoPi);
	} else if (walkBlend_ == 0.0f) {
		walkPhase_ = 0.0f;
	}

	shotPoseTime_ = (std::min)(shotPoseTime_ + (std::max)(deltaTime, 0.0f), kShotPoseDuration);
	if (shotPoseTime_ < kShotReachTime) {
		shotPoseWeight_ = std::lerp(shotPoseStart_, 1.0f, SmoothPose(shotPoseTime_ / kShotReachTime));
	} else {
		const float returnProgress = std::clamp(
			(shotPoseTime_ - kShotReachTime - kShotHoldTime) / kShotReturnTime, 0.0f, 1.0f);
		shotPoseWeight_ = 1.0f - SmoothPose(returnProgress);
	}

	const float stride = std::sin(walkPhase_);
	const float lift = std::cos(walkPhase_);
	const float bob = std::abs(lift) * 0.20f * walkBlend_;
	for (std::size_t i = 0; i < visualParts_.size(); ++i) {
		const auto& setting = kWalkParts[i];
		Vector3 position = setting.pivot;
		Vector3 rotation{};
		switch (setting.kind) {
		case WalkPart::Body:
			position.y += bob;
			rotation.z = stride * 0.045f * walkBlend_;
			break;
		case WalkPart::Arm: {
			position.y += bob;
			const float walkSwing = -setting.side * stride * 0.40f * walkBlend_;
			// 下に伸びる両腕を、肩を支点にローカル+Zへ持ち上げる。
			rotation.x = std::lerp(walkSwing, -std::numbers::pi_v<float> * 0.5f, shotPoseWeight_);
			break;
		}
		case WalkPart::Boot:
			position.z += setting.side * stride * 0.78f * walkBlend_;
			position.y += (std::max)(0.0f, setting.side * lift) * 0.52f * walkBlend_;
			break;
		}
		if (arrival) {
			// 胴と腕で着地の衝撃を受け、接地後はブーツを床に据えたままにする。
			const float flutter = std::sin(arrival->time * 13.0f + setting.side * 0.9f);
			if (setting.kind != WalkPart::Boot) {
				position.y -= 0.97f * arrival->compression;
				position.z += 0.46f * arrival->compression;
				rotation.x += 0.24f * arrival->compression;
			}
			if (setting.kind == WalkPart::Arm) {
				rotation.x += (0.43f + 0.16f * flutter) * arrival->airflow
					- 0.69f * arrival->brace - 0.42f * arrival->compression;
				rotation.z += setting.side * (0.72f * arrival->airflow + 0.37f * arrival->brace);
			}
			if (setting.kind == WalkPart::Boot) {
				position.y += (0.34f + 0.12f * flutter) * arrival->airflow;
				position.z += setting.side * 0.45f * arrival->airflow;
				rotation.x -= 0.30f * arrival->airflow;
			}
		}
		visualParts_[i]->SetTranslate(position);
		visualParts_[i]->SetRotate(rotation);
		visualParts_[i]->Update();
	}
}

void Player::Draw(TKM::DirectXCommon* dxCommon) {

	// プレイヤー本体の描画（無敵点滅中やHP0時は非表示）
	if (isVisible_ && object_) {
		for (const auto& part : visualParts_) {
			part->Draw(dxCommon);
		}
	}

	// 発射された弾の描画
	for (auto& bullet : bullets_) {
		bullet->Draw(dxCommon);
	}
}

#ifdef USE_IMGUI
void Player::ImGuiDebug() {
	// 1. 描画切り替え（Visible）
	ImGui::Checkbox("Visible", &isVisible_);
	ImGui::SliderFloat("移動速度", &moveSpeed_, 0.05f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

	ImGui::Separator();

	// 2. HP表示とテストボタン
	ImGui::Text("HP: %d / %d", hp_, maxHp_);
	if (invincibleTimer_ > 0) {
		ImGui::SameLine();
		ImGui::Text("(Invincible: %d)", invincibleTimer_);
	}

	if (ImGui::Button("Damage -1")) {
		Damage(1);
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset HP")) {
		hp_ = maxHp_;
		invincibleTimer_ = 0;
		isVisible_ = true;
	}

	ImGui::Separator();

	// 3. 体温ゲージ（36.0℃ ～ 42.0℃、42.0℃でHP -1）確認
	bool tempChangeEnabled = IsTempChangeEnabled();
	if (ImGui::Checkbox("Enable Body Temp Change", &tempChangeEnabled)) {
		SetTempChangeEnabled(tempChangeEnabled);
	}
	ImGui::DragFloat("Cool Down Delay (sec)", &coolDownDelay_, 0.1f, 0.0f, 10.0f, "%.1f");

	const float gaugeRatio = GetMoveGaugeRatio();
	const float bodyTemp = GetBodyTemperature();
	ImGui::Text("Body Temp: %.1f C (%.1f - %.1f C)", bodyTemp, kMinBodyTemp, kMaxBodyTemp);

	if (isTempChangeEnabled_ && moveGauge_ > 0.0f && coolDownDelayTimer_ < coolDownDelay_) {
		ImGui::Text("Cool Down Starts In: %.1f sec", coolDownDelay_ - coolDownDelayTimer_);
	}

	if (bodyTemp >= 40.8f) {
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.2f, 0.2f, 1.0f));
	}
	else if (bodyTemp >= 38.5f) {
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.6f, 0.1f, 1.0f));
	}
	else {
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.2f, 0.8f, 0.4f, 1.0f));
	}

	char tempOverlay[32];
	snprintf(tempOverlay, sizeof(tempOverlay), "%.1f C", bodyTemp);
	ImGui::ProgressBar(gaugeRatio, ImVec2(-1.0f, 0.0f), tempOverlay);
	ImGui::PopStyleColor();

	if (ImGui::Button("Cool Down (36.0 C)")) {
		moveGauge_ = 0.0f;
		coolDownDelayTimer_ = 0.0f;
		overheatDamageTimer_ = 0.0f;
	}

	ImGui::Separator();

	// 4. 位置（Position）
	float p[3] = { pos_.x, pos_.y, pos_.z };
	if (ImGui::DragFloat3("Position", p, 0.1f)) {
		pos_ = { p[0], p[1], p[2] };
	}

	// 5. 回転（Rotation）
	float r[3] = { rotation_.x, rotation_.y, rotation_.z };
	if (ImGui::DragFloat3("Rotation", r, 0.01f)) {
		SetRotation({ r[0], r[1], r[2] });
	}

	// 6. 拡大縮小（Scale）
	float s[3] = { size_.x, size_.y, size_.z };
	if (ImGui::DragFloat3(
		"Scale",
		s,
		0.01f,
		0.001f,
		10.0f,
		"%.3f"
	)) {
		size_ = { s[0], s[1], s[2] };
	}

	ImGui::Separator();

	// 7. リセットボタン
	if (ImGui::Button("Reset Transform")) {
		pos_ = { 0.0f, 0.0f, 0.0f };
		SetRotation({ 0.0f, 0.0f, 0.0f });
		size_ = { 0.5f, 0.5f, 0.5f };
		hp_ = maxHp_;
		invincibleTimer_ = 0;
		moveGauge_ = 0.0f;
		coolDownDelayTimer_ = 0.0f;
		overheatDamageTimer_ = 0.0f;
		isVisible_ = true;
	}
}
#endif