#pragma once
#include "MyGame.h"
#include "Object3d.h"
#include "FollowCamera.h"
#include "PlayerBullet.h"
#include <memory>
#include <list>
#include <vector>

class Input;
class Stage;

//=============================================================
// Playerクラス
// プレイヤーの移動、弾の発射、モデル描画と追従カメラを管理する。
//=============================================================
class Player {
public:
	Player();
	~Player();

	/// <summary>
	/// プレイヤーの描画オブジェクトを初期化します。
	/// </summary>
	void Initialize(TKM::DirectXCommon* dxCommon);
	/// <summary>
	/// 操作入力、プレイヤーと弾の状態、追従カメラを更新します。
	/// </summary>
	void Update(const Stage* stage = nullptr, bool allowShooting = true);
	/// <summary>
	/// プレイヤーと弾を描画します。
	/// </summary>
	void Draw(TKM::DirectXCommon* dxCommon);
	/// <summary>ゲームの状態を進めず、現在の姿勢を描画へ反映します。</summary>
	struct ArrivalPose {
		float airflow;
		float brace;
		float compression;
		float time;
	};
	void RefreshDrawPose(float distance = 0.0f, float deltaTime = 0.0f, const ArrivalPose* arrival = nullptr);

#ifdef USE_IMGUI
	void ImGuiDebug();
#endif

	void SetCamera(TKM::Camera* camera);

	// 追従させるメインカメラとオフセット距離の設定
	void SetFollowCamera(TKM::Camera* camera, const Vector3& offset) {
		followCamera_.Initialize(camera, offset);
		followCamera_.Update(pos_);
	}

	// 追従パラメータ専用の編集画面（通常カメラの最終座標とは分離）
	void ImGuiFollowCamera() { followCamera_.ImGuiDebug(pos_); }

	// ──────────────── ゲッター / セッター ────────────────
	const Vector3& GetPos() const { return pos_; }
	void SetPos(const Vector3& pos) { pos_ = pos; }

	const Vector3& GetRotation() const { return rotation_; }
	void SetRotation(const Vector3& rotation) { rotation_ = rotation; targetYaw_ = rotation.y; }

	const Vector3& GetScale() const { return size_; }
	void SetScale(const Vector3& scale) { size_ = scale; }

	const TKM::Object3d* GetObject3d() const { return object_.get(); }

	bool IsVisible() const { return isVisible_; }
	void SetVisible(bool isVisible) { isVisible_ = isVisible; }

	float GetMoveSpeed() const { return moveSpeed_; }
	void SetMoveSpeed(float speed) { moveSpeed_ = speed; }

	float GetForwardSpeed() const { return forwardSpeed_; }
	void SetForwardSpeed(float speed) { forwardSpeed_ = speed; }

	// 発射された弾のリストを取得（当たり判定などで使用）
	const std::list<std::unique_ptr<PlayerBullet>>& GetBullets() const { return bullets_; }

	// 弾の発射処理
	void Attack();

	// ──────────────── HP関連のゲッター / セッター / 操作 ────────────────
	int GetHp() const { return hp_; }
	int GetMaxHp() const { return maxHp_; }
	void SetMaxHp(int maxHp) {
		maxHp_ = maxHp;
		if (hp_ > maxHp_) {
			hp_ = maxHp_;
		}
	}

	// ダメージを受ける処理（無敵時間中は無効）
	void Damage(int amount = 1);

	// ──────────────── 移動ゲージ（体温）関連 ────────────────
	// 体温変化のON / OFF切り替え
	bool IsTempChangeEnabled() const { return isTempChangeEnabled_; }
	void SetTempChangeEnabled(bool enabled) {
		isTempChangeEnabled_ = enabled;
		if (!enabled) {
			coolDownDelayTimer_ = 0.0f;
			overheatDamageTimer_ = 0.0f;
		}
	}

	// 移動ゲージの割合を取得（0.0f ～ 1.0f：UIバーの長さ計算用）
	float GetMoveGaugeRatio() const {
		return (kMaxMoveGauge > 0.0f) ? (moveGauge_ / kMaxMoveGauge) : 0.0f;
	}
	// 現在の体温を取得（36.0℃ ～ 42.0℃）
	float GetBodyTemperature() const {
		return kMinBodyTemp + (kMaxBodyTemp - kMinBodyTemp) * GetMoveGaugeRatio();
	}
	float GetMoveGauge() const { return moveGauge_; }
	float GetMaxMoveGauge() const { return kMaxMoveGauge; }
	float GetMinBodyTemp() const { return kMinBodyTemp; }
	float GetMaxBodyTemp() const { return kMaxBodyTemp; }

	float GetHpRatio() const {
		return (maxHp_ > 0) ? (static_cast<float>(hp_) / static_cast<float>(maxHp_)) : 0.0f;
	}

private:
	// 実移動距離から足運びを進め、停止時は立ち姿に戻す。
	/// <summary>射撃後の経過時間から冷却と過熱ダメージを更新します。</summary>
	void UpdateBodyTemperature(float deltaTime);
	void UpdateVisualPose(float distance, float deltaTime, const ArrivalPose* arrival);

	// 弾生成・描画カメラ受け渡し用に保持するポインタ
	TKM::DirectXCommon* dxCommon_ = nullptr;
	TKM::Camera* camera_ = nullptr;

	Vector3 pos_;
	Vector3 rotation_;
	float targetYaw_ = 0.0f; // 移動方向に向くための目標角度
	Vector3 size_;

	float moveSpeed_ = 0.45f;     // 上下左右の移動速度
	float forwardSpeed_ = 0.5f;  // 奥（+Z方向）へ進む速度
	bool isVisible_ = true;

	// 判定用の全身モデルをルートにし、描画パーツだけを子として動かす。
	std::unique_ptr<TKM::Object3d> object_ = nullptr;
	std::vector<std::unique_ptr<TKM::Object3d>> visualParts_;
	float walkPhase_ = 0.0f;
	float walkBlend_ = 0.0f;
	float shotPoseTime_ = 0.0f;   // 最後の発射からの経過秒
	float shotPoseStart_ = 0.0f;  // 発射時点の腕の伸び
	float shotPoseWeight_ = 0.0f; // 歩行中の腕から射撃姿勢への補間率

	// 追従対象カメラと相対オフセット
	TKM::FollowCamera followCamera_;
	Vector3 cameraOffset_ = { 0.0f, 0.0f, -60.0f };

	// 発射中の弾リスト
	std::list<std::unique_ptr<PlayerBullet>> bullets_;
	float bulletSpeed_ = 1.5f;   // 弾のスピード
	int shotCooldown_ = 0;       // 連射クールタイム用カウンタ

	// HP・無敵時間関連
	int maxHp_ = 5;              // 最大HP
	int hp_ = 5;                 // 現在のHP
	int invincibleTimer_ = 0;    // ダメージ後の無敵フレーム残り時間
	static constexpr int kMaxInvincibleTime = 60; // 被弾後の無敵時間（60フレーム = 約1秒）

	// 移動ゲージ（体温：36.0℃ ～ 42.0℃、42.0℃でダメージ）
	bool isTempChangeEnabled_ = true;                // 体温変化のON / OFFフラグ
	float moveGauge_ = 0.0f;                         // 現在のゲージ量（0.0 ～ 10.0）
	float coolDownDelayTimer_ = 0.0f;                // 最後の射撃から冷却が始まるまでの経過時間（秒）
	float coolDownDelay_ = 0.7f;                     // 最後の射撃から体温が下がり始めるまでの待機時間（秒）
	static constexpr float kMaxMoveGauge = 10.0f;    // ゲージ最大値（10.0で満タン）
	static constexpr float kMinBodyTemp = 36.0f;     // 平熱（ゲージ 0% 時）
	static constexpr float kMaxBodyTemp = 42.0f;     // 限界体温（ゲージ 100% 時）

	float overheatDamageTimer_ = 0.0f;               // 体温マックス時の連続ダメージ間隔タイマー（秒）
	static constexpr float kOverheatDamageInterval = 1.5f; // マックス到達後、1ダメージ受ける間隔（秒）

};