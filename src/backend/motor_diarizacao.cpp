#include "backend/motor_diarizacao.hpp"
#include "backend/resolvedor_chave_mestra.hpp"
#include "utils/settings_keys.hpp"
#include "utils/criptografia.hpp"
#include <openssl/crypto.h>  // ID-174/ID-175: OPENSSL_cleanse de PII em RAM (nome + embeddings)
#include <QDebug>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <mutex>
#include <onnxruntime/onnxruntime_cxx_api.h>
#include <QStandardPaths>
#include <QDir>
#include <QSettings>

/**
 * @file motor_diarizacao.cpp
 * @brief Implementação do motor de diarização real via ONNX (ECAPA-TDNN)
 */

namespace {
/**
 * @brief ID-175: zera fisicamente um vetor de floats biométricos (LGPD art. 11).
 *
 * std::vector<float>::clear() libera o slot lógico mas NÃO apaga os bytes do bloco
 * de heap — o embedding de voz (dado biométrico) permaneceria recuperável em RAM
 * (e potencialmente em swap/core dump) até a página ser reescrita por outra
 * alocação. OPENSSL_cleanse zera com barreira contra dead-store elimination do
 * compilador; só então liberamos a capacidade (shrink_to_fit) deixando o vetor vazio.
 */
void zeroarVetorFloat(std::vector<float>& v) {
    if (!v.empty()) {
        OPENSSL_cleanse(v.data(), v.size() * sizeof(float));
    }
    v.clear();
    v.shrink_to_fit();
}
}  // namespace

struct MotorDiarizacao::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "Diarization"};
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    std::vector<float> embeddingMedico;
    struct FalanteConhecido {
        QString nome;
        std::vector<float> embedding;
    };
    std::vector<FalanteConhecido> falantes;
    mutable std::mutex mutexFalantes_;
    bool inicializado = false;

    const float THRESHOLD_MEDICO = 0.85f;
    const float THRESHOLD_NOVO   = 0.70f;

    const int64_t SAMPLE_RATE = 16000;

    /**
     * @brief ID-285: teto de falantes-pacientes distintos, lido do QSettings em RUNTIME.
     *
     * Substitui o antigo literal `LIMITE_FALANTES = 9` hardcoded, que ignorava a
     * preferencia do usuario. A leitura e feita NO MOMENTO da chamada (nao cacheada na
     * construcao); mesmo padrao do nome do medico (ID-17): permite o usuario mudar o
     * valor pre-gravacao sem reiniciar o app. Mapeamento 1:1 com o antigo 9: o valor e
     * o teto direto do vetor `falantes` (o medico e tratado a parte por THRESHOLD_MEDICO
     * e NAO esta nesse vetor).
     *
     * Ausencia da chave => default kDiarizacaoMaxFalantesDefault (2). Valor corrompido/
     * fora da faixa e clampado a [kDiarizacaoMaxFalantesMin, kDiarizacaoMaxFalantesMax]
     * = [1, 9] (fail-safe: nunca quebra nem desativa a diarizacao silenciosamente).
     *
     * QSettings e reentrante e nao toca mutexFalantes_; chamar daqui sob o lock do
     * identificarFalante() nao introduz deadlock.
     */
    int limiteFalantes() const {
        QSettings s;
        int v = s.value(SK::kDiarizacaoMaxFalantes,
                        SK::kDiarizacaoMaxFalantesDefault).toInt();
        return std::clamp(v, SK::kDiarizacaoMaxFalantesMin, SK::kDiarizacaoMaxFalantesMax);
    }

    // ID-148: cripto para ler kDoctorNomeMedicoEnc — chave derivada uma vez no construtor
    Criptografia criptoNome_;
    void inicializarCriptoNome() {
        // ID-169: chave-mestra vem do keystore do SO (não mais QSettings plaintext).
        // ID-231: borda QString→SecureString. A chave do keystore é base64/texto; o
        // SecureString se auto-zera. Zeramos a QString origem (não auto-zerável) após uso.
        QString chave = ChaveMestra::doProcesso();
        if (!chave.isEmpty()) {
            QByteArray utf8 = chave.toUtf8();
            criptoNome_.setChaveMestre(
                SecureString(utf8.constData(), static_cast<size_t>(utf8.size())));
            if (!utf8.isEmpty()) OPENSSL_cleanse(utf8.data(), static_cast<size_t>(utf8.size()));
            OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
        }
    }
};

MotorDiarizacao::MotorDiarizacao()
    : pimpl_(std::make_unique<Impl>())
{
    pimpl_->inicializarCriptoNome();
}

MotorDiarizacao::~MotorDiarizacao() {
    // ID-175: zeroing de TODO dado biométrico antes de o heap ser liberado.
    // O destrutor implícito (= default) apenas destruía os std::vector — liberando
    // a memória sem apagar os bytes do embedding de voz (PII/biométrico, LGPD art. 11),
    // que ficaria recuperável em RAM/swap. Aqui zeramos embeddingMedico e o embedding
    // de cada falante conhecido com OPENSSL_cleanse (via zeroarVetorFloat).
    if (pimpl_) {
        std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
        zeroarVetorFloat(pimpl_->embeddingMedico);
        for (auto& f : pimpl_->falantes) {
            zeroarVetorFloat(f.embedding);
        }
        pimpl_->falantes.clear();
    }
}

bool MotorDiarizacao::inicializar() {
    try {
        QString path = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models/ecapa-tdnn.onnx";
        if (!QFile::exists(path)) {
            qWarning() << "MotorDiarizacao: Modelo não encontrado em" << path;
            return false;
        }

        Ort::SessionOptions sessionOptions;
        sessionOptions.SetIntraOpNumThreads(1);
        sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

        pimpl_->session = std::make_unique<Ort::Session>(pimpl_->env, path.toUtf8().constData(), sessionOptions);

        qDebug() << "MotorDiarizacao: ONNX ECAPA-TDNN inicializado com sucesso.";
        pimpl_->inicializado = true;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "MotorDiarizacao: Erro ao inicializar ONNX:" << e.what();
        return false;
    }
}

std::vector<float> MotorDiarizacao::extrairEmbedding(const IAudioFrame& frame) {
    // ID-13 (ADR-0004): lê o PCM direto do SecureVec do quadro (não retém o áudio).
    const auto& amostras = frame.pcm;
    if (!pimpl_->inicializado || amostras.empty() || !pimpl_->session) return {};

    try {
        // O modelo ECAPA-TDNN espera [1, num_samples]
        std::vector<int64_t> inputShape = {1, static_cast<int64_t>(amostras.size())};

        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
            pimpl_->memoryInfo,
            const_cast<float*>(amostras.data()),
            amostras.size(),
            inputShape.data(),
            inputShape.size()
        );

        const char* inputNames[] = {"input"};
        const char* outputNames[] = {"output"};

        auto outputTensors = pimpl_->session->Run(
            Ort::RunOptions{nullptr},
            inputNames,
            &inputTensor,
            1,
            outputNames,
            1
        );

        float* outputData = outputTensors.front().GetTensorMutableData<float>();
        auto outputInfo = outputTensors.front().GetTensorTypeAndShapeInfo();
        size_t outputSize = outputInfo.GetElementCount();

        std::vector<float> embedding(outputData, outputData + outputSize);

        // Normalização L2
        float normaSq = std::inner_product(embedding.begin(), embedding.end(), embedding.begin(), 0.0f);
        float norma = std::sqrt(normaSq);
        if (norma > 1e-6f) {
            for (float& v : embedding) v /= norma;
        }

        return embedding;
    } catch (const std::exception& e) {
        qCritical() << "MotorDiarizacao: Erro na inferência ONNX:" << e.what();
        return {};
    }
}

float MotorDiarizacao::compararEmbeddings(const std::vector<float>& emb1, const std::vector<float>& emb2) {
    if (emb1.size() != emb2.size() || emb1.empty()) return 0.0f;
    float dot = std::inner_product(emb1.begin(), emb1.end(), emb2.begin(), 0.0f);
    return std::clamp(dot, -1.0f, 1.0f);
}

void MotorDiarizacao::registrarMedico(const std::vector<float>& embedding) {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    pimpl_->embeddingMedico = embedding;
}

QString MotorDiarizacao::identificarFalante(const std::vector<float>& embedding) {
    if (embedding.empty()) return "Desconhecido";
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);

    if (!pimpl_->embeddingMedico.empty()) {
        float sim = compararEmbeddings(embedding, pimpl_->embeddingMedico);
        if (sim > pimpl_->THRESHOLD_MEDICO) {
            // ID-174: o falante_id grava na coluna `falante` TEXT do SQLite em claro.
            // O nome real do médico é PII — NÃO pode vazar para o banco. Retornamos um
            // ID sintético opaco e estável ("MEDICO", sem acento). O alias_map (ID-16,
            // já cifrado) mapeia "MEDICO" → nome real apenas no momento da exibição.
            //
            // ID-231: o nome decifrado sai como SecureString — auto-zera ao fim do escopo,
            // sem OPENSSL_cleanse manual. Ainda deciframos só para validar/descartar (nunca
            // retornamos o nome real); o blob cifrado (QByteArray) é zerado manualmente.
            // ID-148: ler nome cifrado; fallback plaintext para instalações não migradas.
            QSettings s;
            QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
            if (!enc.isEmpty()) {
                QByteArray cifrado = QByteArray::fromBase64(enc.toLatin1());
                // dec (SecureString) materializa o nome em RAM e se auto-zera na destruição.
                auto dec = pimpl_->criptoNome_.descriptografarTexto(cifrado);
                (void)dec;  // ID-174: NÃO retornamos *dec; só forçamos a decifra+descarte.
                if (!cifrado.isEmpty())
                    OPENSSL_cleanse(cifrado.data(), static_cast<size_t>(cifrado.size()));
            }
            return "MEDICO";
        }
    }

    float melhorSim = -1.0f;
    int melhorIdx = -1;

    for (int i = 0; i < static_cast<int>(pimpl_->falantes.size()); ++i) {
        float sim = compararEmbeddings(embedding, pimpl_->falantes[i].embedding);
        if (sim > melhorSim) {
            melhorSim = sim;
            melhorIdx = i;
        }
    }

    if (melhorIdx != -1 && melhorSim > pimpl_->THRESHOLD_NOVO) {
        return pimpl_->falantes[melhorIdx].nome;
    }

    // ID-285: respeita o teto de falantes-pacientes alem do medico, lido do
    // QSettings em runtime (default 2; clampado a [1,9]). Antes era o literal 9.
    if (static_cast<int>(pimpl_->falantes.size()) >= pimpl_->limiteFalantes()) {
        return "Desconhecido";
    }

    QString novoNome = QString("PACIENTE %1").arg(pimpl_->falantes.size() + 1);
    pimpl_->falantes.push_back({novoNome, embedding});
    return novoNome;
}

void MotorDiarizacao::reset() {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    // ID-175: zera o embedding biométrico de cada paciente da sessão ANTES de
    // soltar os slots. clear() sozinho deixaria os bytes do voice fingerprint
    // recuperáveis no heap liberado (LGPD art. 11).
    // embeddingMedico é PRESERVADO por design (ID-10): reset() reinicia a sessão
    // de pacientes sem perder o perfil vocal do médico configurado.
    for (auto& f : pimpl_->falantes) {
        zeroarVetorFloat(f.embedding);
    }
    pimpl_->falantes.clear();
}
