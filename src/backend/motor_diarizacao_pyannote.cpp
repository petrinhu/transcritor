#include "backend/motor_diarizacao_pyannote.hpp"
#include "backend/segmentador_pyannote.hpp"
#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp" // SK::kFalanteDesconhecido e demais constantes

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <openssl/crypto.h> // ID-175: OPENSSL_cleanse de embeddings biométricos (LGPD art. 11)

#include <algorithm>
#include <functional>
#include <mutex>
#include <vector>

/**
 * @file motor_diarizacao_pyannote.cpp
 * @brief Orquestrador C++ puro (zero Python) de diarização: pyannote + CAM++.
 *
 * Reúne os building blocks de W6 sob a porta IMotorDiarizacao. R2-T1: a lógica de
 * classificação é CLUSTERING NÃO-SUPERVISIONADO PURO — match greedy de mesmo-falante
 * (THRESHOLD_PACIENTE) que numera as vozes por ordem de aparição (pessoa_0, pessoa_1, ...).
 * NÃO há âncora de voz do médico nem atalho "primeiro=MEDICO" (removidos): a identidade
 * real de cada falante é associada pelo usuário, manualmente, DEPOIS da transcrição.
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

/**
 * @brief ID-293c/ID-175: zera fisicamente TODOS os templates biométricos de um falante
 * multi-embedding antes de soltar o slot. Cada vetor é OPENSSL_cleanse'd e o container
 * externo é esvaziado/encolhido.
 */
void zeroarEmbeddingsFalante(std::vector<std::vector<float>>& embeddings) {
    for (auto& e : embeddings) {
        zeroarVetorFloat(e);
    }
    embeddings.clear();
    embeddings.shrink_to_fit();
}

/// Diretório canônico de modelos ONNX (mesmo de MotorDiarizacao/GerenciadorModelos).
QString diretorioModelos() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models";
}

} // namespace

struct MotorDiarizacaoPyannoteCpp::Impl {
    // ─── Building blocks (C++ puro, ONNX Runtime) ──────────────────────────────
    // GerenciadorEmbeddings é o único bloco SEMPRE presente: extrai o embedding CAM++
    // (ou 512 zeros em modo stub). O segmentador é opcional (modo "pyannote").
    GerenciadorEmbeddings embeddings;
    std::unique_ptr<SegmentadorPyannote> segmentador; // só no modo "pyannote"

    bool usaPyannote = false;   ///< modo selecionado em inicializar()
    bool onnxEmbedding = false; ///< CAM++ ONNX carregado de verdade (não-stub)
    bool segmentadorOk = false; ///< pyannote ONNX carregado de verdade

    // ─── Estado de identificação (protegido por mutexFalantes_) ────────────────
    std::vector<float> embeddingMedico;
    struct FalanteConhecido {
        QString nome;
        // ID-293c: MULTI-EMBEDDING. Um falante pode acumular vários templates de voz —
        // tanto pela fusão (fundirFalantes funde os embeddings de origem no destino) quanto,
        // futuramente, por enrolamento incremental. identificarFalante() casa se QUALQUER
        // um bater. O caso comum (1 voz) é um vector de tamanho 1. Cada embedding é dado
        // biométrico (LGPD art. 11) e é zerado (OPENSSL_cleanse) ao ser solto (ID-175).
        std::vector<std::vector<float>> embeddings;
    };
    std::vector<FalanteConhecido> falantes;
    mutable std::mutex mutexFalantes_;

    // ─── ID-293a: política de overflow clínico (AVISO, não corte) ──────────────
    // Invariante clínica (decisão do líder 2026-06-05, NÃO-negociável): num prontuário
    // NUNCA se absorve a fala no falante mais próximo ("chute") e NUNCA "Desconhecido".
    // Toda voz não-reconhecida = uma nova pessoa_N rastreável. O teto (limiteFalantes())
    // deixa de CORTAR e vira LIMIAR DE AVISO: quando criamos um falante além do teto,
    // marcamos `tetoExcedido` e notificamos via callback (sem QObject — ver nota abaixo).
    //
    // Mecanismo de aviso: estado consultável + callback opcional. A porta IMotorDiarizacao
    // é plain (não-QObject, ISP ≤5 métodos) e é compartilhada com o MotorDiarizacao legado;
    // promovê-la a QObject (para um sinal Qt) mudaria o contrato de AMBOS os motores e a
    // própria porta — fora do escopo cirúrgico do 293a. O callback é push-style e não força
    // herança; o estado consultável serve o polling. O wiring na UI é a fase 293c.
    bool tetoExcedido_ = false;                    ///< já criou ≥1 falante além do teto?
    std::function<void(int, int)> onTetoExcedido_; ///< callback(totalAtual, teto); opcional

    // Threshold de agrupamento de mesmo-falante no clustering: similaridade de cosseno
    // > THRESHOLD_PACIENTE ⇒ mesma voz (mantém o rótulo pessoa_x existente). R2-T1: o
    // antigo THRESHOLD_MEDICO (âncora de voz do médico) foi REMOVIDO — não há mais
    // identificação de papel por voz; a diarização é clustering não-supervisionado puro.
    static constexpr float THRESHOLD_PACIENTE = 0.70f;

    /**
     * @brief ID-285: teto de falantes-pacientes distintos, lido do QSettings em RUNTIME.
     *
     * Substitui o antigo `static constexpr LIMITE_FALANTES = 9` hardcoded, que ignorava
     * a preferencia do usuario. Lido NO MOMENTO da chamada (nao cacheado); mesmo padrao
     * do nome do medico (ID-17), permitindo ajuste pre-gravacao sem reiniciar o app.
     * Mapeamento 1:1 com o antigo 9: teto direto do vetor `falantes` (R2-T1: NAO ha mais
     * ancora de medico; todas as vozes sao pessoa_x neste vetor). Ausencia => default
     * kDiarizacaoMaxFalantesDefault (2);
     * valor fora da faixa e clampado a [kDiarizacaoMaxFalantesMin, kDiarizacaoMaxFalantesMax]
     * = [1, 9]. QSettings e reentrante e nao toca mutexFalantes_; sem deadlock sob o lock.
     *
     * NOTA (ID-293a): a SEMANTICA de overflow MUDOU. Ate o ID-285 o teto CORTAVA (ao lotar,
     * devolvia o slot mais proximo, absorvendo a fala). Pela invariante clinica do lider,
     * o teto agora e LIMIAR DE AVISO: ultrapassa-lo NAO corta — cria-se uma pessoa_N
     * rastreavel a mais e sinaliza-se tetoExcedido_. Esta funcao segue sendo a FONTE do
     * numero (QSettings, runtime), so o que se faz com ele mudou (ver identificarFalante).
     */
    int limiteFalantes() const {
        QSettings s;
        int v = s.value(SK::kDiarizacaoMaxFalantes, SK::kDiarizacaoMaxFalantesDefault).toInt();
        return std::clamp(v, SK::kDiarizacaoMaxFalantesMin, SK::kDiarizacaoMaxFalantesMax);
    }
};

MotorDiarizacaoPyannoteCpp::MotorDiarizacaoPyannoteCpp(QObject* /*parent*/)
    : pimpl_(std::make_unique<Impl>()) {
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
            zeroarEmbeddingsFalante(f.embeddings);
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
                      "ausente/inválido em"
                   << caminhoEmbedding << "— modo DEGRADADO (embedding stub).";
    }

    // 2) Segmentador pyannote — só no modo "pyannote"; falha também é não-fatal.
    if (pimpl_->usaPyannote) {
        const QString caminhoSeg = dir + "/pyannote-segmentation-3.0.onnx";
        pimpl_->segmentador = std::make_unique<SegmentadorPyannote>();
        pimpl_->segmentadorOk = pimpl_->segmentador->inicializar(caminhoSeg);
        if (!pimpl_->segmentadorOk) {
            qWarning() << "MotorDiarizacaoPyannoteCpp: pyannote segmentation ONNX "
                          "ausente/inválido em"
                       << caminhoSeg << "— segmentação degradada (1 turno cobrindo o áudio).";
        } else {
            qDebug() << "MotorDiarizacaoPyannoteCpp: modo pyannote (segmentação + CAM++) ativo.";
        }
    } else {
        qDebug() << "MotorDiarizacaoPyannoteCpp: modo legado (somente embeddings CAM++) ativo.";
    }

    // Retorna true desde que o extrator de embeddings seja utilizável. Em modo stub o
    // GerenciadorEmbeddings ainda responde (512 zeros) e a lógica de identificação em
    // RAM funciona — degradação graciosa, igual a MotorDiarizacao.inicializar() porém
    // sem reprovar a ausência do modelo (o pipeline real injeta o modelo via Wizard).
    return true;
}

std::vector<float> MotorDiarizacaoPyannoteCpp::extrairEmbedding(const IAudioFrame& frame) {
    // Delega ao GerenciadorEmbeddings (lê frame.pcm direto do SecureVec; ADR-0004). Em modo
    // stub devolve 512 zeros; em modo ONNX (CAM++), embedding L2-normalizado 192-dim.
    return pimpl_->embeddings.extrairEmbedding(frame);
}

float MotorDiarizacaoPyannoteCpp::compararEmbeddings(const std::vector<float>& emb1,
                                                     const std::vector<float>& emb2) {
    // Produto interno (embeddings já L2-normalizados por extrairEmbedding). Defensivo
    // contra tamanhos distintos/vazios (mesmo contrato de MotorDiarizacao).
    if (emb1.size() != emb2.size() || emb1.empty())
        return 0.0f;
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
    // CASO TÉCNICO (≠ overflow): embedding VAZIO é falha de INPUT (frame sem áudio /
    // extração falhou), NÃO uma voz real a classificar. Devolver "Desconhecido" aqui é
    // legítimo — não há fala para virar uma pessoa_N rastreável. A invariante clínica de
    // "nunca Desconhecido" do ID-293a vale para VOZES REAIS no overflow do teto (bloco 3
    // adiante), não para este caso degenerado de ausência de sinal.
    if (embedding.empty())
        return QLatin1String(SK::kFalanteDesconhecido);
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);

    // R2-T1 (decisão do líder, NÃO-negociável): a diarização é CLUSTERING NÃO-SUPERVISIONADO
    // PURO. NUNCA se assume médico pela ordem nem se identifica médico por voz. O atalho
    // "primeiro=MEDICO" e a âncora de voz do médico (THRESHOLD_MEDICO) foram REMOVIDOS:
    // embeddingMedico é IGNORADO por completo aqui. Os falantes são numerados por ORDEM DE
    // APARIÇÃO (pessoa_0, pessoa_1, ...); o usuário associa nomes reais ("Dr. Fulano",
    // "Paciente") MANUALMENTE na sidebar DEPOIS da transcrição. O membro embeddingMedico é
    // preservado por ora apenas para não quebrar a porta IMotorDiarizacao/IFoundation (a
    // remoção dos métodos de registro é tarefa posterior).

    // 1) Match greedy com falantes conhecidos (> 0.70 ⇒ mesmo falante).
    //    ID-293c: cada falante é MULTI-EMBEDDING (fusão acumula templates). Casa se
    //    QUALQUER um dos templates do falante bater o THRESHOLD_PACIENTE — assim a fala
    //    de uma voz fundida (origem) reconhece o slot destino sem ressuscitar a origem.
    //    Garante que a MESMA voz mantém o MESMO rótulo pessoa_x entre chamadas.
    for (const auto& f : pimpl_->falantes) {
        for (const auto& tmpl : f.embeddings) {
            if (compararEmbeddings(embedding, tmpl) > Impl::THRESHOLD_PACIENTE) {
                return f.nome;
            }
        }
    }

    // 2) Sem match: SEMPRE cria uma nova pessoa_N rastreável (ID-293a).
    //    Invariante clínica (líder, não-negociável): nunca absorver a fala no falante mais
    //    próximo e nunca "Desconhecido". Toda voz não-reconhecida vira um falante distinto e
    //    rastreável — mesmo ALÉM do teto. Rótulo = pessoa_<índice por ordem de aparição>
    //    (0-indexed): o primeiro falante novo = pessoa_0, o próximo = pessoa_1, etc.
    const int teto = pimpl_->limiteFalantes();
    QString novoNome = QString("pessoa_%1").arg(pimpl_->falantes.size());
    // ID-293c: novo falante começa com 1 template (multi-embedding de tamanho 1).
    pimpl_->falantes.push_back({novoNome, {embedding}});

    // O teto deixou de CORTAR e passou a ser LIMIAR DE AVISO. Se este falante é o
    // (teto+1)-ésimo ou além, sinalizamos "teto excedido" SEM cortar: marca o estado
    // consultável e dispara o callback opcional (push-style). A UI (fase 293c) observa
    // por um destes dois canais. Disparamos o callback a CADA criação além do teto para que
    // a UI possa atualizar a contagem (não só na primeira vez); o estado booleano é
    // idempotente. O callback roda SOB o lock — o consumidor (293c) deve apenas marshalar
    // para a thread da UI (ex.: QMetaObject::invokeMethod), nunca reentrar no motor.
    const int totalAtual = static_cast<int>(pimpl_->falantes.size());
    if (totalAtual > teto) {
        pimpl_->tetoExcedido_ = true;
        if (pimpl_->onTetoExcedido_) {
            pimpl_->onTetoExcedido_(totalAtual, teto);
        }
    }
    return novoNome;
}

void MotorDiarizacaoPyannoteCpp::reset() {
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    // ID-175: zera o embedding biométrico de cada paciente antes de soltar os slots.
    // embeddingMedico é PRESERVADO por design (ID-10): reinicia a sessão de pacientes
    // sem perder o perfil vocal do médico configurado.
    for (auto& f : pimpl_->falantes) {
        zeroarEmbeddingsFalante(f.embeddings);
    }
    pimpl_->falantes.clear();
    // ID-293a: nova sessão de pacientes ⇒ zera também o estado de overflow do teto.
    pimpl_->tetoExcedido_ = false;
}

bool MotorDiarizacaoPyannoteCpp::tetoFoiExcedido() const {
    // ID-293a: estado consultável (polling) do aviso de teto. Verdadeiro assim que ao menos
    // uma pessoa_N foi criada ALÉM do limiteFalantes() configurado na sessão atual.
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    return pimpl_->tetoExcedido_;
}

int MotorDiarizacaoPyannoteCpp::totalFalantesCriados() const {
    // ID-293a: nº de pessoa_N distintas criadas na sessão (R2-T1: clustering puro, sem médico).
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    return static_cast<int>(pimpl_->falantes.size());
}

void MotorDiarizacaoPyannoteCpp::definirCallbackTetoExcedido(std::function<void(int, int)> cb) {
    // ID-293a: registra o observador push-style do aviso de teto (mecanismo de aviso para a
    // fase 293c). Chamado UMA vez na composição (composition root), antes do pipeline rodar.
    // O callback é invocado SOB mutexFalantes_ a cada criação de falante além do teto — o
    // consumidor deve apenas marshalar para a thread da UI, nunca reentrar no motor.
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);
    pimpl_->onTetoExcedido_ = std::move(cb);
}

void MotorDiarizacaoPyannoteCpp::fundirFalantes(const QString& origem, const QString& destino) {
    // ID-293c: funde `origem` em `destino` (multi-embedding). O destino acumula os
    // templates de ambos; identificarFalante() casa se QUALQUER um bater — assim a voz da
    // origem reconhece o destino sem ressuscitar (decisão do líder, spec item 7). Não se faz
    // média: as vozes eram distintas o bastante para virar slots separados; o centroide
    // cairia abaixo do THRESHOLD_PACIENTE para ambas.
    if (origem == destino)
        return; // no-op: nada a fundir

    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);

    auto itDestino =
        std::find_if(pimpl_->falantes.begin(), pimpl_->falantes.end(),
                     [&](const Impl::FalanteConhecido& f) { return f.nome == destino; });
    auto itOrigem = std::find_if(pimpl_->falantes.begin(), pimpl_->falantes.end(),
                                 [&](const Impl::FalanteConhecido& f) { return f.nome == origem; });

    // Idempotente/seguro: só funde quando AMBOS existem. Sem destino para acolher, remover a
    // origem perderia o template — preferimos no-op (a UI consolida apenas pares válidos).
    if (itDestino == pimpl_->falantes.end() || itOrigem == pimpl_->falantes.end()) {
        return;
    }

    // Move (não copia) os templates da origem para o destino — o move transfere o ponteiro
    // de heap sem duplicar o dado biométrico em claro. Os vetores movidos ficam vazios na
    // origem (sem resíduo a zerar); o slot da origem é apagado em seguida.
    for (auto& tmpl : itOrigem->embeddings) {
        itDestino->embeddings.push_back(std::move(tmpl));
    }
    // itOrigem->embeddings agora contém vetores em estado movido-de (vazios). Apaga o slot.
    pimpl_->falantes.erase(itOrigem);
}

void MotorDiarizacaoPyannoteCpp::removerFalante(const QString& id) {
    // ID-293c: remove o slot `id` (ex.: descarte de ruído). ID-175: zera (OPENSSL_cleanse)
    // todos os templates biométricos do falante ANTES de soltar o slot. No-op se não existe.
    std::lock_guard<std::mutex> lk(pimpl_->mutexFalantes_);

    auto it = std::find_if(pimpl_->falantes.begin(), pimpl_->falantes.end(),
                           [&](const Impl::FalanteConhecido& f) { return f.nome == id; });
    if (it == pimpl_->falantes.end())
        return;

    zeroarEmbeddingsFalante(it->embeddings);
    pimpl_->falantes.erase(it);
}
