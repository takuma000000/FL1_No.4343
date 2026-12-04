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
	void Update();
	void DrawBack();
	void DrawFront();
	bool SaveLayout();
	bool CanRestorePlacement(const TKM::Sprite* sprite) const;
	void RestorePlacement(TKM::Sprite* sprite);
	TKM::Sprite* AddSprite(const std::string& texture, Vector2 position);
	bool RemoveSprite(TKM::Sprite* sprite);
	bool IsBackground(const TKM::Sprite* sprite) const;
	void SetBackground(const TKM::Sprite* sprite, bool background);
	void BringToFront(const TKM::Sprite* sprite);
	const std::string& GetDisplayName(const TKM::Sprite* sprite) const;
	std::vector<TKM::Sprite*> GetSpritesInDrawOrder() const;
	const std::string& GetMessage() const { return message_; }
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
