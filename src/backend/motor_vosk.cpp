#include "backend/motor_vosk.hpp"
#include <QDebug>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

#ifdef HAS_VOSK
#include <vosk_api.h>
#endif

// ── Constantes do pipeline Vosk ─────────────────────────────────────────────
// Vosk (Kaldi) consome PCM int16 mono na taxa do modelo. Os modelos pt-BR
// oficiais são treinados a 16 kHz — alinhado com o default do IAudioFrame.
static constexpr float kSampleRate = 16000.0f;

// ── Impl (pimpl) ─────────────────────────────────────────────────────────────

struct MotorVosk::Impl {
    QString caminho_;
    QString prompt_; // mantido por simetria de contrato (Vosk não usa)
    bool carregado_ = false;
    std::mutex mutex_;

#ifdef HAS_VOSK
    // Recursos opacos do Vosk. Donos manuais (API C) — liberados no dtor / ao recarregar.
    VoskModel* modelo_ = nullptr;
    VoskRecognizer* reconhecedor_ = nullptr;

    void liberarRecursos() {
        if (reconhecedor_) {
            vosk_recognizer_free(reconhecedor_);
            reconhecedor_ = nullptr;
        }
        if (modelo_) {
            vosk_model_free(modelo_);
            modelo_ = nullptr;
        }
    }
#endif

    ~Impl() {
#ifdef HAS_VOSK
        liberarRecursos();
#endif
    }
};

// ── Construtor / Destrutor ────────────────────────────────────────────────────

MotorVosk::MotorVosk() : pimpl_(std::make_unique<Impl>()) {}

MotorVosk::~MotorVosk() = default;

// ── carregarModelo ────────────────────────────────────────────────────────────
//
// Vosk distribui o modelo como DIRETÓRIO (am/, conf/, graph/...), não arquivo único.
// Validamos a existência do diretório antes de delegar à libvosk.

bool MotorVosk::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty())
        return false;
    if (!QDir(caminho).exists()) {
        qWarning() << "MotorVosk: diretório do modelo não encontrado:" << caminho;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

#ifdef HAS_VOSK
    // Recarregar: libera o modelo/reconhecedor anteriores (idempotente).
    pimpl_->liberarRecursos();
    pimpl_->carregado_ = false;

    // vosk_set_log_level(-1) silencia o spam do Kaldi no stderr (capturado pelo journald).
    vosk_set_log_level(-1);

    pimpl_->modelo_ = vosk_model_new(caminho.toUtf8().constData());
    if (!pimpl_->modelo_) {
        qCritical() << "MotorVosk: vosk_model_new falhou para:" << caminho;
        return false;
    }

    pimpl_->reconhecedor_ = vosk_recognizer_new(pimpl_->modelo_, kSampleRate);
    if (!pimpl_->reconhecedor_) {
        qCritical() << "MotorVosk: vosk_recognizer_new falhou.";
        pimpl_->liberarRecursos();
        return false;
    }

    pimpl_->caminho_ = caminho;
    pimpl_->carregado_ = true;
    qDebug() << "MotorVosk: modelo carregado:" << caminho;
    return true;
#else
    Q_UNUSED(caminho)
    qWarning() << "MotorVosk: compilado sem HAS_VOSK — modo stub, modelo não carregado. "
                  "Habilite com -DWITH_VOSK=ON.";
    return false;
#endif
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorVosk::modeloCarregado() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->carregado_;
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<IMotorTranscricao::ResultadoTranscricao>
MotorVosk::transcrever(IAudioFrame&& frame, const QString& idioma) {
    Q_UNUSED(idioma) // Vosk é monolíngue por modelo (modelo pt-BR já fixa o idioma).

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

    if (!pimpl_->carregado_ || frame.pcm.empty())
        return std::nullopt;

#ifdef HAS_VOSK
    // ID-13 (ADR-0004): a transcrição é dona temporária do quadro; o pcm (SecureVec)
    // é zerado por RAII ao retornar. Convertemos float32 [-1,1] → int16 PCM, que é o
    // formato esperado pelo Vosk. O buffer int16 é local e descartado ao fim do escopo.
    const auto& amostras = frame.pcm;
    std::vector<int16_t> pcm16;
    pcm16.reserve(amostras.size());
    for (float s : amostras) {
        const float clamped = std::clamp(s, -1.0f, 1.0f);
        pcm16.push_back(static_cast<int16_t>(std::lround(clamped * 32767.0f)));
    }

    const int bytes = static_cast<int>(pcm16.size() * sizeof(int16_t));

    // Reseta estado do reconhecedor: cada chamada é uma transcrição independente
    // (o pipeline já segmentou por VAD/diarização antes de chamar aqui).
    vosk_recognizer_reset(pimpl_->reconhecedor_);
    vosk_recognizer_accept_waveform(pimpl_->reconhecedor_,
                                    reinterpret_cast<const char*>(pcm16.data()), bytes);

    // vosk_recognizer_final_result devolve JSON: {"text": "..."} (sem confiança por
    // padrão; words[].conf exige SetWords(true)). Extraímos o campo "text".
    const char* json = vosk_recognizer_final_result(pimpl_->reconhecedor_);
    QString texto;
    if (json) {
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(json));
        if (doc.isObject())
            texto = doc.object().value(QStringLiteral("text")).toString();
    }

    // Confiança estimada fixa: Vosk não expõe score global de sequência sem SetWords.
    // 0.8 é o placeholder acordado no contrato W6 (vs. confiança real do whisper).
    return ResultadoTranscricao{texto.trimmed(), 0.8f};
#else
    qWarning() << "MotorVosk: compilado sem HAS_VOSK — stub.";
    return std::nullopt;
#endif
}

// ── definirPromptInicial ──────────────────────────────────────────────────────
//
// Vosk não suporta prompt inicial (decodifica via grafo HCLG fixo do modelo).
// Mantemos o setter por simetria de interface — armazena mas não influi.

void MotorVosk::definirPromptInicial(const QString& prompt) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->prompt_ = prompt;
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorVosk::backendAtivo() const {
#ifdef HAS_VOSK
    return QStringLiteral("vosk/kaldi (CPU)");
#else
    return QStringLiteral("vosk/stub (CPU)");
#endif
}
