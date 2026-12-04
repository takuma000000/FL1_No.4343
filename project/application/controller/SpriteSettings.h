#pragma once
#include "Sprite.h"
#include "SpriteEditor.h"
#include "SpriteSave.h"

#include <map>
#include <memory>
#include <vector>

//=============================================================
// SpriteSettingsクラス
// ゲーム内スプライトの保存・編集設定を管理するクラス。
// スプライト本体の所有権は持たない。
//=============================================================
class SpriteSettings {
public:
	/// <summary>
	/// スプライトの保存・編集設定を初期化します。
	/// </summary>
	void Initialize(TKM::DirectXCommon* dxCommon);
	void Update();
	void DrawBack();
	void DrawFront();
	bool SaveLayout();
	TKM::Sprite* AddSprite(const std::string& texture, Vector2 position);
	bool RemoveSprite(TKM::Sprite* sprite);
	bool IsPlacedSprite(const TKM::Sprite* sprite) const;
	const std::string& GetDisplayName(const TKM::Sprite* sprite) const;
	std::vector<TKM::Sprite*> GetSpritesInDrawOrder() const;
	const std::string& GetMessage() const { return message_; }
	static std::vector<std::string> FindTextures();

	/// <summary>
	/// スプライトの保存・編集設定を終了します。
	/// </summary>
	void Finalize();

	/// <summary>
	/// ImGuiでスプライト編集画面を表示します。
	/// </summary>
	void ImGuiDebug();

private:
	/// <summary>
	/// 現在存在するスプライトと編集・保存対象を同期します。
	/// </summary>
	void SynchronizeSprites();

	struct PlacedSprite {
		TKM::SpriteSave::PlacedSprite data;
		std::unique_ptr<TKM::Sprite> sprite;
	};

	TKM::Sprite* CreatePlacedSprite(TKM::SpriteSave::PlacedSprite data, Vector2 position);
	std::unique_ptr<TKM::Sprite> CreateSprite(const std::string& texture, Vector2 position, const std::string& id = {});

	TKM::DirectXCommon* dxCommon_ = nullptr;
	std::unique_ptr<TKM::Sprite> logo_;
	std::unique_ptr<TKM::Sprite> checker_;
	std::vector<PlacedSprite> placed_;
	std::string message_;
	bool canSave_ = true;
	int nextId_ = 1;

	TKM::SpriteSave spriteSave_;
	TKM::SpriteEditor spriteEditor_;
	std::map<TKM::Sprite*, std::string> registeredSprites_;
};
