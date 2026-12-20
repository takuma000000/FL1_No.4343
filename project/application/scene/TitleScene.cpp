#include "TitleScene.h"

#include "AudioManager.h"
#include "DeltaTimeManager.h"
#include "Input.h"
#include "ModelManager.h"
#include "SceneManager.h"
#include "TextureManager.h"

#include <cassert>

void TitleScene::Initialize() {
	assert(dxCommon_ && srvManager_);

	nextGame_ = std::make_unique<GameScene>(dxCommon_, srvManager_);
	gamePrepared_ = false;
	introStarted_ = false;
	transitionRequested_ = false;
	spriteSettings_.Initialize(dxCommon_, GetSceneName());
	intro_.Initialize(dxCommon_);
}

void TitleScene::Finalize() {
	spriteSettings_.Finalize();
	intro_.Finalize();
	TKM::TextureManager::GetInstance()->Finalize();
	// タイトル上で先読みしたBGMは引き継ぎ、プレビューなどの再生だけを止める。
	TKM::AudioManager::GetInstance()->StopAllSounds();
	TKM::ModelManager::GetInstance()->Finalize();
}

void TitleScene::Update() {
	if (!introStarted_ && sceneManager_ && !sceneManager_->IsTransitioning()
		&& TKM::Input::GetInstance()->TriggerKey(DIK_SPACE)) {
		introStarted_ = true;
		nextGame_->BeginPreload();
	}
	if (introStarted_ && !gamePrepared_) {
		gamePrepared_ = nextGame_->PreloadNextResource();
	}

	const float introDelta = introStarted_ && !transitionRequested_
		? TKM::DeltaTimeManager::GetInstance()->GetDeltaTime() : 0.0f;
	intro_.Update(introDelta);
	spriteSettings_.Update();

	if (introStarted_ && gamePrepared_ && !transitionRequested_ && intro_.IsFinished()
		&& !sceneManager_->IsTransitioning()) {
		transitionRequested_ = true;
		sceneManager_->ChangeScene(std::move(nextGame_), TKM::SceneTransition::Type::Iris);
	}
}

void TitleScene::Draw() {
	DrawBack();
	Draw3D();
	DrawSprite();
}

void TitleScene::Draw3D() {
	intro_.Draw3D();
}

void TitleScene::DrawSprite() {
	if (!introStarted_) { spriteSettings_.DrawFront(); }
	intro_.DrawEffects();
}

void TitleScene::DrawBack() {
	if (!introStarted_) { spriteSettings_.DrawBack(); }
}
