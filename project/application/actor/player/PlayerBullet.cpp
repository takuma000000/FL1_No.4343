#include "PlayerBullet.h"
#include "AABB.h"

#ifdef _DEBUG
#include "LineRenderer.h"
#endif

void PlayerBullet::Initialize(TKM::DirectXCommon* dxCommon, const Vector3& position, const Vector3& velocity) {
	pos_ = position;
	velocity_ = velocity;
	isAlive_ = true;
	lifeTimer_ = 0;

	object_ = std::make_unique<TKM::Object3d>();
	object_->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon);
	// ※プロジェクト内にある弾用モデル（またはsphere.objなど）に書き換えてください
	object_->SetModel("playerBullet/playerBullet.obj");
	object_->SetScale({ 0.7f, 0.7f, 0.7f });
	object_->SetTranslate(pos_);
	object_->SetRotate(rotation_);
	object_->Update();
	object_->CalculateWorldBounds(collisionCenter_, collisionSize_);
}

void PlayerBullet::Update() {
	if (!isAlive_) {
		return;
	}

	// 速度分だけ移動
	pos_.x += velocity_.x;
	pos_.y += velocity_.y;
	pos_.z += velocity_.z;

	// 縦方向に回転させる
	rotation_.x += rotateSpeed_.x;

	// 寿命カウント（一定時間経過で消滅）
	lifeTimer_++;
	if (lifeTimer_ >= kMaxLifeTime) {
		isAlive_ = false;
	}

	if (object_) {
		object_->SetTranslate(pos_);
		object_->SetRotate(rotation_);
		object_->Update();
		object_->CalculateWorldBounds(collisionCenter_, collisionSize_);
	}
}

void PlayerBullet::Draw(TKM::DirectXCommon* dxCommon) {
	if (!isAlive_) {
		return;
	}

	if (object_) {
		object_->Draw(dxCommon);
	}

#ifdef _DEBUG
	// 命中判定に使用するモデル境界をそのまま描画する。
	TKM::LineRenderer::GetInstance()->AddAABB(
		collisionCenter_, collisionSize_, { 0.25f, 0.8f, 1.0f, 1.0f });
#endif
}

bool PlayerBullet::IntersectsSphere(const Vector3& center, float radius) const {
	return isAlive_ && object_ && AABB(collisionCenter_, collisionSize_).IsCollidingWithSphere(center, radius);
}
