#define NOMINMAX
#include "MissionOverlay.h"
#include "SpriteCommon.h"
#include "WindowsAPI.h"

#include <algorithm>
#include <cmath>

namespace {
    constexpr float kMissionLoopTime = 4.0f;
    constexpr float kDismissDuration = 0.85f;
    constexpr Vector2 kMissionTargets[] = {
        { 460.0f, 289.0f },{ 552.0f, 363.0f },{ 644.0f, 287.0f },
        { 744.0f, 361.0f },{ 834.0f, 295.0f }
    };
}

void MissionOverlay::Initialize(TKM::DirectXCommon* dxCommon) {
    missionPanel_.SetEditorEnabled(false);
    missionPanel_.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon,
        "resources/texture/instructions/mission.png");
    missionPanel_.SetAnchorPoint({ 0.5f, 0.5f });
    const Vector2 screenSize{
        static_cast<float>(TKM::WindowsAPI::GetClientWidth()),
        static_cast<float>(TKM::WindowsAPI::GetClientHeight())
    };
    missionPanel_.SetAutoAdjustTextureSize(false);
    missionPanel_.SetTextureSize({ 1280.0f, 720.0f });
    missionPanel_.SetSize(screenSize);
    missionPanel_.SetPosition({ screenSize.x * 0.5f, screenSize.y * 0.5f });
    missionPanel_.Update();
    missionTime_ = 0.0f;
    dismissTime_ = 0.0f;
    dismissing_ = false;
    const auto initMissionSprite = [&](TKM::Sprite& sprite, const char* texture, Vector2 textureSize) {
        sprite.SetEditorEnabled(false);
        sprite.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, texture);
        sprite.SetAnchorPoint({ 0.5f, 0.5f });
        sprite.SetAutoAdjustTextureSize(false);
        sprite.SetTextureSize(textureSize);
        };
    initMissionSprite(missionRoute_, "resources/texture/instructions/mission_route.png", { 780.0f, 260.0f });
    missionRoute_.SetSize({ 780.0f * screenSize.x / 1280.0f, 260.0f * screenSize.y / 720.0f });
    missionRoute_.SetPosition({ screenSize.x * 0.5f, screenSize.y * 325.0f / 720.0f });
    missionRoute_.Update();
    initMissionSprite(missionPlayer_, "./resources/texture/instructions/player.png", { 192.0f, 192.0f });
    initMissionSprite(missionShot_, "./resources/texture/instructions/shot.png", { 128.0f, 48.0f });
    for (auto& virus : missionViruses_) {
        initMissionSprite(virus, "./resources/texture/instructions/virus.png", { 192.0f, 192.0f });
    }
    Update(0.0f);
}

void MissionOverlay::BeginDismiss() {
    dismissing_ = true;
}

bool MissionOverlay::IsDismissed() const {
    return dismissing_ && dismissTime_ >= kDismissDuration;
}

void MissionOverlay::Update(float deltaTime) {
    if (dismissing_) {
        if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
            dismissTime_ = (std::min)(dismissTime_ + deltaTime, kDismissDuration);
        }
        const float coverage = 1.0f - dismissTime_ / kDismissDuration;
        const auto& size = missionPanel_.GetSize();
        const float aspect = size.x / size.y;
        const auto purify = [coverage, aspect](TKM::Sprite& sprite) {
            sprite.SetCoverageMask(TKM::Sprite::CoverageMask::TexturedPurification, coverage, aspect);
            };
        purify(missionPanel_);
        purify(missionRoute_);
        purify(missionPlayer_);
        purify(missionShot_);
        for (auto& virus : missionViruses_) {
            purify(virus);
        }
        return;
    }
    if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
        missionTime_ = std::fmod(missionTime_ + deltaTime, kMissionLoopTime);
    }
    const float t = missionTime_ / kMissionLoopTime;
    const Vector2 scale{ missionPanel_.GetSize().x / 1280.0f, missionPanel_.GetSize().y / 720.0f };
    const auto pose = [&](TKM::Sprite& sprite, Vector2 position, Vector2 size, float alpha) {
        sprite.SetPosition({ position.x * scale.x, position.y * scale.y });
        sprite.SetSize({ size.x * scale.x, size.y * scale.y });
        sprite.SetColor({ 1.0f, 1.0f, 1.0f, alpha });
        sprite.Update();
        };
    const Vector2 player{
        std::lerp(332.0f, 961.0f, std::clamp((t - 0.06f) / 0.88f, 0.0f, 1.0f)),
        325.0f + 14.0f * std::sin(t * 18.0f)
    };
    const float loopAlpha = (std::min)(std::clamp(t / 0.05f, 0.0f, 1.0f),
        std::clamp((1.0f - t) / 0.055f, 0.0f, 1.0f));
    pose(missionPlayer_, player, { 62.0f, 62.0f }, loopAlpha);
    Vector2 shotPos{};
    float shotAlpha = 0.0f;
    for (std::size_t i = 0; i < missionViruses_.size(); ++i) {
        const auto& target = kMissionTargets[i];
        const float age = t - (0.20f + 0.12f * static_cast<float>(i));
        const float burst = std::clamp(age / 0.09f, 0.0f, 1.0f);
        const float size = 49.0f + std::sin(t * 22.0f + static_cast<float>(i)) * 4.0f + burst * 28.0f;
        pose(missionViruses_[i], target, { size, size }, (1.0f - burst) * loopAlpha);
        if (age >= -0.08f && age < 0.0f) {
            const float progress = (age + 0.08f) / 0.08f;
            shotPos = { std::lerp(player.x + 15.0f, target.x, progress),
                std::lerp(player.y, target.y, progress) };
            missionShot_.SetRotation(std::atan2(target.y - player.y, target.x - player.x - 15.0f));
            shotAlpha = loopAlpha;
        }
    }
    pose(missionShot_, shotPos, { 45.0f, 13.0f }, shotAlpha);
}

void MissionOverlay::Draw() {
    TKM::SpriteCommon::GetInstance()->DrawSetCommon();
    missionPanel_.Draw();
    missionRoute_.Draw();
    for (auto& virus : missionViruses_) {
        virus.Draw();
    }
    missionPlayer_.Draw();
    missionShot_.Draw();
}
