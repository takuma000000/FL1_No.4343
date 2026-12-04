#include "SpriteSettings.h"

#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WindowsAPI.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace {
	namespace fs = std::filesystem;
	const fs::path kTextureRoot = "resources/texture";

	bool IsSupportedImage(const fs::path& path) {
		auto extension = path.extension().string();
		std::transform(extension.begin(), extension.end(), extension.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp";
	}
}

std::vector<std::string> SpriteSettings::FindTextures() {
	std::vector<std::string> textures;
	std::error_code error;
	fs::recursive_directory_iterator iterator(kTextureRoot, fs::directory_options::skip_permission_denied, error);
	const fs::recursive_directory_iterator end;
	while (!error && iterator != end) {
		const auto status = iterator->symlink_status(error);
		if (!error && fs::is_regular_file(status) && IsSupportedImage(iterator->path())) {
			const auto utf8 = iterator->path().lexically_relative(kTextureRoot).generic_u8string();
			textures.emplace_back(utf8.begin(), utf8.end());
		}
		if (!error) {
			iterator.increment(error);
		}
	}
	std::sort(textures.begin(), textures.end());
	return textures;
}

std::unique_ptr<TKM::Sprite> SpriteSettings::CreateSprite(const std::string& texture, Vector2 position, const std::string& id) {
	auto sprite = std::make_unique<TKM::Sprite>();
	sprite->SetEditorEnabled(id.empty());
	sprite->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, texture);
	if (!id.empty()) {
		sprite->SetEditorName(id);
		sprite->SetEditorEnabled(true);
	}
	const auto& metadata = TKM::TextureManager::GetInstance()->GetMetadata(texture);
	const Vector2 size{ static_cast<float>(metadata.width), static_cast<float>(metadata.height) };
	sprite->SetPosition(position);
	sprite->SetAnchorPoint({ 0.5f, 0.5f });
	sprite->SetAutoAdjustTextureSize(false);
	sprite->SetTextureSize(size);
	sprite->SetSize(size);
	return sprite;
}

void SpriteSettings::Initialize(TKM::DirectXCommon* dxCommon) {
	dxCommon_ = dxCommon;
	const Vector2 center{
		static_cast<float>(TKM::WindowsAPI::GetClientWidth()) * 0.5f,
		static_cast<float>(TKM::WindowsAPI::GetClientHeight()) * 0.5f
	};
	logo_ = CreateSprite("./resources/texture/TKMAX_logo.png", center);
	checker_ = CreateSprite("./resources/texture/uvChecker.png", center);

	spriteSave_.SetSettingsPath("resources/data/GAME_SPRITE.json");
#ifdef USE_IMGUI
	spriteEditor_.SetSpriteSave(&spriteSave_);
#endif

	canSave_ = spriteSave_.LoadPlacedSprites();
	if (canSave_) {
		const auto& placed = spriteSave_.GetPlacedSprites();
		const auto textures = placed.empty() ? std::vector<std::string>{} : FindTextures();
		for (const auto& entry : placed) {
			if (!std::binary_search(textures.begin(), textures.end(), entry.texture)
				|| !CreatePlacedSprite(entry, center)) {
				canSave_ = false;
				message_ = "画像を読み込めません: " + entry.texture;
			}
		}
	} else {
		message_ = spriteSave_.GetSettingsMessage();
	}

	SynchronizeSprites();
	std::error_code error;
	const bool layoutExists = fs::exists("resources/data/GAME_SPRITE.json", error);
	if (error || (layoutExists && !spriteSave_.LoadSettings())) {
		canSave_ = false;
		message_ = spriteSave_.GetSettingsMessage();
	}
#ifdef USE_IMGUI
	if (!canSave_) {
		spriteEditor_.SetSpriteSave(nullptr);
	}
#endif
	Update();
}

TKM::Sprite* SpriteSettings::CreatePlacedSprite(TKM::SpriteSave::PlacedSprite data, Vector2 position) {
	const std::string path = "./resources/texture/" + data.texture;
	if (!TKM::TextureManager::GetInstance()->TryLoadTexture(path)) {
		return nullptr;
	}
	auto sprite = CreateSprite(path, position, data.id);
	auto* result = sprite.get();
	placed_.push_back({ std::move(data), std::move(sprite) });
	return result;
}

TKM::Sprite* SpriteSettings::AddSprite(const std::string& texture, Vector2 position) {
	const auto textures = FindTextures();
	if (!std::binary_search(textures.begin(), textures.end(), texture)) {
		message_ = "素材が見つかりません: " + texture;
		return nullptr;
	}
	std::string id;
	do {
		id = "UI#" + std::to_string(nextId_++);
	} while (std::any_of(placed_.begin(), placed_.end(), [&](const auto& entry) { return entry.data.id == id; }));
	auto* sprite = CreatePlacedSprite({ id, texture }, position);
	message_ = sprite ? "" : "画像を読み込めません: " + texture;
	return sprite;
}

bool SpriteSettings::IsPlacedSprite(const TKM::Sprite* sprite) const {
	return std::any_of(placed_.begin(), placed_.end(),
		[sprite](const auto& entry) { return entry.sprite.get() == sprite; });
}

const std::string& SpriteSettings::GetDisplayName(const TKM::Sprite* sprite) const {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	return entry == placed_.end() ? sprite->GetEditorName() : entry->data.texture;
}

bool SpriteSettings::RemoveSprite(TKM::Sprite* sprite) {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	if (entry == placed_.end()) {
		return false;
	}
	spriteSave_.UnregisterSprite(entry->data.id);
	spriteEditor_.UnregisterSprite(entry->data.id);
	registeredSprites_.erase(sprite);
	placed_.erase(entry);
	return true;
}

bool SpriteSettings::SaveLayout() {
	if (!canSave_) {
		message_ = "既存の配置を読み込めなかったため保存できません。";
		return false;
	}
	SynchronizeSprites();
	std::vector<TKM::SpriteSave::PlacedSprite> data;
	for (const auto& entry : placed_) {
		data.push_back(entry.data);
	}
	spriteSave_.SetPlacedSprites(std::move(data));
	const bool saved = spriteSave_.SaveSettings();
	message_ = spriteSave_.GetSettingsMessage();
	return saved;
}

std::vector<TKM::Sprite*> SpriteSettings::GetSpritesInDrawOrder() const {
	std::vector<TKM::Sprite*> sprites{ logo_.get(), checker_.get() };
	for (const auto& entry : placed_) {
		sprites.push_back(entry.sprite.get());
	}
	return sprites;
}

void SpriteSettings::Update() {
	logo_->Update();
	checker_->Update();
	for (const auto& entry : placed_) {
		entry.sprite->Update();
	}
}

void SpriteSettings::DrawBack() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	logo_->Draw();
}

void SpriteSettings::DrawFront() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	checker_->Draw();
	for (const auto& entry : placed_) {
		entry.sprite->Draw();
	}
}

void SpriteSettings::Finalize() {
	registeredSprites_.clear();
	spriteEditor_.Clear();
	spriteSave_.Clear();
	placed_.clear();
	checker_.reset();
	logo_.reset();
}

void SpriteSettings::ImGuiDebug() {
#ifdef USE_IMGUI
	// 実行中に追加・削除されたスプライトも自動で反映する
	SynchronizeSprites();
	spriteEditor_.ImGuiDebug();
#endif
}

void SpriteSettings::SynchronizeSprites() {
	const auto& activeSprites = TKM::Sprite::GetActiveSprites();

	// 破棄済みのスプライトを編集・保存対象から解除する
	for (auto iterator = registeredSprites_.begin();
		iterator != registeredSprites_.end();) {
		TKM::Sprite* sprite = iterator->first;
		const std::string id = iterator->second;

		if (std::find(activeSprites.begin(), activeSprites.end(), sprite)
			== activeSprites.end()
			|| sprite->GetEditorName() != id
			|| !sprite->IsEditorEnabled()) {
			spriteSave_.UnregisterSprite(id);
#ifdef USE_IMGUI
			spriteEditor_.UnregisterSprite(id);
#endif
			iterator = registeredSprites_.erase(iterator);
		} else {
			++iterator;
		}
	}

	// 新しく生成されたスプライトを編集・保存対象へ登録する
	for (TKM::Sprite* sprite : activeSprites) {
		if (!sprite
			|| sprite->GetEditorName().empty()
			|| !sprite->IsEditorEnabled()
			|| registeredSprites_.contains(sprite)) {
			continue;
		}

		const std::string id = sprite->GetEditorName();

		const bool saveRegistered = spriteSave_.RegisterSprite(
			id,
			[sprite]() {
				TKM::SpriteSave::Values values{};
				values.position_ = sprite->GetPosition();
				values.rotation_ = sprite->GetRotation();
				values.size_ = sprite->GetSize();
				values.color_ = sprite->GetColor();
				values.anchorPoint_ = sprite->GetAnchorPoint();
				values.isFlipX_ = sprite->GetIsFlipX();
				values.isFlipY_ = sprite->GetIsFlipY();
				return values;
			},
			[sprite](const TKM::SpriteSave::Values& values) {
				sprite->SetPosition(values.position_);
				sprite->SetRotation(values.rotation_);
				sprite->SetSize(values.size_);
				sprite->SetColor(values.color_);
				sprite->SetAnchorPoint(values.anchorPoint_);
				sprite->SetIsFlipX(values.isFlipX_);
				sprite->SetIsFlipY(values.isFlipY_);
			}
		);

		if (!saveRegistered) {
			continue;
		}

#ifdef USE_IMGUI
		const bool editorRegistered = spriteEditor_.RegisterSprite(
			id,
			sprite,
			[sprite]() {
				sprite->ImGuiDebug();
			}
		);

		if (!editorRegistered) {
			spriteSave_.UnregisterSprite(id);
			continue;
		}
#endif

		registeredSprites_.emplace(sprite, id);
	}
}
