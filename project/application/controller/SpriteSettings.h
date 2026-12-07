#pragma once
#include "Sprite.h"
#include "SpriteSave.h"

#include <memory>
#include <vector>

//=============================================================
// SpriteSettingsクラス
// ゲーム内スプライトの保存・編集設定を管理するクラス。
// 配置済みのスプライトを所有し、背景と前面に分けて描画する。
//=============================================================
class SpriteSettings {
public:
	/// <summary>
	/// スプライトの保存・編集設定を初期化します。
	/// </summary>
	void Initialize(TKM::DirectXCommon* dxCommon, const std::string& sceneName);
	/// <summary>
	/// 配置済みのスプライトを更新します。
	/// </summary>
	void Update();
	/// <summary>
	/// 背景に設定されたスプライトを配置順に描画します。
	/// </summary>
	void DrawBack();
	/// <summary>
	/// 前面に設定されたスプライトを配置順に描画します。
	/// </summary>
	void DrawFront();
	/// <summary>
	/// 対象シーンの配置を保存し、成功時に配置を戻す基準を更新します。
	/// </summary>
	bool SaveLayout();
	/// <summary>
	/// 選択したスプライトの配置が戻し先から変更されているかを返します。
	/// </summary>
	bool CanRestorePlacement(const TKM::Sprite* sprite) const;
	/// <summary>
	/// 選択したスプライトの位置・サイズ・回転・背景設定を元に戻します。
	/// </summary>
	void RestorePlacement(TKM::Sprite* sprite);
	/// <summary>
	/// 素材を指定位置に配置します。素材を読み込めない場合はnullptrを返します。
	/// </summary>
	TKM::Sprite* AddSprite(const std::string& texture, Vector2 position);
	/// <summary>
	/// 指定したスプライトを配置と保存対象から外します。
	/// </summary>
	bool RemoveSprite(TKM::Sprite* sprite);
	/// <summary>
	/// 指定したスプライトが背景に設定されているかを返します。
	/// </summary>
	bool IsBackground(const TKM::Sprite* sprite) const;
	/// <summary>
	/// 指定したスプライトを背景または前面に設定します。
	/// </summary>
	void SetBackground(const TKM::Sprite* sprite, bool background);
	/// <summary>
	/// 前面のスプライトを同じレイヤーの最前面に移動します。
	/// </summary>
	void BringToFront(const TKM::Sprite* sprite);
	/// <summary>
	/// 配置情報に記録された素材ルートからの相対パスを返します。
	/// </summary>
	const std::string& GetTexturePath(const TKM::Sprite* sprite) const;
	/// <summary>
	/// スプライトを背景、前面の順に並べて返します。
	/// </summary>
	std::vector<TKM::Sprite*> GetSpritesInDrawOrder() const;
	/// <summary>
	/// 配置の読み込みや保存結果をエディタに表示するためのメッセージを返します。
	/// </summary>
	const std::string& GetMessage() const { return message_; }
	/// <summary>
	/// 素材フォルダとそのサブフォルダにある対応画像を列挙します。
	/// </summary>
	static std::vector<std::string> FindTextures();

	/// <summary>
	/// スプライトの保存・編集設定を終了します。
	/// </summary>
	void Finalize();

private:
	void RegisterSprite(TKM::Sprite* sprite);

	struct Placement {
		Vector2 position;
		Vector2 size;
		float rotation;
		bool background;

		static Placement Capture(const TKM::Sprite& sprite, bool background);
		bool operator==(const Placement& other) const;
	};

	struct PlacedSprite {
		TKM::SpriteSave::PlacedSprite data;
		std::unique_ptr<TKM::Sprite> sprite;
		Placement originalPlacement;
	};

	TKM::Sprite* CreatePlacedSprite(TKM::SpriteSave::PlacedSprite data, Vector2 position);
	std::unique_ptr<TKM::Sprite> CreateSprite(const std::string& texture, Vector2 position, const std::string& id);

	TKM::DirectXCommon* dxCommon_ = nullptr;
	std::vector<PlacedSprite> placed_;
	std::string message_;
	bool canSave_ = true;
	int nextId_ = 1;

	TKM::SpriteSave spriteSave_;
};
