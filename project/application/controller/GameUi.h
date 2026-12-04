#pragma once

#include "SpriteSettings.h"

//=============================================================
// GameUiクラス
// ゲームシーンのUIを管理し、入力などに応じて表示を更新する。
//=============================================================
class GameUi {
public:
	/// <summary>
	/// GAMEの配置を読み込み、キー表示に使うスプライトを登録します。
	/// </summary>
	void Initialize(TKM::DirectXCommon* dxCommon);
	/// <summary>
	/// 入力状態を表示に反映してから、配置済みスプライトを更新します。
	/// </summary>
	void Update();
	/// <summary>
	/// 3Dシーンの描画前に背景UIを描画します。
	/// </summary>
	void DrawBack();
	/// <summary>
	/// 3Dシーンの描画後に前面UIを描画します。
	/// </summary>
	void DrawFront();
	/// <summary>
	/// キー表示の参照を解除し、読み込んだUIを解放します。
	/// </summary>
	void Finalize();

private:
	// layout_ が所有するスプライトと、入力キー・通常色の組。
	struct KeyIndicator {
		TKM::Sprite* sprite;
		unsigned char key;
		Vector4 normalColor;
	};

	/// <summary>
	/// 押下中は対応する画像を青くし、離したら配置データの色に戻します。
	/// </summary>
	void UpdateKeyIndicators();

	// UIエディタで保存した配置と、描画するスプライト本体。
	SpriteSettings layout_;
	std::vector<KeyIndicator> keyIndicators_;
};
