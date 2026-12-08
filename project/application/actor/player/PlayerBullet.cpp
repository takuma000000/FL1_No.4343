#include "PlayerBullet.h"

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
	// 敵との命中判定は各軸で比較するため、弾の判定範囲を軸平行の箱で表示する。
	const float diameter = GetRadius() * 2.0f;
	TKM::LineRenderer::GetInstance()->AddAABB(
		GetPos(), { diameter, diameter, diameter }, { 0.25f, 0.8f, 1.0f, 1.0f });
#endif
}
