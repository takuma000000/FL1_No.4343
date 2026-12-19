#pragma once
#include <dxcapi.h>
#include <wrl/client.h>

namespace TKM {
	// バックグラウンドでコンパイルした描画シェーダーを保持する。
	struct ShaderPair {
		Microsoft::WRL::ComPtr<IDxcBlob> vertex;
		Microsoft::WRL::ComPtr<IDxcBlob> pixel;
	};
}
