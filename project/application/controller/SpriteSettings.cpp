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

SpriteSettings::Placement SpriteSettings::Placement::Capture(const TKM::Sprite& sprite, bool background) {
	return { sprite.GetPosition(), sprite.GetSize(), sprite.GetRotation(), background };
}

bool SpriteSettings::Placement::operator==(const Placement& other) const {
	return position.x == other.position.x && position.y == other.position.y
		&& size.x == other.size.x && size.y == other.size.y
		&& rotation == other.rotation && background == other.background;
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
	sprite->SetEditorEnabled(false);
	sprite->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, texture);
	sprite->SetEditorName(id);
	sprite->SetEditorEnabled(true);
	const auto& metadata = TKM::TextureManager::GetInstance()->GetMetadata(texture);
	const Vector2 size{ static_cast<float>(metadata.width), static_cast<float>(metadata.height) };
	sprite->SetPosition(position);
	sprite->SetAnchorPoint({ 0.5f, 0.5f });
	sprite->SetAutoAdjustTextureSize(false);
	sprite->SetTextureSize(size);
	sprite->SetSize(size);
	return sprite;
}

void SpriteSettings::Initialize(TKM::DirectXCommon* dxCommon, const std::string& sceneName) {
	dxCommon_ = dxCommon;
	const Vector2 center{
		static_cast<float>(TKM::WindowsAPI::GetClientWidth()) * 0.5f,
		static_cast<float>(TKM::WindowsAPI::GetClientHeight()) * 0.5f
	};
	auto filePrefix = sceneName;
	std::transform(filePrefix.begin(), filePrefix.end(), filePrefix.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	const std::string settingsPath = "resources/data/" + filePrefix + "Sprite.json";
	spriteSave_.SetSettingsPath(settingsPath);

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

	std::error_code error;
	const bool layoutExists = fs::exists(settingsPath, error);
	if (error || (layoutExists && !spriteSave_.LoadSettings())) {
		canSave_ = false;
		message_ = spriteSave_.GetSettingsMessage();
	}
	for (auto& entry : placed_) {
		entry.originalPlacement = Placement::Capture(*entry.sprite, entry.data.background);
	}
	Update();
}

TKM::Sprite* SpriteSettings::CreatePlacedSprite(TKM::SpriteSave::PlacedSprite data, Vector2 position) {
	const std::string path = "./resources/texture/" + data.texture;
	if (!TKM::TextureManager::GetInstance()->TryLoadTexture(path)) {
		return nullptr;
	}
	auto sprite = CreateSprite(path, position, data.id);
	auto* result = sprite.get();
	const auto originalPlacement = Placement::Capture(*sprite, data.background);
	placed_.push_back({ std::move(data), std::move(sprite), originalPlacement });
	RegisterSprite(result);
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

bool SpriteSettings::IsBackground(const TKM::Sprite* sprite) const {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	return entry != placed_.end() && entry->data.background;
}

void SpriteSettings::SetBackground(const TKM::Sprite* sprite, bool background) {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	if (entry != placed_.end()) {
		entry->data.background = background;
	}
}

void SpriteSettings::BringToFront(const TKM::Sprite* sprite) {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	if (entry != placed_.end() && !entry->data.background) {
		std::rotate(entry, entry + 1, placed_.end());
	}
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
	placed_.erase(entry);
	return true;
}

bool SpriteSettings::CanRestorePlacement(const TKM::Sprite* sprite) const {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	return entry != placed_.end()
		&& !(Placement::Capture(*entry->sprite, entry->data.background) == entry->originalPlacement);
}

void SpriteSettings::RestorePlacement(TKM::Sprite* sprite) {
	const auto entry = std::find_if(placed_.begin(), placed_.end(),
		[sprite](const auto& item) { return item.sprite.get() == sprite; });
	if (entry == placed_.end()) {
		return;
	}

	const auto& original = entry->originalPlacement;
	sprite->SetPosition(original.position);
	sprite->SetSize(original.size);
	sprite->SetRotation(original.rotation);
	entry->data.background = original.background;
}

bool SpriteSettings::SaveLayout() {
	if (!canSave_) {
		message_ = "既存の配置を読み込めなかったため保存できません。";
		return false;
	}
	std::vector<TKM::SpriteSave::PlacedSprite> data;
	for (const auto& entry : placed_) {
		data.push_back(entry.data);
	}
	spriteSave_.SetPlacedSprites(std::move(data));
	const bool saved = spriteSave_.SaveSettings();
	if (saved) {
		for (auto& entry : placed_) {
			entry.originalPlacement = Placement::Capture(*entry.sprite, entry.data.background);
		}
	}
	message_ = spriteSave_.GetSettingsMessage();
	return saved;
}

std::vector<TKM::Sprite*> SpriteSettings::GetSpritesInDrawOrder() const {
	std::vector<TKM::Sprite*> sprites;
	sprites.reserve(placed_.size());
	for (bool background : { true, false }) {
		for (const auto& entry : placed_) {
			if (entry.data.background == background) {
				sprites.push_back(entry.sprite.get());
			}
		}
	}
	return sprites;
}

void SpriteSettings::Update() {
	for (const auto& entry : placed_) {
		entry.sprite->Update();
	}
}

void SpriteSettings::DrawBack() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	for (const auto& entry : placed_) {
		if (entry.data.background) {
			entry.sprite->Draw();
		}
	}
}

void SpriteSettings::DrawFront() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	for (const auto& entry : placed_) {
		if (!entry.data.background) {
			entry.sprite->Draw();
		}
	}
}

void SpriteSettings::Finalize() {
	spriteSave_.Clear();
	placed_.clear();
}

void SpriteSettings::RegisterSprite(TKM::Sprite* sprite) {
	spriteSave_.RegisterSprite(
		sprite->GetEditorName(),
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
}
