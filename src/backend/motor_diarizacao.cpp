#include "backend/motor_diarizacao.hpp"
#include "backend/resolvedor_chave_mestra.hpp"
#include "utils/settings_keys.hpp"
#include "utils/criptografia.hpp"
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
    const int   LIMITE_FALANTES  = 9;

    const int64_t SAMPLE_RATE = 16000;

    // ID-148: cripto para ler kDoctorNomeMedicoEnc — chave derivada uma vez no construtor
    Criptografia criptoNome_;
    void inicializarCriptoNome() {
        // ID-169: chave-mestra vem do keystore do SO (não mais QSettings plaintext).
        QString chave = ChaveMestra::doProcesso();
        if (!chave.isEmpty()) criptoNome_.setChaveMestre(chave);
    }
};

MotorDiarizacao::MotorDiarizacao()
    : pimpl_(std::make_unique<Impl>())
{
    pimpl_->inicializarCriptoNome();
}

MotorDiarizacao::~MotorDiarizacao() = default;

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

std::vector<float> MotorDiarizacao::extrairEmbedding(const std::vector<float>& amostras) {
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
            // ID-148: ler nome cifrado; fallback plaintext para instalações não migradas
            QSettings s;
            QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
            if (!enc.isEmpty()) {
                // ID-118: nome decifrado e não-vazio → usa; falha de decifra ou vazio
                // cai no fallback plaintext legado abaixo.
                auto dec = pimpl_->criptoNome_.descriptografarTexto(
                    QByteArray::fromBase64(enc.toLatin1()));
                if (dec && !dec->isEmpty()) return *dec;
            }
            return s.value(SK::kDoctorNomeMedico, "MÉDICO").toString();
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

    // Respeita limite de 9 falantes além do médico
    if (static_cast<int>(pimpl_->falantes.size()) >= pimpl_->LIMITE_FALANTES) {
        return "Desconhecido";
    }

    QString novoNome = QString("PACIENTE %1").arg(pimpl_->falantes.size() + 1);
    pimpl_->falantes.push_back({novoNome, embedding});
    return novoNome;
}

void MotorDiarizacao::reset() {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    pimpl_->falantes.clear();
}
