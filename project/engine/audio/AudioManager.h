#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <fstream>
#include <string>
#include <xaudio2.h>
#include <unordered_map>
#include <vector>
#pragma comment(lib,"xaudio2.lib")

//=============================================================
// WAV読み込み用構造体
//=============================================================

// チャンクヘッダ
struct ChunkHeader {
	char id_[4];     // チャンクID
	int32_t size_;   // チャンクサイズ
};

// RIFFヘッダ
struct RiffHeader {
	ChunkHeader chunk_; // "RIFF"
	char type_[4];      // "WAVE"
};

// Formatチャンク
struct FormatChunk {
	ChunkHeader chunk_; // "FMT"
	WAVEFORMATEX fmt_;  // 波形フォーマット
};

// 音声データ
struct SoundData {
	WAVEFORMATEX wfex_;        // 波形フォーマット
	std::vector<BYTE> buffer_; // 音声データ
	unsigned int bufferSize_;  // バッファサイズ
};

namespace TKM {

	//=============================================================
	// AudioManagerクラス
	// 音声の読み込みと再生を管理するクラス
	//=============================================================
	class AudioManager {
	public:
		//=============================================================
		// 初期化・終了
		//=============================================================

		/// <summary>
		/// オーディオマネージャを初期化します。
		/// </summary>
		void Initialize();

		/// <summary>
		/// オーディオマネージャを終了します。
		/// </summary>
		void Finalize();

		//=============================================================
		// 読み込み・再生制御
		//=============================================================

		/// <summary>
		/// 音声データを読み込みます。
		/// </summary>
		bool LoadSound(const std::string& key, const std::string& filename);

		/// <summary>
		/// ファイルパスをキーとして事前読み込みします（任意）。
		/// resources/audioからの相対パス、またはresources/audio/...を指定します。
		/// </summary>
		bool LoadSound(const std::string& filename);
		/// <summary>音声ファイルを読み込みます。再生状態やXAudioにはアクセスしません。</summary>
		static SoundData LoadWaveFile(const std::string& filename);
		bool RegisterPreparedSound(const std::string& key, SoundData soundData);

		/// <summary>
		/// 音声データを再生します。未読み込みの場合はパスから自動で読み込みます。
		/// 例: PlaySound("bgm.wav", 0.5f, true)。停止等にも同じパスを指定します。
		/// LoadSound(key, filename)で登録済みのキーも使用できます。
		/// 対応形式はPCM WAVです。
		/// </summary>
		void PlaySound(const std::string& key, float volume = 1.0f, bool loop = false);

		/// <summary>
		/// 音声データの再生を停止します。
		/// </summary>
		void StopSound(const std::string& key);

		/// <summary>
		/// 全ての音声の再生を停止します。
		/// </summary>
		void StopAllSounds();

		/// <summary>
		/// 音声データを一時停止します。
		/// </summary>
		void PauseSound(const std::string& key);

		/// <summary>
		/// 一時停止した音声データを再開します。
		/// </summary>
		void ResumeSound(const std::string& key);

		/// <summary>
		/// 音声データを解放します。
		/// </summary>
		void UnloadSound(const std::string& key);

		//=============================================================
		// シングルトン
		//=============================================================

		/// <summary>
		/// インスタンスを破棄します。
		/// </summary>
		static void DestroyInstance();

		/// <summary>
		/// インスタンスを取得します。
		/// </summary>
		static AudioManager* GetInstance();

		//=============================================================
		// Setter

		/// <summary>
		/// ゲーム全体音量を設定します。
		/// </summary>
		void SetGameVolume(float volume);

		//=============================================================

		//=============================================================
		// Getter

		/// <summary>
		/// ゲーム全体音量を取得します。
		/// </summary>
		float GetGameVolume() const;

		/// <summary>
		/// 音声キーごとの音量倍率を設定し、再生中の同じ音声にも反映します。
		/// </summary>
		void SetSoundVolume(const std::string& key, float volume);

		/// <summary>
		/// 音声キーごとの音量倍率を返します。未設定の場合は1.0です。
		/// </summary>
		float GetSoundVolume(const std::string& key) const;

		//=============================================================

	private:
		//=============================================================
		// XAudio2
		//=============================================================

		Microsoft::WRL::ComPtr<IXAudio2> xAudio2_; // XAudio2本体
		IXAudio2MasteringVoice* masterVoice_ = nullptr; // マスターボイス

		//=============================================================
		// 再生中音声
		//=============================================================

		struct PlayingVoice {
			std::string key_;              // 音声キー
			IXAudio2SourceVoice* voice_ = nullptr; // ソースボイス
			float baseVolume_ = 1.0f;      // 元音量
		};

		std::vector<PlayingVoice> playingVoices_; // 再生中音声一覧

		//=============================================================
		// 音声データ
		//=============================================================

		std::unordered_map<std::string, float> soundVolumes_; // 音声キーごとの音量倍率
		std::unordered_map<std::string, SoundData> soundMap_; // 音声データ管理

		//=============================================================
		// 状態
		//=============================================================

		bool initialized_ = false; // 初期化済みフラグ

#ifdef _DEBUG
		float gameVolume_ = 0.0f;  // デバッグビルド時はミュート
#else
		float gameVolume_ = 1.0f;  // リリースビルド時は通常音量
#endif

		//=============================================================
		// 内部読み込み処理
		//=============================================================

		/// <summary>
		/// Waveファイルを読み込みます。
		/// </summary>

		//=============================================================
		// 禁止事項
		//=============================================================

		AudioManager() = default;
		~AudioManager() = default;
		AudioManager(AudioManager&) = delete;
		AudioManager& operator=(AudioManager&) = delete;
	};
}