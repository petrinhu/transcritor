#include "backend/motor_diarizacao_pyannote.hpp"
#include "backend/segmentador_pyannote.hpp"
#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp"

#include <openssl/crypto.h>  // ID-175: OPENSSL_cleanse de embeddings biométricos (LGPD art. 11)
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <mutex>
#include <vector>

/**
 * @file motor_diarizacao_pyannote.cpp
 * @brief Orquestrador C++ puro (zero Python) de diarização: pyannote + ECAPA.
 *
 * Reúne os building blocks de W6 sob a porta IMotorDiarizacao. A lógica de
 * classificação (greedy com âncora no médico) é idêntica em forma à de
 * MotorDiarizacao (ID-10/ID-143), garantindo paridade de comportamento e a mesma
 * suíte de testes; a diferença é a FONTE do embedding (GerenciadorEmbeddings real,
 * ONNX) e a possibilidade futura de pré-segmentar via SegmentadorPyannote.
 */

namespace {

/**
 * @brief ID-175: zera fisicamente um vetor de floats biométricos (LGPD art. 11).
 *
 * std::vector<float>::clear() libera o slot lógico mas NÃO apaga os bytes do bloco de
 * heap — o embedding de voz (dado biométrico) permaneceria recuperável em RAM (e
 * potencialmente em swap/core dump) até a página ser reescrita. OPENSSL_cleanse zera com
 * barreira contra dead-store elimination; só então liberamos a capacidade.
 */
void zeroarVetorFloat(std::vector<float>& v) {
    if (!v.empty()) {
        OPENSSL_cleanse(v.data(), v.size() * sizeof(float));
    }
    v.clear();
    v.shrink_to_fit();
}

/// Diretório canônico de modelos ONNX (mesmo de MotorDiarizacao/GerenciadorModelos).
QString diretorioModelos() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models";
}

}  // namespace

struct MotorDiarizacaoPyannoteCpp::Impl {
    // ─── Building blocks (C++ puro, ONNX Runtime) ──────────────────────────────
    // GerenciadorEmbeddings é o único bloco SEMPRE presente: extrai o embedding ECAPA
    // (ou 512 zeros em modo stub). O segmentador é opcional (modo "pyannote").
    GerenciadorEmbeddings embeddings;
    std::unique_ptr<SegmentadorPyannote> segmentador;  // só no modo "pyannote"

    bool usaPyannote   = false;  ///< modo selecionado em inicializar()
    bool onnxEmbedding = false;  ///< ECAPA ONNX carregado de verdade (não-stub)
    bool segmentadorOk = false;  ///< pyannote ONNX carregado de verdade

    // ─── Estado de identificação (protegido por mutexFalantes_) ────────────────
    std::vector<float> embeddingMedico;
    struct FalanteConhecido {
        QString nome;
        std::vector<float> embedding;
    };
    std::vector<FalanteConhecido> falantes;
    mutable std::mutex mutexFalantes_;

    // Thresholds — decisão clínica (ver ID-10): assimetria evita confundir paciente
    // com o médico (falso-positivo do médico é pior que criar um slot de paciente).
    static constexpr float THRESHOLD_MEDICO   = 0.85f;
    static constexpr float THRESHOLD_PACIENTE = 0.70f;

    /**
     * @brief ID-285: teto de falantes-pacientes distintos, lido do QSettings em RUNTIME.
     *
     * Substitui o antigo `static constexpr LIMITE_FALANTES = 9` hardcoded, que ignorava
     * a preferencia do usuario. Lido NO MOMENTO da chamada (nao cacheado); mesmo padrao
     * do nome do medico (ID-17), permitindo ajuste pre-gravacao sem reiniciar o app.
     * Mapeamento 1:1 com o antigo 9: teto direto do vetor `falantes` (o medico e ancora a
     * parte, fora desse vetor). Ausencia => default kDiarizacaoMaxFalantesDefault (2);
     * valor fora da faixa e clampado a [kDiarizacaoMaxFalantesMin, kDiarizacaoMaxFalantesMax]
     * = [1, 9]. QSettings e reentrante e nao toca mutexFalantes_; sem deadlock sob o lock.
     *
     * NOTA: a SEMANTICA de overflow do pyannote (ID-142) e preservada; ao lotar o teto,
     * devolve o slot existente mais proximo (nao "Desconhecido"). So a FONTE do numero mudou.
     */
    int limiteFalantes() const {
        QSettings s;
        int v = s.value(SK::kDiarizacaoMaxFalantes,
                        SK::kDiarizacaoMaxFalantesDefault).toInt();
        return std::clamp(v, SK::kDiarizacaoMaxFalantesMin, SK::kDiarizacaoMaxFalantesMax);
    }
};

MotorDiarizacaoPyannoteCpp::MotorDiarizacaoPyannoteCpp(QObject* /*parent*/)
    : pimpl_(std::make_unique<Impl>())
{
    // O parâmetro `parent` faz parte do contrato de assinatura solicitado (paridade com
    // adapters QObject), mas IMotorDiarizacao NÃO é QObject — não há árvore de ownership
    // Qt a reparentar. O ciclo de vida é do unique_ptr<Impl> (RAII). Ignorado de propósito.
}

MotorDiarizacaoPyannoteCpp::~MotorDiarizacaoPyannoteCpp() {
    // ID-175: zera todo dado biométrico em RAM antes de o heap ser liberado.
    if (pimpl_) {
        std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
        zeroarVetorFloat(pimpl_->embeddingMedico);
        for (auto& f : pimpl_->falantes) {
            zeroarVetorFloat(f.embedding);
        }
        pimpl_->falantes.clear();
    }
    // GerenciadorEmbeddings tem dtor próprio que já zera seus embeddings internos (ID-175).
}

QString MotorDiarizacaoPyannoteCpp::motorSelecionado() {
    // ID-288/F5: default migrado "ecapa" → "pyannote". O caminho legado ("ecapa")
    // segue suportado para QSettings antigos, mas a migração no composition root
    // (AppBootstrap) reescreve "ecapa" → "pyannote" no boot.
    return QSettings().value(SK::kDiarizacaoMotor, "pyannote").toString();
}

bool MotorDiarizacaoPyannoteCpp::inicializar() {
    const QString modo = motorSelecionado();
    pimpl_->usaPyannote = (modo.compare("pyannote", Qt::CaseInsensitive) == 0);

    const QString dir = diretorioModelos();

    // 1) Extrator de embeddings de voz — bloco obrigatório (sempre tentado).
    //    ID-288/F5: o artefato passou a ser o CAM++ advanced (dim 192), baixado
    //    pelo catálogo como "diarizacao.onnx" (id "diarizacao"). O caminho TEM de
    //    bater com caminhoFinal("diarizacao") do GerenciadorModelos — senão o motor
    //    de produção nunca acharia o modelo baixado.
    //    Não-fatal: inicializarONNX devolve false e o objeto fica em MODO STUB
    //    (512 zeros), preservando o contrato dos testes sem modelo (ID-164/ID-139).
    const QString caminhoEmbedding = dir + "/diarizacao.onnx";
    pimpl_->onnxEmbedding = pimpl_->embeddings.inicializarONNX(caminhoEmbedding);
    if (!pimpl_->onnxEmbedding) {
        qWarning() << "MotorDiarizacaoPyannoteCpp: modelo de embedding (CAM++) "
                      "ausente/inválido em" << caminhoEmbedding
                   << "— modo DEGRADADO (embedding stub).";
    }

    // 2) Segmentador pyannote — só no modo "pyannote"; falha também é não-fatal.
    if (pimpl_->usaPyannote) {
        const QString caminhoSeg = dir + "/pyannote-segmentation-3.0.onnx";
        pimpl_->segmentador = std::make_unique<SegmentadorPyannote>();
        pimpl_->segmentadorOk = pimpl_->segmentador->inicializar(caminhoSeg);
        if (!pimpl_->segmentadorOk) {
            qWarning() << "MotorDiarizacaoPyannoteCpp: pyannote segmentation ONNX "
                          "ausente/inválido em" << caminhoSeg
                       << "— segmentação degradada (1 turno cobrindo o áudio).";
        } else {
            qDebug() << "MotorDiarizacaoPyannoteCpp: modo pyannote (segmentação + ECAPA) ativo.";
        }
    } else {
        qDebug() << "MotorDiarizacaoPyannoteCpp: modo ecapa (legado, somente embeddings) ativo.";
    }

    // Retorna true desde que o extrator de embeddings seja utilizável. Em modo stub o
    // GerenciadorEmbeddings ainda responde (512 zeros) e a lógica de identificação em
    // RAM funciona — degradação graciosa, igual a MotorDiarizacao.inicializar() porém
    // sem reprovar a ausência do modelo (o pipeline real injeta o modelo via Wizard).
    return true;
}

std::vector<float> MotorDiarizacaoPyannoteCpp::extrairEmbedding(const IAudioFrame& frame) {
    // Delega ao bloco ECAPA (lê frame.pcm direto do SecureVec; ADR-0004). Em modo stub
    // devolve 512 zeros; em modo ONNX, embedding L2-normalizado.
    return pimpl_->embeddings.extrairEmbedding(frame);
}

float MotorDiarizacaoPyannoteCpp::compararEmbeddings(const std::vector<float>& emb1,
                                                     const std::vector<float>& emb2) {
    // Produto interno (embeddings já L2-normalizados por extrairEmbedding). Defensivo
    // contra tamanhos distintos/vazios (mesmo contrato de MotorDiarizacao).
    if (emb1.size() != emb2.size() || emb1.empty()) return 0.0f;
    float dot = 0.0f;
    for (size_t i = 0; i < emb1.size(); ++i) {
        dot += emb1[i] * emb2[i];
    }
    return std::clamp(dot, -1.0f, 1.0f);
}

void MotorDiarizacaoPyannoteCpp::registrarMedico(const std::vector<float>& embedding) {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    // Zera o anterior antes de substituir (ID-175: não deixa o template antigo no heap).
    zeroarVetorFloat(pimpl_->embeddingMedico);
    pimpl_->embeddingMedico = embedding;
}

QString MotorDiarizacaoPyannoteCpp::identificarFalante(const std::vector<float>& embedding) {
    if (embedding.empty()) return "Desconhecido";
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);

    // 1) Sem médico registrado: o primeiro falante é assumido como o médico (âncora).
    //    Retorna o ID opaco "MEDICO" (ID-174: nunca PII na coluna `falante` do SQLite).
    if (pimpl_->embeddingMedico.empty()) {
        return "MEDICO";
    }

    // 2) Âncora no médico: similaridade alta (> 0.85) ⇒ é o médico.
    if (compararEmbeddings(embedding, pimpl_->embeddingMedico) > Impl::THRESHOLD_MEDICO) {
        return "MEDICO";
    }

    // 3) Match greedy com pacientes conhecidos (> 0.70 ⇒ mesmo falante).
    for (const auto& f : pimpl_->falantes) {
        if (compararEmbeddings(embedding, f.embedding) > Impl::THRESHOLD_PACIENTE) {
            return f.nome;
        }
    }

    // 4) Sem match e há espaço: cria novo PACIENTE_N.
    //    ID-285: teto lido do QSettings em runtime (default 2; clampado a [1,9]).
    if (static_cast<int>(pimpl_->falantes.size()) < pimpl_->limiteFalantes()) {
        QString novoNome = QString("PACIENTE_%1").arg(pimpl_->falantes.size() + 1);
        pimpl_->falantes.push_back({novoNome, embedding});
        return novoNome;
    }

    // 5) Teto cheio: devolve o mais próximo (maior similaridade) em vez de
    //    "Desconhecido" — evita perder o turno; o falante mais provável absorve a fala.
    float melhorSim = -2.0f;
    QString melhorNome = pimpl_->falantes.front().nome;
    for (const auto& f : pimpl_->falantes) {
        const float sim = compararEmbeddings(embedding, f.embedding);
        if (sim > melhorSim) {
            melhorSim   = sim;
            melhorNome  = f.nome;
        }
    }
    return melhorNome;
}

void MotorDiarizacaoPyannoteCpp::reset() {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    // ID-175: zera o embedding biométrico de cada paciente antes de soltar os slots.
    // embeddingMedico é PRESERVADO por design (ID-10): reinicia a sessão de pacientes
    // sem perder o perfil vocal do médico configurado.
    for (auto& f : pimpl_->falantes) {
        zeroarVetorFloat(f.embedding);
    }
    pimpl_->falantes.clear();
}
