#pragma once

#include "Sprite.h"

#include <array>

//=============================================================
// ゲーム開始時のミッション表示とループアニメーションを管理する。
//=============================================================
class MissionOverlay {
public:
	/// <summary>文字盤とアニメーション用のスプライトを準備します。</summary>
	void Initialize(TKM::DirectXCommon* dxCommon);

	/// <summary>経過時間に応じてデモの各スプライトを更新します。</summary>
	void Update(float deltaTime);

	/// <summary>スペースを押した後、パネルの浄化演出を開始します。</summary>
	void BeginDismiss();
	bool IsDismissing() const { return dismissing_; }
	bool IsDismissed() const;

	/// <summary>ゲーム画面の手前にミッションを描画します。</summary>
	void Draw();

private:
	TKM::Sprite missionPanel_;
	TKM::Sprite missionRoute_;
	TKM::Sprite missionPlayer_;
	TKM::Sprite missionShot_;
	std::array<TKM::Sprite, 5> missionViruses_;
	float missionTime_ = 0.0f;
	float dismissTime_ = 0.0f;
	bool dismissing_ = false;
};
