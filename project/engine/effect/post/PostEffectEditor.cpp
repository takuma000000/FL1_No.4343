#define NOMINMAX
#include "PostEffectEditor.h"
#include "DirectXCommon.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "imgui.h"
#include "json.hpp"
#include "ParticleEffectSettings.h"
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>
#endif

namespace TKM {
	void PostEffectEditor::Finalize() {
		if (dxCommon_) { dxCommon_->SetPostEffectPreview(PostEffectPreview::Game); }
		dxCommon_ = nullptr;
	}
#ifdef USE_IMGUI
	namespace {
		namespace fs = std::filesystem;
		using Json = nlohmann::json;
		const fs::path kPresetDirectory = "resources/postEffects";
		constexpr std::array kEffectIds{
			"game", "none", "radialBlur", "ripple", "vignetting", "aura", "fog",
			"noise", "speedLine", "motionBlur", "comic"
		};
		static_assert(kEffectIds.size() == static_cast<size_t>(PostEffectPreview::Count));

		fs::path PresetPath(const std::string& name) {
			if (!ParticleEffectStore::IsValidName(name)) {
				throw std::runtime_error("名前には半角英数字・ハイフン・アンダースコアを使ってください。");
			}
			return kPresetDirectory / (name + ".json");
		}
	}

	// 保存と読み込みで同じ項目・入力範囲を使う。
	template<class Field>
	void PostEffectEditor::VisitPresetFields(PostEffectPreview effect, Field field) {
		switch (effect) {
		case PostEffectPreview::Ripple:
			field("centerX", center_.x, 0.0f, 1.0f);
			field("centerY", center_.y, 0.0f, 1.0f);
			field("duration", rippleDuration_, 0.1f, 5.0f);
			field("amplitude", rippleAmplitude_, 0.0f, 0.15f);
			break;
		case PostEffectPreview::Vignetting:
			field("red", vignetteColor_.x, 0.0f, 1.0f);
			field("green", vignetteColor_.y, 0.0f, 1.0f);
			field("blue", vignetteColor_.z, 0.0f, 1.0f);
			field("alpha", vignetteColor_.w, 0.0f, 1.0f);
			field("intensity", vignetteIntensity_, 0.0f, 2.0f);
			field("radius", vignetteRadius_, 0.0f, 1.0f);
			field("softness", vignetteSoftness_, 0.01f, 1.0f);
			break;
		case PostEffectPreview::Aura:
			field("centerX", center_.x, 0.0f, 1.0f);
			field("centerY", center_.y, 0.0f, 1.0f);
			field("size", auraSize_, 0.01f, 1.0f);
			field("intensity", auraIntensity_, 0.0f, 5.0f);
			field("red", auraColor_.x, 0.0f, 1.0f);
			field("green", auraColor_.y, 0.0f, 1.0f);
			field("blue", auraColor_.z, 0.0f, 1.0f);
			break;
		case PostEffectPreview::Fog:
			field("red", fogColor_.x, 0.0f, 1.0f);
			field("green", fogColor_.y, 0.0f, 1.0f);
			field("blue", fogColor_.z, 0.0f, 1.0f);
			field("density", fogDensity_, 0.0f, 8.0f);
			field("start", fogStart_, 0.0f, 0.98f);
			field("end", fogEnd_, fogStart_ + 0.01f, 1.0f);
			break;
		case PostEffectPreview::Noise:
			field("intensity", noiseIntensity_, 0.0f, 2.0f);
			break;
		case PostEffectPreview::SpeedLine:
			field("intensity", speedIntensity_, 0.0f, 2.0f);
			field("directionX", speedDirection_.x, -1.0f, 1.0f);
			field("directionY", speedDirection_.y, -1.0f, 1.0f);
			break;
		case PostEffectPreview::MotionBlur:
			field("strength", motionStrength_, 0.0f, 0.95f);
			break;
		case PostEffectPreview::Comic:
			field("outline", comicOutline_, false, true);
			field("toon", comicToon_, false, true);
			field("red", comicLineColor_.x, 0.0f, 1.0f);
			field("green", comicLineColor_.y, 0.0f, 1.0f);
			field("blue", comicLineColor_.z, 0.0f, 1.0f);
			field("alpha", comicLineColor_.w, 0.0f, 1.0f);
			field("lineWidth", comicLineWidth_, 1.0f, 5.0f);
			field("depthThreshold", comicDepthThreshold_, 0.001f, 0.1f);
			field("toonBlend", comicToonBlend_, 0.0f, 1.0f);
			field("shadeSteps", comicShadeSteps_, 2, 8);
			break;
		default: break;
		}
	}

	void PostEffectEditor::SavePreset(bool overwrite) {
		fs::path temporary;
		try {
			const auto path = PresetPath(presetName_.data());
			Json parameters = Json::object();
			// 霧の上下限を描画時と同じ条件にそろえる。
			if (GetSelection() == PostEffectPreview::Fog) {
				fogEnd_ = std::max(fogEnd_, fogStart_ + 0.01f);
			}
			VisitPresetFields(GetSelection(), [&](const char* key, auto value, auto low, auto high) {
				if (!std::isfinite(value) || value < low || value > high) {
					throw std::runtime_error("設定値が保存できる範囲を超えています。");
				}
				parameters[key] = value;
			});
			const Json document{
				{ "version", 1 }, { "effect", kEffectIds[selected_] }, { "parameters", parameters }
			};
			fs::create_directories(kPresetDirectory);
			wchar_t temporaryName[MAX_PATH]{};
			if (!GetTempFileNameW(kPresetDirectory.c_str(), L"fx", 0, temporaryName)) {
				throw std::runtime_error("一時ファイルを作成できませんでした。");
			}
			temporary = temporaryName;
			std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
			file << document.dump(4) << '\n';
			file.close();
			if (!file || !MoveFileExW(temporary.c_str(), path.c_str(),
				MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0))) {
				throw std::runtime_error("プリセットを書き込めませんでした。");
			}
			presetMessage_ = "プリセットを保存しました。";
		} catch (const std::exception& error) {
			std::error_code ignored;
			if (!temporary.empty()) { fs::remove(temporary, ignored); }
			presetMessage_ = error.what();
		}
	}

	void PostEffectEditor::LoadPreset(const std::string& name) {
		try {
			std::ifstream file(PresetPath(name));
			Json document;
			file >> document;
			if (!document.at("version").is_number_integer() || document.at("version") != 1) {
				throw std::runtime_error("未対応のプリセット形式です。");
			}
			const auto id = document.at("effect").get<std::string>();
			const auto found = std::find(kEffectIds.begin() + 1, kEffectIds.end(), id);
			const auto& parameters = document.at("parameters");
			if (found == kEffectIds.end() || !parameters.is_object()) {
				throw std::runtime_error("効果またはパラメータが無効です。");
			}
			const auto effect = static_cast<PostEffectPreview>(found - kEffectIds.begin());
			// すべての項目を検証するまで、表示中の設定を更新しない。
			auto loaded = *this;
			loaded.VisitPresetFields(effect, [&](const char* key, auto& value, auto low, auto high) {
				using Value = std::remove_reference_t<decltype(value)>;
				const auto& entry = parameters.at(key);
				if constexpr (std::is_same_v<Value, bool>) {
					value = entry.get<bool>();
				} else {
					const double number = entry.get<double>();
					const double checked = std::is_floating_point_v<Value> && std::abs(number) <= std::numeric_limits<float>::max()
						? static_cast<double>(static_cast<float>(number)) : number;
					if (!entry.is_number() || !std::isfinite(checked) || checked < low || checked > high
						|| (std::is_integral_v<Value> && !entry.is_number_integer())) {
						throw std::runtime_error("設定値が範囲外です。");
					}
					value = static_cast<Value>(number);
				}
			});
			loaded.Select(effect);
			loaded.presetName_.fill('\0');
			std::copy(name.begin(), name.end(), loaded.presetName_.begin());
			loaded.presetMessage_ = "プリセットを読み込みました。";
			*this = std::move(loaded);
		} catch (const std::exception&) {
			presetMessage_ = "プリセットを読み込めませんでした。";
		}
	}

	void PostEffectEditor::ImGuiPresets() {
		ImGui::SeparatorText("プリセット");
		ImGui::InputTextWithHint("##PresetName", "名前（半角英数字・_-）", presetName_.data(), presetName_.size());
		ImGui::BeginDisabled(GetSelection() == PostEffectPreview::Game || presetName_[0] == '\0');
		if (ImGui::Button("保存")) {
			try {
				if (fs::exists(PresetPath(presetName_.data()))) {
					ImGui::OpenPopup("プリセットを上書き");
				} else {
					SavePreset(false);
				}
			} catch (const std::exception& error) {
				presetMessage_ = error.what();
			}
		}
		ImGui::EndDisabled();
		if (ImGui::BeginPopupModal("プリセットを上書き", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("%s を上書きしますか？", presetName_.data());
			if (ImGui::Button("上書き")) {
				SavePreset(true);
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("キャンセル")) { ImGui::CloseCurrentPopup(); }
			ImGui::EndPopup();
		}

		if (ImGui::BeginCombo("読み込み", "プリセットを選択")) {
			std::vector<std::string> names;
			std::error_code error;
			for (fs::directory_iterator it(kPresetDirectory, error), end; !error && it != end; it.increment(error)) {
				if (it->is_regular_file(error) && it->path().extension() == ".json") {
					const auto utf8 = it->path().stem().u8string();
					const std::string name(utf8.begin(), utf8.end());
					if (ParticleEffectStore::IsValidName(name)) { names.push_back(name); }
				}
			}
			std::sort(names.begin(), names.end());
			if (names.empty()) { ImGui::TextDisabled("保存済みのプリセットはありません"); }
			for (const auto& name : names) {
				if (ImGui::Selectable(name.c_str())) { LoadPreset(name); }
			}
			ImGui::EndCombo();
		}
		if (!presetMessage_.empty()) { ImGui::TextWrapped("%s", presetMessage_.c_str()); }
	}
#endif

	void PostEffectEditor::ImGuiDebug() {
#ifdef USE_IMGUI
		ImGui::Begin("ポストエフェクト");
		const char* names[] = { "ゲームの設定", "なし", "ラジアルブラー", "波紋", "ビネット", "オーラ（画面効果）", "霧", "ノイズ", "スピード線", "モーションブラー", "漫画調（輪郭線＋トゥーン）" };
		static_assert(IM_ARRAYSIZE(names) == static_cast<int>(PostEffectPreview::Count));
		int previewIndex = selected_ - 1;
		if (ImGui::Combo("表示する効果", &previewIndex, names + 1, IM_ARRAYSIZE(names) - 1)) {
			Select(static_cast<PostEffectPreview>(previewIndex + 1));
		}
		ImGui::Checkbox("効果を適用", &previewEnabled_);
		ImGui::Separator();
		switch (static_cast<PostEffectPreview>(selected_)) {
		case PostEffectPreview::Game: ImGui::TextWrapped("ゲーム側で有効にした効果を表示します。"); break;
		case PostEffectPreview::None: ImGui::TextUnformatted("ポストエフェクトを適用しません。"); break;
		case PostEffectPreview::RadialBlur: ImGui::TextWrapped("画面中央から放射状にぼかします。現在のシェーダーは固定強度です。"); break;
		case PostEffectPreview::Ripple:
			ImGui::SliderFloat2("中心", &center_.x, 0, 1);
			ImGui::SliderFloat("継続時間（秒）", &rippleDuration_, 0.1f, 5.0f);
			ImGui::SliderFloat("ゆがみの強さ", &rippleAmplitude_, 0.0f, 0.15f);
			ImGui::TextUnformatted("波紋を繰り返し再生します。");
			if (ImGui::Button("波紋を最初から")) { time_ = 0.0f; } break;
		case PostEffectPreview::Vignetting:
			ImGui::ColorEdit4("ふちの色", &vignetteColor_.x);
			ImGui::SliderFloat("強さ", &vignetteIntensity_, 0, 2);
			ImGui::SliderFloat("半径", &vignetteRadius_, 0, 1);
			ImGui::SliderFloat("ぼかし幅", &vignetteSoftness_, 0.01f, 1); break;
		case PostEffectPreview::Aura:
			ImGui::SliderFloat2("中心", &center_.x, 0, 1);
			ImGui::SliderFloat("大きさ", &auraSize_, 0.01f, 1);
			ImGui::SliderFloat("明るさ", &auraIntensity_, 0, 5);
			ImGui::ColorEdit3("色", &auraColor_.x); break;
		case PostEffectPreview::Fog:
			ImGui::ColorEdit3("霧の色", &fogColor_.x);
			ImGui::SliderFloat("濃さ", &fogDensity_, 0, 8);
			ImGui::SliderFloat("開始位置", &fogStart_, 0, 0.98f);
			ImGui::SliderFloat("最大位置", &fogEnd_, fogStart_ + 0.01f, 1); break;
		case PostEffectPreview::Noise: ImGui::SliderFloat("強さ", &noiseIntensity_, 0, 2); break;
		case PostEffectPreview::SpeedLine:
			ImGui::SliderFloat("強さ", &speedIntensity_, 0, 2);
			ImGui::SliderFloat2("流れる方向", &speedDirection_.x, -1, 1); break;
		case PostEffectPreview::MotionBlur:
			ImGui::SliderFloat("残像の強さ", &motionStrength_, 0, 0.95f);
			ImGui::TextUnformatted("オブジェクトやカメラを動かすと残像を確認できます。"); break;
		case PostEffectPreview::Comic:
			ImGui::Checkbox("輪郭線", &comicOutline_);
			if (comicOutline_) {
				ImGui::ColorEdit4("線の色", &comicLineColor_.x);
				ImGui::SliderFloat("線の太さ（ピクセル）", &comicLineWidth_, 1, 5, "%.0f");
				ImGui::SliderFloat("境界の判定しきい値", &comicDepthThreshold_, 0.001f, 0.1f, "%.3f");
			}
			ImGui::Checkbox("トゥーンの明暗", &comicToon_);
			if (comicToon_) {
				ImGui::SliderInt("明暗の段階数", &comicShadeSteps_, 2, 8);
				ImGui::SliderFloat("トゥーンの強さ", &comicToonBlend_, 0, 1);
			}
			ImGui::TextWrapped("奥行きの境界に線を描き、ライトの明暗を段階化します。テクスチャの柄やUIには線を付けません。"); break;
		default: break;
		}
		ImGui::Separator();
		ImGui::TextWrapped("選択中の1種類だけ表示します。前面スプライトとImGuiには適用しません。");
		ImGuiPresets();
		ImGui::End();
#endif
	}
	void PostEffectEditor::Update(float deltaTime, bool showWindow) {
		if (!dxCommon_) { return; }
		if (std::isfinite(deltaTime) && deltaTime > 0) { time_ += deltaTime; }
		if (showWindow) { ImGuiDebug(); }
		const auto effect = static_cast<PostEffectPreview>(selected_);
		dxCommon_->SetPostEffectPreview(previewEnabled_ ? effect : PostEffectPreview::None);
		if (!previewEnabled_) { return; }
		switch (effect) {
		case PostEffectPreview::RadialBlur: dxCommon_->InitializeRadialBlurPipeline(); break;
		case PostEffectPreview::Ripple: {
			dxCommon_->InitializeWaterRipplePipeline();
			const float t = std::fmod(time_, rippleDuration_) / rippleDuration_;
			dxCommon_->SetWaterRippleParam(center_, t * 0.85f, rippleAmplitude_ * (1-t), 80, 10, { 1, 1, 1 }, 0); break;
		}
		case PostEffectPreview::Vignetting:
			dxCommon_->InitializeVignettingPipeline();
			dxCommon_->SetVignettingParam(vignetteColor_, vignetteIntensity_, vignetteRadius_, vignetteSoftness_); break;
		case PostEffectPreview::Aura:
			dxCommon_->InitializeAuraPipeline();
			dxCommon_->SetAuraParam(center_, {center_.x, center_.y-0.2f}, {center_.x, center_.y+0.2f},
				static_cast<float>(WindowsAPI::GetClientWidth()) / WindowsAPI::GetClientHeight(), time_, auraSize_, auraIntensity_,
				1, 0.12f, 22, auraColor_, { 1, 0.85f, 0.2f }, 0.25f, 0.65f, 6, 1.2f, 1.2f, 2, 0.12f); break;
		case PostEffectPreview::Fog:
			dxCommon_->InitializeFogPipeline();
			fogEnd_ = std::max(fogEnd_, fogStart_ + 0.01f);
			dxCommon_->SetFogParam(fogColor_, fogDensity_, fogStart_, fogEnd_, 10, 0.8f, time_, { 0, 0, 0 }, 0.02f); break;
		case PostEffectPreview::Noise:
			dxCommon_->InitializeNoisePipeline();
			dxCommon_->SetNoiseParam(time_, noiseIntensity_, 180, 8, 32, 0.03f, 0.006f, 0,
				{ static_cast<float>(WindowsAPI::GetClientWidth()), static_cast<float>(WindowsAPI::GetClientHeight()) }); break;
		case PostEffectPreview::SpeedLine: {
			dxCommon_->InitializeSpeedLinePipeline();
			const float length = std::hypot(speedDirection_.x, speedDirection_.y);
			const Vector2 direction = length > 0.001f ? Vector2{ speedDirection_.x / length, speedDirection_.y / length } : Vector2{ 1, 0 };
			dxCommon_->SetSpeedLineParam(direction, speedIntensity_, time_, 42, 18, 0.035f); break;
		}
		case PostEffectPreview::MotionBlur:
			dxCommon_->InitializeMotionBlurPipeline();
			dxCommon_->SetMotionBlurParam(motionStrength_); break;
		case PostEffectPreview::Comic:
			dxCommon_->InitializeComicPipeline();
			dxCommon_->SetComicParam(comicLineColor_, comicLineWidth_, comicDepthThreshold_, comicShadeSteps_,
				comicToonBlend_, comicToon_, comicOutline_ ? 1.0f : 0.0f); break;
		default: break;
		}
	}
}
