#include "backend/motor_diarizacao_sherpa.hpp"
#include "utils/settings_keys.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>
#include <mutex>
#include <thread>
#include <unordered_map>

#ifdef HAS_SHERPA_ONNX
#include "sherpa-onnx/c-api/cxx-api.h"
#include <cstdint>
#include <openssl/crypto.h> // OPENSSL_cleanse (LGPD: zera cópia plaintext do PCM)
#include <string>
#endif

// ── Impl (pimpl) ──────────────────────────────────────────────────────────────
// O estado é mínimo: apenas o toggle de CPU. O pipeline sherpa é (re)criado a cada
// diarizar() — diarização em lote é uma operação pontual pós-stop, não um motor de
// streaming residente; criar/destruir por chamada mantém o adapter stateless e
// idempotente (diarizar é const) e evita segurar VRAM/modelos entre gravações.
struct MotorDiarizacaoSherpa::Impl {
    mutable std::mutex mutex_;
    bool forcarCpu_ = false;
};

MotorDiarizacaoSherpa::MotorDiarizacaoSherpa() : pimpl_(std::make_unique<Impl>()) {}
MotorDiarizacaoSherpa::~MotorDiarizacaoSherpa() = default;

// ── diretorioModelos / modelosPresentes (disponíveis SEMPRE) ──────────────────
// Mesmo diretório canônico de MotorDiarizacaoPyannoteCpp/GerenciadorModelos.

QString MotorDiarizacaoSherpa::diretorioModelos() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models";
}

bool MotorDiarizacaoSherpa::modelosPresentes() {
    const QDir dir(diretorioModelos());
    return QFile::exists(dir.absoluteFilePath(QString::fromLatin1(kEmbeddingNome))) &&
           QFile::exists(dir.absoluteFilePath(QString::fromLatin1(kSegmentacaoNome)));
}

void MotorDiarizacaoSherpa::definirCpu(bool forcarCpu) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->forcarCpu_ = forcarCpu;
}

#ifdef HAS_SHERPA_ONNX
namespace {

/**
 * @brief RAII: zera fisicamente um std::vector<float> antes da liberação (LGPD).
 *
 * A API C do sherpa exige um `const float*` contíguo; precisamos materializar o PCM
 * num std::vector comum (não dá para passar o SecureVec direto e garantir o layout
 * sem expor seu allocator à lib externa). Este guard garante OPENSSL_cleanse em
 * QUALQUER caminho de saída (retorno normal OU exceção do Process), espelhando a
 * disciplina de zeroização do MotorSherpaWhisper sobre dado biométrico de voz.
 */
struct ZeradorPcm {
    std::vector<float>& buf;
    ~ZeradorPcm() {
        if (!buf.empty()) {
            OPENSSL_cleanse(buf.data(), buf.size() * sizeof(float));
        }
    }
};

} // namespace
#endif // HAS_SHERPA_ONNX

// ── diarizar ──────────────────────────────────────────────────────────────────

std::vector<SegmentoFalante> MotorDiarizacaoSherpa::diarizar(const SecureVec<float>& pcm16k,
                                                             int sampleRate) const {
#ifndef HAS_SHERPA_ONNX
    Q_UNUSED(pcm16k);
    Q_UNUSED(sampleRate);
    qWarning() << "MotorDiarizacaoSherpa: compilado sem HAS_SHERPA_ONNX — diarização indisponível "
                  "(retornando vazio). Recompile com -DWITH_SHERPA_ONNX=ON.";
    return {};
#else
    // Áudio vazio → sem falantes (não é erro).
    if (pcm16k.empty())
        return {};

    // Modelos têm de existir em disco; senão Create() falharia com handle nulo.
    if (!modelosPresentes()) {
        qWarning() << "MotorDiarizacaoSherpa: modelos de diarização ausentes em"
                   << diretorioModelos() << "— esperado" << kEmbeddingNome << "+"
                   << kSegmentacaoNome << ". Diarização indisponível (vazio).";
        return {};
    }

    // Diarizacao em lote roda SEMPRE em CPU multi-thread (decisao de performance
    // medida: CPU 8-threads ~ 2x mais rapido que CUDA para pyannote 6MB + CAM++ 28MB
    // E libera a VRAM para o whisper sem contencao). forcarCpu_ e lido mas ignorado
    // na escolha do provider; o membro existe para compatibilidade de call sites.
    const int nThreads = std::clamp<int>(static_cast<int>(std::thread::hardware_concurrency()), 1,
                                         kMaxThreadsDiarizacao);

    using namespace sherpa_onnx::cxx;

    const QDir dir(diretorioModelos());
    const std::string segModel =
        dir.absoluteFilePath(QString::fromLatin1(kSegmentacaoNome)).toStdString();
    const std::string embModel =
        dir.absoluteFilePath(QString::fromLatin1(kEmbeddingNome)).toStdString();

    OfflineSpeakerDiarizationConfig config;
    config.segmentation.pyannote.model = segModel;
    config.segmentation.num_threads = nThreads;
    config.segmentation.provider = "cpu"; // sempre CPU: 2x mais rapido + libera VRAM
    config.segmentation.debug = false;

    config.embedding.model = embModel;
    config.embedding.num_threads = nThreads;
    config.embedding.provider = "cpu"; // sempre CPU: 2x mais rapido + libera VRAM
    config.embedding.debug = false;

    // Le n_falantes do QSettings em runtime (padrao do projeto, cf. ID-17): config = infra,
    // nao polui a porta IDiarizadorLote. Faixa valida: [2,4] (medico + paciente +
    // acompanhantes). Fora do intervalo => 0 (auto, fallback nao-supervisionado).
    // num_clusters > 0 => nº de falantes FIXO (deterministico). Evita o over-cluster de
    // 87 falantes que o modo auto (0) produziu na sala real com 2 pessoas.
    const int nFalantes =
        QSettings().value(SK::kDiarizacaoNFalantes, SK::kDiarizacaoNFalantesDefault).toInt();
    config.clustering.num_clusters = (nFalantes >= 2 && nFalantes <= 4) ? nFalantes : 0;
    config.clustering.threshold = kThresholdClustering;
    config.min_duration_on = kMinDuracaoOn;
    config.min_duration_off = kMinDuracaoOff;

    OfflineSpeakerDiarization sd = OfflineSpeakerDiarization::Create(config);
    if (!sd.Get()) {
        qCritical() << "MotorDiarizacaoSherpa: OfflineSpeakerDiarization::Create falhou (handle "
                       "nulo) — modelos/libs inválidos. Diarização indisponível (vazio).";
        return {};
    }

    // Aviso (não-fatal) se o sample rate diverge do esperado pelo pipeline.
    const int32_t esperado = sd.GetSampleRate();
    if (esperado > 0 && sampleRate != esperado) {
        qWarning() << "MotorDiarizacaoSherpa: sampleRate" << sampleRate
                   << "difere do esperado pelo pipeline" << esperado
                   << "— a diarização pode degradar (esperado 16 kHz mono).";
    }

    // Materializa o PCM num buffer contíguo para a API C. ZeradorPcm garante o wipe
    // (OPENSSL_cleanse) em todo caminho de saída — inclusive se Process() lançar.
    std::vector<float> amostras(pcm16k.begin(), pcm16k.end());
    ZeradorPcm zera{amostras};

    std::vector<OfflineSpeakerDiarizationSegment> segs;
    try {
        segs = sd.Process(amostras.data(), static_cast<int32_t>(amostras.size()));
    } catch (const std::exception& e) {
        qCritical() << "MotorDiarizacaoSherpa: erro na diarização:" << e.what();
        return {};
    }

    // ── Re-mapeamento pessoa_x por ORDEM DE PRIMEIRA APARIÇÃO ──────────────────
    // segs já vem ordenado por start (contrato do sherpa). O `speaker` cru é um id
    // de cluster ARBITRÁRIO. Percorremos os segmentos em ordem temporal: na 1ª vez
    // que um speaker aparece, ele recebe o próximo índice sequencial (0,1,2,…).
    // Assim o cluster cujo PRIMEIRO segmento é o mais cedo vira pessoa_0, o próximo
    // cluster novo vira pessoa_1, etc. — independentemente do valor do id cru.
    std::unordered_map<int32_t, int> clusterParaOrdem; // speaker cru → índice de aparição
    int proximaOrdem = 0;

    std::vector<SegmentoFalante> resultado;
    resultado.reserve(segs.size());
    for (const auto& s : segs) {
        auto it = clusterParaOrdem.find(s.speaker);
        int ordem;
        if (it == clusterParaOrdem.end()) {
            ordem = proximaOrdem++;
            clusterParaOrdem.emplace(s.speaker, ordem);
        } else {
            ordem = it->second;
        }
        SegmentoFalante sf;
        // start/end vêm em segundos (float) → milissegundos (qint64), arredondando.
        sf.inicio_ms = static_cast<qint64>(static_cast<double>(s.start) * 1000.0 + 0.5);
        sf.fim_ms = static_cast<qint64>(static_cast<double>(s.end) * 1000.0 + 0.5);
        sf.pessoa_id = QStringLiteral("pessoa_%1").arg(ordem);
        resultado.push_back(std::move(sf));
    }

    qInfo() << "MotorDiarizacaoSherpa: diarizacao concluida -" << resultado.size() << "segmentos,"
            << proximaOrdem << "falante(s) distinto(s) (provider=cpu, threads=" << nThreads << ").";
    return resultado;
#endif
}
