#pragma once

#include "SpriteSettings.h"

class GameUi {
public:
	void Initialize(TKM::DirectXCommon* dxCommon);
	void Update();
	void DrawBack();
	void DrawFront();
	void Finalize();

private:
	struct KeyIndicator {
		TKM::Sprite* sprite;
		unsigned char key;
		Vector4 normalColor;
	};

	void UpdateKeyIndicators();

	SpriteSettings layout_;
	std::vector<KeyIndicator> keyIndicators_;
};
