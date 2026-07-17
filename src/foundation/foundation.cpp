#include "foundation/foundation.hpp"
#include "backend/analisador_sidecar.hpp" // W-M2 BLOCO 3: adapter do sidecar Python
#include "backend/capturador_audio.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "backend/motor_diarizacao_pyannote.hpp" // ID-302: único motor de diarização vivo
#include "backend/motor_diarizacao_sherpa.hpp"   // R2-T3a: diarização em LOTE pós-stop
#include "backend/motor_sherpa_whisper.hpp"      // R1.6: layout do modelo sherpa (fonte da verdade)
#include "backend/motor_whisper.hpp"
#include "backend/repositorio_perfil_voz.hpp"  // W-M3 T5: perfil de voz do médico no STOP
#include "backend/resolvedor_chave_mestra.hpp" // W-M3 T5: decifrar o nome do médico p/ alias
#include "backend/wav_writer.hpp"              // W-M2 BLOCO 3: WAV temp do sidecar (LGPD, zeroing)
#include "foundation/IAliasMapCache.hpp"
#include "foundation/IAnalisadorPosSessao.hpp" // W-M2 BLOCO 3: porta de análise pós-sessão
#include "foundation/IProcessadorComandos.hpp" // ID-183: tipo de retorno de comandos()
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/audio_constants.hpp"
#include "foundation/segmento_transcricao.hpp"
#include "middleware/anonimizador_lgpd.hpp"
#include "middleware/detector_gpu.hpp"
#include "middleware/gerenciador_prompts.hpp" // ID-42: initial prompt por especialidade
#include "middleware/processador_comandos.hpp"
#include "middleware/sanitizador_medico.hpp"
#include "middleware/secure_buffer.hpp"
#include "middleware/seletor_engine.hpp" // R1.4: seleção de engine STT por vendor de GPU
#include "middleware/supressor_ruido.hpp"
#include "middleware/vad_silero_whisper.hpp" // ID-323 F2: gate VAD Silero nativo + seleção
#include "utils/criptografia.hpp"
#include "utils/settings_keys.hpp"
#include <QCoreApplication> // FIX: drena metacalls postados pelos workers em pararSessao
#include <QDateTime>
#include <QDebug>
#include <QEvent> // FIX: QEvent::MetaCall (drenagem do save/emit do flush em pararSessao)
#include <QFile>
#include <QFileInfo> // ID-306: tamanho real do modelo em disco
#include <QFuture>
#include <QJsonArray> // ID-306: fallback sizeMB do catálogo
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths> // ID-323 F2: diretório de modelos para o VAD Silero
#include <QVector>
#include <algorithm> // std::remove_if / std::min / std::max
#include <cmath>     // std::sqrt (RMS do bloco para a detecção de pausa relativa)
#include <cstdlib>   // std::llabs (R2-T3a: distância temporal no casamento)
#include <limits>    // std::numeric_limits (R2-T3a: fallback do casamento)
#include <mutex>
#include <openssl/crypto.h>
#include <openssl/rand.h>

/**
 * @file foundation.cpp
 * @brief Implementação do orquestrador Foundation.
 *
 * Camada: Foundation (Core)
 * Depende apenas de interfaces (IMotorTranscricao, IAudioCaptura, etc.).
 * Os adapters concretos são criados em inicializar() ou injetados pelo
 * construtor de teste.
 */

namespace {

// ID-311: logging diagnóstico atrás de TRANSCRITOR_DEBUG_AUDIO. Prova se as amostras
// chegam à Foundation, se o buffer enche aos 3s e se o worker chega ao whisper.
bool debugAudioAtivo() {
    static const bool ativo = qEnvironmentVariableIsSet("TRANSCRITOR_DEBUG_AUDIO");
    return ativo;
}

// Resolucao de caminho de modelo ciente do engine.
//
// whisper.cpp carrega um ARQUIVO unico `ggml-<nome>.bin` via GerenciadorModelos.
// whisper-sherpa carrega um DIRETORIO (3 arquivos ONNX: encoder + decoder + tokens).
// O subdir canonico e fixo (MotorSherpaWhisper::kSubdirModelo); o nomeModelo do
// QSettings (namespace whisper.cpp) e ignorado para o sherpa.
//
// dirModelos e derivado igual ao GerenciadorModelos::Impl (AppConfigLocation +
// "/models"); reproduzir aqui evita ampliar a interface do gerenciador so para
// expor o diretorio-base, e a Foundation ja e o composition root que conhece o
// engine selecionado.
QString resolverCaminhoModelo(const QString& engine, const QString& nomeModelo,
                              GerenciadorModelos* gerenciador) {
    if (engine == QLatin1String(SeletorEngine::kEngineSherpa)) {
        const QString dirModelos =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
            QStringLiteral("/models");
        return dirModelos + QStringLiteral("/") +
               QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo);
    }
    return gerenciador ? gerenciador->caminhoModelo(nomeModelo) : QString{};
}

// Validacao de existencia ciente do formato.
// whisper.cpp => ARQUIVO (QFile::exists); whisper-sherpa => DIRETORIO com os 3
// arquivos ONNX nativos (delega ao adapter para nao duplicar nomes de arquivo).
bool modeloExisteNoDisco(const QString& engine, const QString& caminho) {
    if (caminho.isEmpty())
        return false;
    if (engine == QLatin1String(SeletorEngine::kEngineSherpa))
        return MotorSherpaWhisper::modeloPresenteEm(caminho);
    return QFile::exists(caminho);
}

// ID-42: mapeia o valor de QSettings (SK::kEspecialidadeMedica) para o enum do
// GerenciadorPrompts. Case-insensitive; valor desconhecido/ausente => Geral
// (fail-safe: prompt genérico em vez de nenhum). Tabela alinhada com listarEspecialidades().
GerenciadorPrompts::Especialidade especialidadeDeTexto(const QString& valor) {
    const QString v = valor.trimmed().toLower();
    using E = GerenciadorPrompts::Especialidade;
    if (v == "cardiologia")
        return E::Cardiologia;
    if (v == "neurologia")
        return E::Neurologia;
    if (v == "psiquiatria")
        return E::Psiquiatria;
    if (v == "ortopedia")
        return E::Ortopedia;
    if (v == "pediatria")
        return E::Pediatria;
    if (v == "cirurgia")
        return E::Cirurgia;
    if (v == "ginecologia")
        return E::Ginecologia;
    if (v == "dermatologia")
        return E::Dermatologia;
    if (v == "oftalmologia")
        return E::Oftalmologia;
    return E::Geral; // "geral" e qualquer desconhecido
}

// ID-42: lê SK::kEspecialidadeMedica e aplica o initial prompt correspondente ao
// motor STT. Idempotente e barato (string lookup); seguro de chamar tanto em
// inicializar() quanto a cada iniciarSessao(). Sem PII no log (só o nome da
// especialidade, que é metadado de configuração, não dado médico).
void aplicarPromptEspecialidade(IMotorTranscricao* motor, GerenciadorPrompts* gp) {
    if (!motor || !gp)
        return;
    const QString especialidadeStr =
        QSettings().value(SK::kEspecialidadeMedica, "geral").toString();
    const auto esp = especialidadeDeTexto(especialidadeStr);
    motor->definirPromptInicial(gp->obterPrompt(esp));
    qDebug() << "Foundation: initial prompt aplicado para especialidade" << especialidadeStr;
}

// W-M2 BLOCO 3: nome do enum ErroSidecar (ADR-0003) — NUNCA texto livre do processo
// (o stdout/stderr do sidecar pode carregar texto de paciente/traceback, PII). Usado
// tanto pelo caminho de erro SÍNCRONO (falha ao escrever o WAV temp, em pararSessao)
// quanto pelo handler Foundation::onAnaliseFalhou (erro reportado pelo AnalisadorSidecar).
QString nomeErroSidecar(ErroSidecar erro) {
    switch (erro) {
    case ErroSidecar::SidecarAusente:
        return QStringLiteral("SidecarAusente");
    case ErroSidecar::Crash:
        return QStringLiteral("Crash");
    case ErroSidecar::Timeout:
        return QStringLiteral("Timeout");
    case ErroSidecar::SaidaInvalida:
        return QStringLiteral("SaidaInvalida");
    case ErroSidecar::VersaoContrato:
        return QStringLiteral("VersaoContrato");
    case ErroSidecar::ParamsInvalidos:
        return QStringLiteral("ParamsInvalidos");
    case ErroSidecar::WavAusente:
        return QStringLiteral("WavAusente");
    case ErroSidecar::WavInvalido:
        return QStringLiteral("WavInvalido");
    case ErroSidecar::ModeloAusente:
        return QStringLiteral("ModeloAusente");
    case ErroSidecar::SemGpu:
        return QStringLiteral("SemGpu");
    case ErroSidecar::FalhaInferencia:
        return QStringLiteral("FalhaInferencia");
    }
    return QStringLiteral("Desconhecido"); // fail-safe: enum futuro sem case mapeado
}

// W-M3 T5: decifra o nome do médico (mesmo padrão de DoctorLock::setupUi, ID-148) para
// uso como ALIAS default quando o sidecar sugere rotulo_sugerido == "MEDICO" para um
// cluster (onAnaliseConcluida). Fallback "MÉDICO" em qualquer desfecho sem nome
// utilizável (chave ausente, keyring indisponível, decrypt falhou, nome vazio) — nunca
// deixa o alias vazio. NUNCA usa pimpl_->cripto (chave de SESSÃO, já neutralizada no
// STOP) — resolve a chave do PROCESSO via ChaveMestra::doProcesso(), como o
// RepositorioPerfilVoz faz internamente.
QString nomeMedicoDecifrado() {
    QSettings s;
    const QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
    if (enc.isEmpty())
        return s.value(SK::kDoctorNomeMedico, QStringLiteral("MÉDICO")).toString();

    QString chave = ChaveMestra::doProcesso(); // ID-169: keystore do SO
    if (chave.isEmpty())
        return QStringLiteral("MÉDICO");

    Criptografia c;
    // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
    QByteArray chaveUtf8 = chave.toUtf8();
    c.setChaveMestre(SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
    if (!chaveUtf8.isEmpty())
        OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
    OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));

    auto dec = c.descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
    if (dec && !dec->empty())
        return QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
    return QStringLiteral("MÉDICO");
}

} // namespace

struct Foundation::Impl {
    // Ports — armazenados como abstrações (DIP)
    std::unique_ptr<IMotorTranscricao> motor;
    std::unique_ptr<IMotorDiarizacao> diarizacao;
    std::unique_ptr<IAudioCaptura> capturador;
    std::unique_ptr<ICriptografia> cripto;
    std::unique_ptr<IRepositorioSessao> repositorio; // nullptr até ID 07

    // ── R2-T3a: diarização em LOTE pós-stop (estilo whisperX) ──────────────────
    // Porta IDiarizadorLote (DIP). ownedDiarizadorLote criado em inicializar() no path
    // de produção (MotorDiarizacaoSherpa); diarizadorLote_ aponta para o owned OU para
    // um injetado (raw não-owning, via setDiarizadorLote — testes/composition root).
    std::unique_ptr<IDiarizadorLote> ownedDiarizadorLote;
    IDiarizadorLote* diarizadorLote_ = nullptr;
    // PCM da SESSÃO INTEIRA (16 kHz mono), acumulado durante a captura. ~116 MB p/ 30 min
    // (aceitável no alvo de 4 GB). SecureBuffer: zerado (OPENSSL_cleanse) ao
    // final/reset/realloc (LGPD — dado biométrico de voz). Tocado SÓ na thread do objeto
    // (processarAudio é slot) na captura; em pararSessao a captura já parou e o snapshot
    // é movido para o worker — sem acesso concorrente.
    SecureBuffer<float> pcmSessao;
    // Âncora temporal: wall-clock (Unix ms) do início da gravação. Os turnos de
    // diarização são relativos a 0=início; os ts_ms dos segmentos são absolutos. A
    // diferença converte um no outro no casamento por sobreposição.
    int64_t inicioSessaoMs_ = 0;
    // Future do worker de diarização em lote (prevenir UAF no destrutor; só 1 por vez).
    QFuture<void> diarizacaoLoteFuture_;

    // ── W-M2 BLOCO 3: análise pós-sessão via sidecar Python (pivô híbrido) ─────────
    // Porta IAnalisadorPosSessao (DIP), mesmo padrão de ownership duplo do
    // diarizadorLote_ acima. ownedAnalisador criado em inicializar() no path de
    // produção (AnalisadorSidecar); analisador_ aponta para o owned OU para um
    // injetado (raw não-owning, via setAnalisadorPosSessao — testes/composition root).
    // O caminho NOVO (sidecar) é preferido quando analisador_->disponivel(); a
    // diarização em LOTE C++ acima vira FALLBACK (sidecar não empacotado/instalado).
    std::unique_ptr<IAnalisadorPosSessao> ownedAnalisador;
    IAnalisadorPosSessao* analisador_ = nullptr;
    // Snapshot (sessaoId, âncora temporal) da sessão em análise — capturado no STOP,
    // ANTES de sessaoAtualId_/inicioSessaoMs_ serem resetados (passo 3 de pararSessao).
    // Consumido pelos handlers onAnaliseConcluida/onAnaliseFalhou quando o sinal do
    // sidecar chega (assíncrono — o processo Python pode levar minutos).
    int sessaoIdEmAnalise_ = -1;
    int64_t inicioSessaoMsEmAnalise_ = 0;
    // Caminho do WAV temporário escrito para o sidecar — guardado para apagar (zeroing,
    // LGPD) em QUALQUER desfecho (sucesso/falha/erro síncrono de escrita), via
    // finalizarAnalisePosSessao. Vazio = nenhuma análise em curso.
    QString wavPathSalvo_;
    // W-M3 T5: repositório do perfil de voz do médico (perfil_voz_medico.enc),
    // consultado em pararSessao() para preencher ParamsAnalise.embeddingMedico/Dim.
    // Membro por VALOR (não porta/DIP) — RepositorioPerfilVoz é um adapter concreto
    // sem consumidor além deste, e já resolve a própria testabilidade via cripto
    // injetável no construtor (default nullptr → ChaveMestra::doProcesso(), mesmo
    // padrão dos testes de test_frontend.cpp/test_app_bootstrap.cpp: QSKIP quando o
    // keyring está indisponível no ambiente de teste).
    RepositorioPerfilVoz perfilRepo_;
    // Caminho do modelo STT resolvido na última carga bem-sucedida (inicializar()) —
    // cache para o RELOAD LAZY em iniciarSessao(): o caminho sidecar chama
    // motor->descarregarModelo() para liberar VRAM antes do subprocesso, e a próxima
    // sessão precisa recarregar sem reimplementar a resolução de caminho/engine aqui.
    QString caminhoModeloCarregado_;

    // ID-229: estágios de pipeline como portas (DIP). vad/supressor são raw
    // não-owning (injetados ou apontando para os ownedXxx criados internamente).
    IProcessadorVAD* vad = nullptr;
    ISupressorRuido* supressor = nullptr;
    // Ownership dos concretos quando a Foundation os cria (fallback de produção).
    // ID-323 F2: tipo da PORTA (não ProcessadorVAD) — o composition root injeta o
    // VadSileroWhisper (neural) quando o modelo VAD existe, senão o ProcessadorVAD.
    std::unique_ptr<IProcessadorVAD> ownedVAD;
    std::unique_ptr<SupressorRuido> ownedSupressor;

    // Middleware sem interface própria ainda
    std::unique_ptr<ProcessadorComandos> comandos;
    std::unique_ptr<SanitizadorMedico> sanitizador;
    std::unique_ptr<MascaradorPII> lgpd;
    std::unique_ptr<GerenciadorModelos> gerenciadorModelos;

    // ID-42: GerenciadorPrompts cacheado (construção popula um QMap de 10 strings —
    // não é caro, mas criá-lo por frame seria desperdício). O prompt é aplicado ao
    // motor em inicializar() e reaplicado em iniciarSessao() (caso a especialidade
    // tenha mudado entre sessões), NÃO por frame: o initial prompt do Whisper é
    // estado do contexto de decode, persiste entre chamadas a transcrever().
    std::unique_ptr<GerenciadorPrompts> gerenciadorPrompts;

    // Raw non-owning ports para carregar sessão (ownership na JanelaPrincipal)
    IRepositorioSegmentos* repositorioSegmentos_ = nullptr;
    IAliasMapCache* aliasCache_ = nullptr;

    // ID-150: ID da sessão ativa; -1 = nenhuma sessão em andamento
    int sessaoAtualId_ = -1;

    DetectorGPU detector;
    std::atomic<bool> ativa{
        false}; // ID-190: lido de worker QtConcurrent + escrito de pararSessao → UB sem atomic
    IEngineFactory* engineFactory_ = nullptr; // raw non-owning; ownership em JanelaPrincipal
    SecureBuffer<float> bufferAcumulado;
    // ID-322 / R1.5: estado do chunking VAD-driven. `houveFalaNoBuffer` é setado
    // quando o VAD acusa voz no bloco recebido; é o "houveFala" da política de
    // despacho (fim de fala só corta uma janela que CONTÉM fala). Resetado ao
    // despachar a janela e em pararSessao() junto com o bufferAcumulado. Acessado só
    // na thread do objeto (processarAudio é slot de amostrasProntas) — sem mutex.
    bool houveFalaNoBuffer = false;
    // Fix de performance: silêncio contíguo no FIM do buffer, acumulado de forma
    // INCREMENTAL (O(bloco)) a cada callback — substitui o segmentosFala neural O(n²)
    // sobre o buffer inteiro. Resetado ao despachar a janela e em pararSessao(). Acessado
    // só na thread do objeto (slot) — sem mutex, como houveFalaNoBuffer.
    int64_t silencioFinalMs = 0;
    // Nível de fala recente (EMA do RMS dos blocos de fala REAL). Referência para a
    // detecção de PAUSA RELATIVA (Foundation::ehPausa): calibra o fim-de-fala ao
    // mic/ambiente em vez de um limiar absoluto. Atualizado só em blocos de fala (não
    // pausa) — senão a EMA cairia. Resetado para 0 onde silencioFinalMs é resetado
    // (iniciar/parar sessão). Acessado só na thread do objeto (slot) — sem mutex.
    double nivelFalaEma = 0.0;
    QString ultimoFalante;
    std::mutex mutexFalante_; // ID-143: protege ultimoFalante contra data race em workers paralelos

    // ID-119: rastreamento de QFutures para prevenir UAF no destrutor
    QVector<QFuture<void>> transcricoesEmProcesso;
    std::mutex mutexFuturos;

    // ── ID-347: decode INTERMEDIÁRIO (texto parcial ao vivo) ──────────────────────
    // Flag best-effort: true enquanto um decode intermediário está em voo no thread pool.
    // atomic porque é lida/escrita pela thread do objeto (agendar) E pelo worker
    // QtConcurrent (zera ao fim) — evita UB de data race. Quando true, processarAudio
    // PULA novos intermediários (≤1 concorrente; o FINAL nunca espera >1 decode no mutex
    // do motor). Resetada em iniciar/pararSessao.
    std::atomic<bool> intermediarioEmVoo{false};
    // Wall-clock (Unix ms) do ÚLTIMO intermediário disparado nesta frase. 0 = nenhum ainda.
    // Tocado só na thread do objeto (processarAudio é slot). Resetado a 0 ao despachar a
    // janela final (nova frase) e em iniciar/pararSessao.
    int64_t ultimoIntermediarioMs = 0;
    // Futures dos workers de decode intermediário em voo — lista PRÓPRIA (separada dos
    // finais) para drenar no pararSessao/dtor sem confundir com o caminho final. Protegida
    // pelo mesmo mutexFuturos (toda manipulação de listas de futures passa por ele).
    QVector<QFuture<void>> intermediariosEmProcesso;
};

// ── Construtor de produção ────────────────────────────────────────────────────

Foundation::Foundation(QObject* parent) : IFoundation(parent), pimpl_(std::make_unique<Impl>()) {
    // Registrar metatypes para sinais cross-thread (ID-15, ID-29)
    // Movido do inicializar() para garantir disponibilidade antes de carregarSessao
    qRegisterMetaType<QVector<SegmentoTranscricao>>("QVector<SegmentoTranscricao>");
    qRegisterMetaType<QMap<QString, QString>>("QMap<QString,QString>");
}

// ── Construtor de teste (DI) ──────────────────────────────────────────────────

Foundation::Foundation(std::unique_ptr<IMotorTranscricao> motor,
                       std::unique_ptr<IMotorDiarizacao> diarizacao,
                       std::unique_ptr<IAudioCaptura> capturador,
                       std::unique_ptr<ICriptografia> cripto, QObject* parent)
    : IFoundation(parent), pimpl_(std::make_unique<Impl>()) {
    // Registrar metatypes para sinais cross-thread (ID-15, ID-29)
    // Movido do inicializar() para garantir disponibilidade antes de carregarSessao
    qRegisterMetaType<QVector<SegmentoTranscricao>>("QVector<SegmentoTranscricao>");
    qRegisterMetaType<QMap<QString, QString>>("QMap<QString,QString>");

    pimpl_->motor = std::move(motor);
    pimpl_->diarizacao = std::move(diarizacao);
    pimpl_->capturador = std::move(capturador);
    if (cripto)
        pimpl_->cripto = std::move(cripto);

    // ID-230: IAudioCaptura é porta QObject — connect tipado via ponteiro-de-membro
    // (sem IQObjectAdapter/dynamic_cast).
    if (pimpl_->capturador) {
        connect(pimpl_->capturador.get(), &IAudioCaptura::amostrasProntas, this,
                &Foundation::processarAudio);
    }
}

Foundation::~Foundation() {
    // ID-119: aguarda transcrições pendentes antes de destruir pimpl_
    // Previne UAF de pimpl_->{vad,motor,diarizacao} em worker threads.
    {
        std::lock_guard<std::mutex> lock(pimpl_->mutexFuturos);
        for (auto& f : pimpl_->transcricoesEmProcesso)
            f.waitForFinished();
        // ID-347: drena também os workers de decode intermediário (tocam motor/this).
        for (auto& f : pimpl_->intermediariosEmProcesso)
            f.waitForFinished();
    }
    // R2-T3a: aguarda o worker de diarização em lote (toca diarizadorLote_/repos/this).
    if (pimpl_->diarizacaoLoteFuture_.isRunning())
        pimpl_->diarizacaoLoteFuture_.waitForFinished();
}

// ── inicializar() ─────────────────────────────────────────────────────────────

bool Foundation::inicializar() {
    try {
        // Criar adapters concretos apenas se não foram injetados (path de produção)
        if (!pimpl_->capturador) {
            auto cap = std::make_unique<CapturadorAudio>(this);
            // ID-230: connect tipado via porta (sinal herdado de IAudioCaptura).
            connect(cap.get(), &IAudioCaptura::amostrasProntas, this, &Foundation::processarAudio);
            pimpl_->capturador = std::move(cap);
        }

        // ID-380 (decisão do líder): whisper.cpp (beam search) é o default de STT para
        // TODO vendor de GPU (NVIDIA/AMD/Intel/CPU) — não há mais recomendação por
        // vendor. sherpa-onnx (greedy-only) só roda via override EXPLÍCITO do usuário
        // (QSettings), nunca por seleção automática. Motivo: auditoria A3/E2 mediu CER
        // ~3x pior no decode greedy-only do sherpa comparado a beam search (ganho de
        // qualidade domina o custo de compute extra). Reusado abaixo para resolver o
        // caminho do modelo (ciente do engine). Default fora do path de produção:
        // kEngineWhisper.
        QString engineEfetivo = QString::fromLatin1(SeletorEngine::kEngineWhisper);
        if (!pimpl_->motor) {
            if (pimpl_->engineFactory_) {
                // Override consciente persistido (vazio = "automático" → recomenda).
                const QString engineGravado = QSettings().value(SK::kAiEngine).toString();
                // vendor já detectado no construtor do Impl (DetectorGPU).
                const auto vendor = SeletorEngine::mapearVendor(pimpl_->detector.getVendor());
                // Predicado de disponibilidade = o registry congelado (C4: nunca
                // selecionar um engine não-registrado/não-compilado).
                auto* factory = pimpl_->engineFactory_;
                const auto sel =
                    SeletorEngine::selecionar(engineGravado, vendor, [factory](const QString& k) {
                        return factory->temEngine(k);
                    });
                engineEfetivo = sel.engine;

                if (sel.overrideRespeitado) {
                    qInfo() << "Foundation: engine STT por escolha do usuario:" << engineEfetivo
                            << "(vendor" << pimpl_->detector.getVendor() << ")";
                    if (sel.overrideInadequado) {
                        // Respeitamos a escolha, mas avisamos: sherpa-onnx é CUDA-only
                        // e numa GPU não-NVIDIA cai para CPU no onnxruntime (lento).
                        qWarning() << "Foundation: engine" << engineEfetivo
                                   << "escolhido manualmente e CUDA-only; em GPU não-NVIDIA"
                                   << "(vendor" << pimpl_->detector.getVendor()
                                   << ") cairá para CPU no onnxruntime (lento). Considere"
                                   << "'whisper' (Vulkan) ou deixe a seleção automática.";
                    }
                } else {
                    qInfo() << "Foundation: engine STT recomendado por vendor:" << engineEfetivo
                            << "(vendor" << pimpl_->detector.getVendor() << ", backend"
                            << pimpl_->detector.getNomeBackend() << ")";
                    if (!engineGravado.isEmpty() &&
                        engineGravado.compare(QString::fromLatin1(SeletorEngine::kEngineAuto),
                                              Qt::CaseInsensitive) != 0) {
                        // O usuário tinha um engine gravado que NÃO existe neste build
                        // (ex.: "whisper-sherpa" sem WITH_SHERPA_ONNX). Caiu na
                        // recomendação — registrar a causa, não falhar em silêncio.
                        qWarning() << "Foundation: engine gravado" << engineGravado
                                   << "não está registrado neste build — usando recomendação"
                                   << engineEfetivo;
                    }
                }

                if (factory->temEngine(engineEfetivo))
                    pimpl_->motor = factory->criar(engineEfetivo);
                else
                    qWarning() << "Foundation: engine selecionado nao registrado:" << engineEfetivo
                               << "usando MotorWhisper como fallback";
            }
            if (!pimpl_->motor) {
                pimpl_->motor = std::make_unique<MotorWhisper>();
                engineEfetivo = QString::fromLatin1(SeletorEngine::kEngineWhisper);
            }
        }

        if (!pimpl_->diarizacao) {
            // ID-302: o motor de diarização legado (MotorDiarizacao, caminho "ecapa")
            // foi removido — era dead code deprecado e inalcançável em produção. O
            // único motor vivo é o orquestrador pyannote+CAM++ (ONNX C++). O QSettings
            // kDiarizacaoMotor deixou de ser um seletor (a migração de boot em
            // AppBootstrap ainda normaliza valores legados "ecapa" → "pyannote").
            auto motorPy = std::make_unique<MotorDiarizacaoPyannoteCpp>(this);
            // ID-293c: wira o aviso de teto (ID-293a) ao sinal Qt da Foundation. O
            // callback roda SOB o mutex do motor, na thread do worker QtConcurrent que
            // chama identificarFalante — por isso marshala via QueuedConnection (nunca
            // emite direto, nunca reentra no motor). `this` é a Foundation (vive enquanto
            // o motor existe: ambos no mesmo pimpl_). totalAtual/teto são by-value.
            motorPy->definirCallbackTetoExcedido([this](int totalAtual, int teto) {
                QMetaObject::invokeMethod(
                    this,
                    [this, totalAtual, teto]() { emit tetoFalantesExcedido(totalAtual, teto); },
                    Qt::QueuedConnection);
            });
            pimpl_->diarizacao = std::move(motorPy);
            pimpl_->diarizacao->inicializar();
        }

        // R2-T3a: diarizador em LOTE (pós-stop). Path de produção = MotorDiarizacaoSherpa
        // (sherpa OfflineSpeakerDiarization, clustering global). Só criado se NÃO houver
        // um injetado via setDiarizadorLote (testes). DIP: a Foundation só conhece a porta
        // IDiarizadorLote; o concreto é detalhe de composição. Espelha o padrão do motor
        // per-segmento acima. Sem inicialização eager: o adapter (re)cria o pipeline a cada
        // diarizar() — é stateless (não segura VRAM entre gravações).
        if (!pimpl_->diarizadorLote_) {
            pimpl_->ownedDiarizadorLote = std::make_unique<MotorDiarizacaoSherpa>();
            pimpl_->diarizadorLote_ = pimpl_->ownedDiarizadorLote.get();
        }

        // ── W-M2 BLOCO 3: analisador pós-sessão (sidecar Python whisperX+pyannote) ──
        // Path de produção = AnalisadorSidecar (subprocesso). Só criado se NÃO houver
        // um injetado via setAnalisadorPosSessao (testes/composition root) — mesmo
        // padrão de ownership duplo do diarizadorLote_ acima.
        if (!pimpl_->analisador_) {
            pimpl_->ownedAnalisador = std::make_unique<AnalisadorSidecar>(this);
            pimpl_->analisador_ = pimpl_->ownedAnalisador.get();
        }
        // Sem isso o connect Queued (cross-thread/cross-processo) do sinal
        // analiseConcluida falha em RUNTIME (warning silencioso), não em tempo de
        // compilação — cf. nota em IAnalisadorPosSessao.hpp.
        qRegisterMetaType<ResultadoSidecar>("ResultadoSidecar");
        // Conecta SEMPRE (injetado ou self-criado) — a Foundation reage aos sinais da
        // porta independentemente de quem a criou.
        connect(pimpl_->analisador_, &IAnalisadorPosSessao::analiseConcluida, this,
                &Foundation::onAnaliseConcluida, Qt::QueuedConnection);
        connect(pimpl_->analisador_, &IAnalisadorPosSessao::analiseFalhou, this,
                &Foundation::onAnaliseFalhou, Qt::QueuedConnection);
        connect(
            pimpl_->analisador_, &IAnalisadorPosSessao::progressoAnalise, this,
            [this](const QString& fase, int pct) {
                emit statusAlterado(
                    QString("Analisando falantes e texto final... %1 (%2%)").arg(fase).arg(pct));
            },
            Qt::QueuedConnection);

        if (!pimpl_->cripto) {
            pimpl_->cripto = std::make_unique<Criptografia>();
        }

        // ID-229: estágios de pipeline. Cria os concretos apenas se NÃO foram
        // injetados (path de produção). O overload de 5 params já pode ter setado
        // pimpl_->vad/supressor para mocks (raw não-owning) — não sobrescrever.
        if (!pimpl_->vad) {
            // ID-323 F2: gate de produção = VAD Silero NATIVO do whisper.cpp quando o
            // modelo ggml-silero existe no diretório de modelos; senão degrada para o
            // ProcessadorVAD (RMS híbrido do ID-311). criarVadParaPipeline() mantém a
            // porta IProcessadorVAD (DIP — a Foundation não muda, só o concreto). O
            // modelo VAD vive ao lado dos modelos STT (mesmo AppConfigLocation/models).
            const QString dirModelos =
                QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/models";
            const QString caminhoVad = dirModelos + "/ggml-silero-v6.2.0.bin";
            DetectorGPU detectorVad;
            pimpl_->ownedVAD =
                criarVadParaPipeline(caminhoVad.toStdString(), detectorVad.temSuporteGpu());
            pimpl_->vad = pimpl_->ownedVAD.get();
        }

        if (!pimpl_->supressor) {
            pimpl_->ownedSupressor = std::make_unique<SupressorRuido>();
            pimpl_->ownedSupressor->inicializar(audio::kSampleRate);
            // ID-311: supressor RNNoise entra DESLIGADO em produção (bypass). O
            // caminho zero-pad 160→480 atenuava a voz ~400× (RMS pós-supressor
            // ~0.0001), fechando o gate do VAD e impedindo o whisper de disparar.
            // Default do concreto já é false; explícito aqui como contrato do
            // composition root. Religar só após conserto com resample real 48k.
            pimpl_->ownedSupressor->definirHabilitado(false);
            pimpl_->supressor = pimpl_->ownedSupressor.get();
        }

        pimpl_->comandos = std::make_unique<ProcessadorComandos>(this);
        pimpl_->sanitizador = std::make_unique<SanitizadorMedico>();
        pimpl_->lgpd = std::make_unique<MascaradorPII>();
        pimpl_->gerenciadorModelos = std::make_unique<GerenciadorModelos>(this);
        pimpl_->gerenciadorPrompts = std::make_unique<GerenciadorPrompts>(); // ID-42

        connect(pimpl_->comandos.get(), &IProcessadorComandos::ajudaSolicitada, this,
                &Foundation::ajudaSolicitada);

        // Carregar modelo padrão do QSettings
        QSettings settings;
        QString nomeModelo = settings.value(SK::kAiModeloPadrao, "base").toString();
        // Caminho ciente do engine: whisper.cpp => ggml-*.bin; whisper-sherpa => diretorio ONNX.
        // R1.4: usa o engine EFETIVAMENTE selecionado (por vendor/override), nao o
        // valor cru de QSettings — mantem o caminho coerente com o motor criado.
        const QString& engine = engineEfetivo;
        QString path = resolverCaminhoModelo(engine, nomeModelo, pimpl_->gerenciadorModelos.get());
        // W-M2 BLOCO 3: cache do caminho resolvido — reload lazy em iniciarSessao()
        // após o caminho sidecar liberar VRAM via motor->descarregarModelo().
        pimpl_->caminhoModeloCarregado_ = path;

        qDebug() << "Foundation: Tentando carregar modelo:" << nomeModelo << "(engine" << engine
                 << ") em" << path;

        if (modeloExisteNoDisco(engine, path)) {
            if (pimpl_->motor->carregarModelo(path)) {
                qDebug() << "Foundation: Modelo carregado com sucesso!";
            } else {
                qCritical() << "Foundation: Falha crítica ao carregar arquivo do modelo!";
            }
        } else {
            qWarning() << "Foundation: Arquivo do modelo não encontrado em:" << path;
            qWarning() << "Foundation: Execute o Assistente de Configuração ou baixe o modelo.";
        }

        // ID-42: aplica o initial prompt da especialidade configurada ao motor.
        // Feito aqui (uma vez na inicialização) e reaplicado em iniciarSessao()
        // — não por frame: o initial prompt é estado do contexto de decode do
        // Whisper, persiste entre chamadas a transcrever().
        aplicarPromptEspecialidade(pimpl_->motor.get(), pimpl_->gerenciadorPrompts.get());

        // Registrar SegmentoTranscricao (outros metatypes já registrados nos construtores)
        qRegisterMetaType<SegmentoTranscricao>("SegmentoTranscricao");

        qDebug() << "Foundation: inicializado. Backend:" << pimpl_->detector.getNomeBackend();
        return true;
    } catch (const std::exception& e) {
        emit erroOcorrido(QString("Falha na inicialização: %1").arg(e.what()));
        return false;
    }
}

// ── inicializar(deps) — ID-232 ──────────────────────────────────────────────────

bool Foundation::inicializar(IEngineFactory* factory, IRepositorioSegmentos* repo,
                             IAliasMapCache* aliasCache) {
    // ID-232: wiring por parâmetro. Internamente reusa os setters (que continuam
    // corretos); só a API pública dos setters foi depreciada, então suprimimos o
    // warning de deprecated apenas neste ponto de uso legítimo.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    setEngineFactory(factory);
    setRepositorioSegmentos(repo);
    setAliasCache(aliasCache);
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    return inicializar(); // delega ao overload sem parâmetros
}

// ── inicializar(deps + estágios de pipeline) — ID-229 ────────────────────────────

bool Foundation::inicializar(IEngineFactory* factory, IRepositorioSegmentos* repo,
                             IAliasMapCache* aliasCache, IProcessadorVAD* vad,
                             ISupressorRuido* supressor) {
    // ID-229: injeta os estágios de pipeline antes de delegar. nullptr = a
    // Foundation cria o concreto próprio (self-owned) no inicializar() base.
    // Injetado = raw não-owning (ownership no composition root/teste).
    if (vad)
        pimpl_->vad = vad;
    if (supressor)
        pimpl_->supressor = supressor;

    // Reusa o wiring de ID-232 (factory/repo/alias) + criação dos demais adapters.
    return inicializar(factory, repo, aliasCache);
}

// ── Pipeline de Áudio ─────────────────────────────────────────────────────────

#include <QFuture>
#include <QtConcurrent>

// ── ID-186: converterParaFloat ──────────────────────────────────────────────────

std::vector<float> Foundation::converterParaFloat(const std::vector<int16_t>& amostras) const {
    // PCM int16 → float normalizado em [-1, 1). Divisor 32768.0f mantém o mesmo
    // mapeamento usado antes da extração (comportamento idêntico).
    std::vector<float> floats(amostras.size());
    for (size_t i = 0; i < amostras.size(); ++i) {
        floats[i] = static_cast<float>(amostras[i]) / 32768.0f;
    }
    return floats;
}

// ── ID-186: adicionarAoBuffer ─────────────────────────────────────────────────────

void Foundation::adicionarAoBuffer(std::vector<float>& buffer,
                                   const std::vector<float>& novos) const {
    // ID-275: append in-place sobre um std::vector CRU. O insert() abaixo realoca
    // o buffer quando o tamanho excede a capacidade — liberando o bloco antigo SEM
    // OPENSSL_cleanse. NÃO usar este helper para PCM sensível (LGPD): o acúmulo de
    // áudio em processarAudio cresce via SecureBuffer::anexar() (que zera o bloco
    // antigo). Mantido apenas para vetores não-sensíveis; o limiar de despacho é
    // avaliado pelo chamador.
    buffer.insert(buffer.end(), novos.begin(), novos.end());
}

// ── ID-186: processarBufferCompleto (corpo do worker QtConcurrent) ────────────────

void Foundation::processarBufferCompleto(IAudioFrame frame) {
    // ID-13/ID-176: frame.pcm é SecureVec (ZeroingAllocator) — o PCM de voz (dado
    // biométrico/LGPD) é zerado ao fim deste método por TIPO, no caminho normal E em
    // exceção (RAII). Nenhuma cópia adicional do PCM persiste fora dos buffers seguros.
    //
    // O VAD (porta IProcessadorVAD) consome const std::vector<float>& — fora do escopo
    // do ID-13. Espelhamos o PCM num SecureBuffer local (cópia também auto-zerável) só
    // para a chamada do VAD; o frame original segue para STT/diarização.
    SecureBuffer<float> vadInput(std::vector<float>(frame.pcm.begin(), frame.pcm.end()));

    // ID-311: prova que o worker de 3s ENTROU. Se este log nunca aparece: o worker não
    // é disparado (buffer não enche / backpressure). Se aparece mas "vad passou" não:
    // o VAD está descartando (ver [DEBUG_AUDIO] VAD).
    // ID-311: gate fatiado. O bloco aqui é a JANELA de fala já acumulada e despachada.
    // Chamar detectarVoz() sobre ela reprova fala com pausas (RMS médio diluído <
    // limiar) → whisper nunca era chamado. temEnergiaDeFala() fatia em frames de 30 ms
    // e abre se QUALQUER frame tiver voz (decisão do líder: falso-negativo >
    // falso-positivo).
    //
    // R1.7: este último gate usa ENERGIA (temEnergiaDeFala), a MESMA fonte de verdade
    // que decidiu o despacho em processarAudio. NÃO usar o caminho NEURAL aqui: a
    // janela despachada por fim-de-fala pode ser curta (~1,5 s de fala pausada) e o
    // whisper_vad poderia, marginalmente, não a aprovar — descartando silenciosamente
    // uma janela que o pipeline já julgou conter fala. Energia mantém os dois gates
    // coerentes (aprovou despachar ⇒ transcreve).
    const bool vadPassou = pimpl_->vad->temEnergiaDeFala(vadInput.vector());
    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] Foundation::processarBufferCompleto: ENTROU"
                          << "| pcm=" << frame.pcm.size() << "amostras"
                          << "| VAD passou=" << vadPassou;
    }

    if (vadPassou) {
        // R2-T3a: a diarização por-segmento AO VIVO foi REMOVIDA do caminho (over-
        // segmentava: cada fala virava uma pessoa nova). DiarizacaoAsync foi removido
        // (dead code). Ao vivo: STT normal + falante PROVISÓRIO (kFalantePendente).
        // Os rótulos pessoa_x são atribuídos em LOTE no pararSessao().
        //
        // transcrever() consome o quadro por move (ADR-0004).
        IAudioFrame frameSTT(std::vector<float>(frame.pcm.begin(), frame.pcm.end()),
                             frame.sampleRate, frame.canais);
        // ID-373/D1: captura a duração REAL da janela e o wall-clock do FECHAMENTO dela
        // ANTES de chamar transcrever() (decode leva 6-9s no hardware alvo). Sem isso,
        // ts_ms virava wall-clock PÓS-decode (não posição no áudio) e a duração da janela
        // era um valor fixo (3000ms) nunca condizente com a janela real (hoje até 10s) —
        // o casamento por sobreposição temporal em atribuirFalantesPorSobreposicao errava
        // sistematicamente o falante (ver auditoria 2026-07-08, achado D1).
        // ID-373 + review: duração REAL derivada dos campos do frame (NÃO de constante
        // mágica) — respeita o invariante do ID-13 (IAudioFrame.hpp): nada de presumir
        // 16kHz mono. Guarda contra divisão por zero em frame malformado.
        const int canaisSeguro = std::max(1, frame.canais);
        const int taxaSegura = std::max(1, frame.sampleRate);
        const int64_t duracaoJanelaMs = static_cast<int64_t>(frame.pcm.size()) * 1000 /
                                        (static_cast<int64_t>(taxaSegura) * canaisSeguro);
        const int64_t fimJanelaMs = QDateTime::currentMSecsSinceEpoch();
        // ID-311: prova que o whisper FOI chamado (logo antes de transcrever()). Se
        // este log aparece mas nenhum texto sai, o problema está no motor STT, não no
        // pipeline de captura/VAD.
        if (debugAudioAtivo()) {
            qInfo().noquote() << "[DEBUG_AUDIO] Foundation: chamando motor->transcrever()"
                              << "com" << frame.pcm.size() << "amostras (whisper)";
        }
        auto res = pimpl_->motor->transcrever(std::move(frameSTT));
        if (debugAudioAtivo()) {
            qInfo().noquote() << "[DEBUG_AUDIO] Foundation: transcrever() retornou. tem_valor="
                              << res.has_value()
                              << "texto_vazio=" << (res.has_value() ? res->texto.isEmpty() : true);
        }
        if (res.has_value() && !res->texto.isEmpty()) {
            SegmentoTranscricao seg;
            // ID-373/D1: ts_ms marca o FIM da janela no eixo do ÁUDIO (capturado ANTES
            // do decode, em fimJanelaMs) — não mais o wall-clock PÓS-decode (que somava
            // 6-9s de atraso do whisper e descolava o ts_ms da posição real no PCM,
            // quebrando o casamento por sobreposição temporal com os turnos da
            // diarização, cuja âncora é sempre posição-no-PCM desde 0).
            seg.ts_ms = fimJanelaMs;
            seg.duracao_ms = duracaoJanelaMs;
            // R2-T3a: falante PROVISÓRIO ao vivo (sem diarização per-segmento). NÃO
            // emite falanteAtivoAlterado — não há falante "ativo" definido ao vivo.
            seg.falante_id = QString::fromLatin1(kFalantePendente);
            seg.texto = res->texto;
            seg.confianca = res->confianca;

            // ID-161: emit + salvarSegmento na main thread (QSqlDatabase não é thread-safe)
            QMetaObject::invokeMethod(
                this,
                [this, seg]() mutable {
                    // ID-325: pós-processamento médico (SÓ pontuação/capitalização) APLICADO
                    // na thread do objeto, ANTES do emit/save — assim o texto EXIBIDO e
                    // PERSISTIDO (e o que a diarização em lote recarrega no pararSessao) já vem
                    // sanitizado. A EXPANSÃO de siglas foi DROPADA do pipeline (decisão do
                    // líder): é destrutiva para siglas curtas que colidem com palavras pt-BR
                    // comuns (ex.: "dor na perna" → "dor Narcóticos Anônimos perna"). A carga do
                    // dicionário fica intacta no SanitizadorMedico (futuro opt-in controlado).
                    // processarPontuacao() é read-only/idempotente → seguro aqui. Sem PII no log.
                    if (pimpl_->sanitizador)
                        seg.texto = pimpl_->sanitizador->processarPontuacao(seg.texto);
                    emit novaTranscricao(seg);
                    if (pimpl_->repositorioSegmentos_ && pimpl_->sessaoAtualId_ > 0) {
                        // ID-118: expected<void, ErroDb> — só precisamos de
                        // sucesso/falha aqui; a causa tipada vai pro log.
                        // ID-373: audioRefEnc segue vazio (não wired ao pipeline ainda,
                        // ver ID-06); duracao_ms real da janela vai no lugar seguinte.
                        auto r = pimpl_->repositorioSegmentos_->salvarSegmento(
                            pimpl_->sessaoAtualId_, seg.ts_ms, seg.falante_id, seg.texto, QString{},
                            seg.duracao_ms);
                        if (!r)
                            qWarning() << "Foundation: falha ao persistir segmento (sessao"
                                       << pimpl_->sessaoAtualId_ << ", erro"
                                       << static_cast<int>(r.error()) << ")";
                    }
                },
                Qt::QueuedConnection);
        }
    }
}

// ── ID-322 / R1.5: política de chunking VAD-driven (pura) ─────────────────────────

bool Foundation::deveDespacharJanela(bool houveFala, int64_t silencioFinalMs,
                                     int64_t duracaoBufferMs, int64_t silencioFimFalaMs,
                                     int64_t tetoMs, int64_t minFalaMs,
                                     int64_t silencioRespostaCurtaMs) {
    // (1) Teto duro: a janela já tem o tamanho máximo que o STT tolera (~60 s).
    // Despacha mesmo sem fim de fala (fala ininterrupta) E mesmo em silêncio puro
    // (limita o crescimento do bufferAcumulado — fail-safe de memória/LGPD).
    if (duracaoBufferMs >= tetoMs)
        return true;

    const int64_t falaMs = duracaoBufferMs - silencioFinalMs; // fala antes do silêncio final

    // (2) Fim de fala: precisa ter havido fala (senão não há o que transcrever —
    // silêncio puro abaixo do teto fica acumulando). O silêncio contíguo no FINAL do
    // buffer >= limiar clínico significa que a frase terminou.
    //
    // TAMBÉM exige um MÍNIMO de fala real no buffer (falaMs = buffer − silêncio final):
    // um chunk com < minFalaMs de fala real NÃO despacha por pausa — acumula com a
    // próxima fala. Isso mata os FRAGMENTOS (micro-pausa/hesitação entre palavras gera
    // chunks de 0,3–0,4 s que o Whisper transcreve como lixo: "E", "E aí"). O teto
    // continua despachando incondicionalmente (fail-safe acima).
    if (houveFala && silencioFinalMs >= silencioFimFalaMs && falaMs >= minFalaMs)
        return true;

    // (3) ID-378 — RESPOSTA CURTA seguida de silêncio longo. O gate (2) exige falaMs >=
    // minFalaMs para matar fragmentos de micro-pausa; o efeito colateral é que uma resposta
    // curta LEGÍTIMA ("sim", "uhum") nunca fecha por pausa e fica presa até o teto (~10 s
    // hoje, 28 s pós-ID-371): atraso na tela + janela quase-silenciosa que induz alucinação.
    // Este gatilho é o COMPLEMENTO exato do (2) (falaMs < minFalaMs vs falaMs >= minFalaMs):
    // quando o silêncio passa MUITO de uma pausa natural (~3x o silencioFimFalaMs), o
    // falante terminou — despacha o pouco que há. Exige falaMs > 0: buffer sem NENHUMA fala
    // real não despacha (seria janela vazia → alucinação), fica com o teto como fail-safe.
    if (houveFala && falaMs > 0 && falaMs < minFalaMs && silencioFinalMs >= silencioRespostaCurtaMs)
        return true;

    return false;
}

// ── Fix de performance: detecção de fim-de-fala INCREMENTAL O(bloco) ──────────────
//
// Antes (BUG O(n²)): processarAudio chamava segmentosFala (VAD NEURAL whisper_vad/Silero)
// sobre o bufferAcumulado INTEIRO e crescente a CADA callback (~100 ms) só para medir o
// silêncio final. O VAD neural leva ~3,3 s para 5 s de áudio; conforme a fala continua o
// buffer cresce (1 s→…→30 s) e cada chamada reprocessa tudo → quadrático, mais lento que
// tempo-real, entupindo o slot e impedindo o despacho ao STT ("transcreveu muito pouco").
//
// Agora (O(bloco)): o silêncio contíguo no FIM é rastreado de forma incremental. A cada
// bloco novo, decide-se fala/silêncio por ENERGIA (RMS, O(bloco)) e:
//   - bloco COM fala  → zera (a frase ainda está em curso);
//   - bloco SILÊNCIO  → soma a duração do bloco (silêncio acumulando no fim).
// O resultado alimenta deveDespacharJanela com a MESMA semântica (≥700 ms fecha a frase),
// sem nenhuma inferência neural sobre o buffer. Pura/estática → unit-testável.
int64_t Foundation::atualizarSilencioFinal(int64_t silencioFinalMsAtual, bool blocoTemFala,
                                           int64_t duracaoBlocoMs) {
    if (blocoTemFala)
        return 0; // fala reseta o contador de silêncio-no-fim (frase em curso)
    return silencioFinalMsAtual + duracaoBlocoMs; // silêncio contíguo cresce no fim
}

// ── Detecção de PAUSA RELATIVA ao nível de fala recente (pura) ────────────────────
//
// Um bloco é PAUSA se sua energia caiu bem abaixo do nível de fala recente. RELATIVO
// (não limiar absoluto) → calibra a qualquer mic: pausa ~0.035 vs fala ~0.2 = ~6x
// menor cai sob a fração; ambiente ruidoso (RMS ~0.035 > limiar absoluto 0.008) já não
// é confundido com fala. Sem referência ainda (EMA <= 0) → NÃO é pausa (fail-safe: não
// fecha a frase sem ter visto fala).
//
// ID-350 — fração RECALIBRADA: 0.35 → 0.5, medido no mic REAL do líder. Esse mic tem SNR
// baixo: fala ~0.066 vs pausa ~0.031 (razão ~0.47). Com 0.35 o limiar exigia ~3x menos
// energia que a fala (rmsBloco < 0.35·EMA) e NUNCA cruzava nas pausas reais → fim-de-fala
// nunca disparava em ditado contínuo. 0.5 detecta as pausas naturais desse mic; validado:
// 0 fragmentos no áudio real. Continua RELATIVO ao EMA, então segue robusto a outros mics.
bool Foundation::ehPausa(double rmsBloco, double nivelFalaEma) {
    constexpr double kFracaoPausa = 0.5;
    if (nivelFalaEma <= 0.0)
        return false;
    return rmsBloco < nivelFalaEma * kFracaoPausa;
}

// RMS de um bloco de PCM float: sqrt(média dos quadrados). 0 se vazio (pura).
double Foundation::calcularRmsBloco(const std::vector<float>& bloco) {
    if (bloco.empty())
        return 0.0;
    double somaQuad = 0.0;
    for (float x : bloco)
        somaQuad += static_cast<double>(x) * static_cast<double>(x);
    return std::sqrt(somaQuad / static_cast<double>(bloco.size()));
}

// ── ID-347: política de decode INTERMEDIÁRIO (texto parcial ao vivo) (pura) ─────────
// Todas as condições são obrigatórias (AND). Ordem barata→cara; emVoo primeiro (skip mais
// frequente). Ver foundation.hpp para o racional clínico de cada limiar.
bool Foundation::deveDispararIntermediario(bool houveFala, int64_t duracaoBufferMs,
                                           int64_t msDesdeUltimo, int64_t intervaloMs, bool emVoo,
                                           int64_t minBufferMs) {
    if (emVoo)
        return false; // best-effort: já há um decode intermediário em voo — pula
    if (!houveFala)
        return false; // silêncio puro: nada a transcrever
    if (duracaoBufferMs < minBufferMs)
        return false;                    // áudio insuficiente para um parcial útil
    return msDesdeUltimo >= intervaloMs; // respeita o intervalo entre parciais
}

// ── R2-T3a: casamento turno↔texto por SOBREPOSIÇÃO TEMPORAL (pura) ────────────────

QVector<SegmentoTranscricao>
Foundation::atribuirFalantesPorSobreposicao(const QVector<SegmentoTranscricao>& segmentos,
                                            const std::vector<SegmentoFalante>& turnos,
                                            int64_t inicioSessaoMs, int64_t duracaoSegMs) {
    QVector<SegmentoTranscricao> resultado = segmentos; // cópia (texto/ts preservados)

    // Sem turnos (diarização vazia / modelos ausentes): mantém o falante provisório.
    // NÃO inventa "pessoa_0" — a UI mostra o texto sem rótulo de pessoa (decisão de
    // design: não fabricar atribuição quando o clustering não rodou).
    if (turnos.empty())
        return resultado;

    for (SegmentoTranscricao& seg : resultado) {
        // ts_ms ABSOLUTO → offset RELATIVO ao início da gravação (âncora dos turnos).
        const int64_t tsRel = seg.ts_ms - inicioSessaoMs;
        // O ts_ms marca o FIM da janela transcrita; modelamos o intervalo do segmento
        // como [inicio, fim] com inicio = fim - dur (clamp em 0). ID-373: usa a duração
        // REAL da janela (seg.duracao_ms, capturada no despacho ao STT) quando
        // disponível — só cai no fallback fixo duracaoSegMs para segmentos LEGADOS
        // (duracao_ms == 0, gravados antes do ID-373).
        const int64_t dur = (seg.duracao_ms > 0) ? seg.duracao_ms : duracaoSegMs;
        const int64_t segFim = tsRel;
        const int64_t segIni = std::max<int64_t>(0, tsRel - dur);

        // Escolhe o turno de MAIOR sobreposição com [segIni, segFim]. Empate ou
        // sobreposição nula: fallback ao turno cujo ponto médio é o mais próximo do
        // segFim (determinístico — nunca deixa pendente havendo turnos).
        const SegmentoFalante* melhor = nullptr;
        // min(): qualquer overlap (mesmo negativo = sem sobreposição) supera o inicial,
        // garantindo que o 1º turno seja sempre escolhido e o fallback por distância
        // opere quando nenhum turno sobrepõe o segmento (caso "sem cobertura").
        int64_t melhorOverlap = std::numeric_limits<int64_t>::min();
        int64_t melhorDistancia = std::numeric_limits<int64_t>::max();
        for (const SegmentoFalante& t : turnos) {
            const int64_t tIni = static_cast<int64_t>(t.inicio_ms);
            const int64_t tFim = static_cast<int64_t>(t.fim_ms);
            const int64_t overlap = std::min(segFim, tFim) - std::max(segIni, tIni); // pode ser < 0
            const int64_t meio = (tIni + tFim) / 2;
            const int64_t distancia = std::llabs(meio - segFim);

            if (overlap > melhorOverlap ||
                (overlap == melhorOverlap && distancia < melhorDistancia)) {
                melhorOverlap = overlap;
                melhorDistancia = distancia;
                melhor = &t;
            }
        }
        if (melhor)
            seg.falante_id = melhor->pessoa_id;
    }
    return resultado;
}

// ── R2-T3a: corpo do worker QtConcurrent de diarização em LOTE pós-stop ──────────

void Foundation::diarizarLote(SecureVec<float> pcm, int sessaoId, int64_t inicioSessaoMs) {
    // RAII: garante o sinal de conclusão (diarizacaoEmProgresso(false)) em QUALQUER
    // caminho de saída (sucesso, retorno antecipado ou exceção). A UI nunca fica presa
    // no estado "processando falantes…". Marshala via QueuedConnection (thread do objeto).
    struct FimGuard {
        Foundation* self;
        ~FimGuard() {
            QMetaObject::invokeMethod(
                self, [self = self]() { emit self->diarizacaoEmProgresso(false); },
                Qt::QueuedConnection);
        }
    } fimGuard{this};

    // (1) Diariza o PCM da sessão inteira (16 kHz mono). const por contrato; o adapter
    // (sherpa) zera sua cópia plaintext interna. Vetor vazio = sem fala/modelos ausentes.
    std::vector<SegmentoFalante> turnos;
    if (pimpl_->diarizadorLote_)
        turnos = pimpl_->diarizadorLote_->diarizar(pcm, audio::kSampleRate);
    // LGPD: zera o PCM local assim que a diarização o consumiu — não segura o áudio
    // biométrico mais do que o necessário (o SecureVec também zeraria no dtor; explícito).
    if (!pcm.empty())
        OPENSSL_cleanse(pcm.data(), pcm.size() * sizeof(float));

    qInfo() << "Foundation: diarização em lote concluída —" << turnos.size() << "turno(s) (sessao"
            << sessaoId << ").";

    // (2)+(3)+(4)+(5) na THREAD DO OBJETO: carregarSegmentos/atualizarFalanteSegmento
    // tocam QSqlDatabase (não thread-safe — só a thread que criou a conexão), e o emit
    // de sinais Qt cross-thread exige marshalling. invokeMethod(QueuedConnection) move
    // todo o restante para a thread da Foundation. `turnos` é copiado (small) por valor.
    QMetaObject::invokeMethod(
        this,
        [this, turnos, sessaoId, inicioSessaoMs]() {
            if (!pimpl_->repositorioSegmentos_)
                return;

            // (2) Carrega os segmentos persistidos (transcritos ao vivo, falante pendente).
            auto segsR = pimpl_->repositorioSegmentos_->carregarSegmentos(sessaoId);
            if (!segsR) {
                qWarning() << "Foundation::diarizarLote: falha ao carregar segmentos da sessao"
                           << sessaoId << "(erro" << static_cast<int>(segsR.error()) << ")";
                return;
            }
            QVector<SegmentoTranscricao> segs = std::move(*segsR);

            // (3) Casa turnos↔texto por sobreposição temporal (função pura, testável).
            QVector<SegmentoTranscricao> atribuidos =
                atribuirFalantesPorSobreposicao(segs, turnos, inicioSessaoMs);

            // (4) UPDATE do falante de cada segmento no banco (idempotente; sem cifra —
            // falante é plaintext). Só atualiza os que mudaram (poupa I/O).
            for (const SegmentoTranscricao& seg : atribuidos) {
                auto r = pimpl_->repositorioSegmentos_->atualizarFalanteSegmento(
                    sessaoId, seg.ts_ms, seg.falante_id);
                if (!r)
                    qWarning() << "Foundation::diarizarLote: falha ao atualizar falante (sessao"
                               << sessaoId << ", erro" << static_cast<int>(r.error()) << ")";
            }

            // (5) Reflete na UI: reusa sessaoCarregada (a JanelaPrincipal já re-renderiza
            // editor + lista de falantes a partir dela). Carrega os aliases atuais (vazio
            // se sem cache) para não apagar nomes que o usuário tenha definido.
            QMap<QString, QString> aliases;
            if (pimpl_->aliasCache_)
                aliases = pimpl_->aliasCache_->buscarMapa(sessaoId);

            emit sessaoCarregada(atribuidos, aliases);
            emit statusAlterado("Pronto");
        },
        Qt::QueuedConnection);
}

// ── ID-186: processarAudio (orquestrador) ─────────────────────────────────────────

void Foundation::processarAudio(const std::vector<int16_t>& amostras) {
    if (!pimpl_->ativa)
        return;

    // ID-176: PCM de voz (dado biométrico/LGPD) sob SecureBuffer para que
    // OPENSSL_cleanse zere o bloco ao sair de processarAudio (RAII), inclusive em
    // exceção. converterParaFloat produz os floats; o supressor opera in-place.
    SecureBuffer<float> samplesFloat(converterParaFloat(amostras));
    // ID-229/ID-194: o supressor opera in-place sobre o buffer. Não cresce nunca —
    // pode ENCOLHER: as amostras de borda que não completam um frame de 160 são
    // retidas no buffer_sobra_ do supressor (streaming stateful) e pré-pendidas na
    // próxima chamada. O resize(menor) preserva a capacidade do bloco do SecureBuffer
    // (sem realloc), então as amostras "cortadas" continuam no bloco e são zeradas
    // pelo cleanse do SecureBuffer no fim do escopo (LGPD).
    pimpl_->supressor->processar(samplesFloat.vector());
    // ID-275: o acúmulo cresce o bufferAcumulado, então NÃO pode ser feito via
    // bufferAcumulado.vector().insert(...) — isso realocaria o std::vector interno
    // por fora do SecureBuffer e liberaria o bloco antigo (PCM/LGPD) SEM cleanse.
    // SecureBuffer::anexar() roteia o crescimento por redimensionar(), que zera
    // (OPENSSL_cleanse) o bloco antigo antes do realloc.
    pimpl_->bufferAcumulado.anexar(samplesFloat.vector().begin(), samplesFloat.vector().end());

    // R2-T3a: acumula o MESMO PCM (pós-supressor, 16 kHz mono) na janela da SESSÃO
    // INTEIRA — usada pela diarização em LOTE quando a gravação para. Diferente do
    // bufferAcumulado (esvaziado a cada despacho ao STT), o pcmSessao cresce até o
    // pararSessao()/limpar(). anexar() mantém a invariante de zeroização (LGPD: o bloco
    // antigo é zerado a cada realloc). ~116 MB p/ 30 min @16k — aceitável no alvo de 4 GB.
    // Tocado só na thread do objeto (processarAudio é slot); em pararSessao a captura já
    // parou e o snapshot é movido ao worker — sem race sobre este buffer.
    pimpl_->pcmSessao.anexar(samplesFloat.vector().begin(), samplesFloat.vector().end());

    // ── ID-322 / R1.5: chunking VAD-driven (substitui o gate de 3 s por relógio) ──
    //
    // Parâmetros da política (constantes locais; calibração clínica):
    //  - kSampleRate          16 kHz mono (taxa do pipeline).
    //  - kSilencioFimFalaMs   800 ms de silêncio contíguo no fim = frase terminou.
    //    ID-350 — RECALIBRADO sobre o áudio REAL do líder (2 min, ditado contínuo). O valor
    //    antigo de 2000 ms (faster-whisper VadOptions.min_silence_duration_ms) pressupunha
    //    ditado PAUSADO; em ditado CONTÍNUO real ele NUNCA disparava: a maior pausa contígua
    //    medida foi ~600 ms (locutor fala corrido, ~0 % de silêncio real), então a finalização
    //    caía sempre no teto, gerando cadência longa ("frases aparecem e somem, poucas palavras
    //    no fim") e linha provisória churnando. 800 ms finaliza em pausas NATURAIS (respiração,
    //    fim de frase) sem cortar micro-pausas/hesitações entre palavras. A fragmentação é
    //    contida por kMinFalaMs=250 (piso de fala real) + o teto de 10 s. Ver
    //    [[whisper-qualidade-whispercpp]].
    //  - kMinFalaMs           250 ms de fala REAL no buffer é o mínimo para despachar por
    //    pausa. Valor COMPROVADO: silero-vad min_speech_duration_ms = 250 (default da lib).
    //    Um chunk com menos que isso (micro-pausa entre 2 palavras) NÃO fecha a frase —
    //    acumula com a próxima fala. Com o silêncio-de-fim em 800 ms, este piso descarta
    //    rajadas de ruído curtíssimas e evita fechar a frase numa única hesitação curta.
    //  - kTetoMs              10 s — ID-350: CADÊNCIA de finalização (não só fail-safe).
    //    Alinhado ao dsnote (m_timeout = 10 s), app de referência. Em ditado contínuo (médico
    //    fala corrido, sem pausas ≥800 ms) este é o gatilho DOMINANTE da finalização. Medição
    //    no áudio real: teto de 10 s + pausa 800 ms/fração 0.5 deu 101 % de fidelidade ao texto
    //    falado, 0 fragmentos, latência ~9 s — vs 117 % do teto antigo de 28 s, que ALUCINA em
    //    janelas longas (o Whisper inventa em buffers extensos). Continua ≤ 30 s, então mantém
    //    o guard do ID-345: o whisper do sherpa-onnx (OfflineRecognizer) processa só os
    //    PRIMEIROS 30 s e DESCARTA o resto SILENCIOSAMENTE (offline-recognizer-whisper-impl.h);
    //    o sherpa NÃO fatia áudio > 30 s, TRUNCA. 10 s fica com larga margem sob esse limite e
    //    ainda corta a latência E a alucinação de janela longa. NÃO mexer no clamp de 30 s do
    //    motor. Ver ID-345 e ID-350.
    //
    // FIX DE PERFORMANCE: removido o kPisoVadMs e a chamada de segmentosFala (VAD NEURAL)
    // sobre o buffer inteiro — era O(n²) e entupia o slot. O fim-de-fala agora é medido
    // INCREMENTALMENTE por bloco (RMS), sem piso nem reprocessamento do buffer.
    // kSampleRate: fonte unica da verdade em audio_constants.hpp (audio::kSampleRate).
    constexpr int64_t kSampleRate = static_cast<int64_t>(audio::kSampleRate);
    constexpr int64_t kSilencioFimFalaMs =
        800;                            // ID-350: finaliza em pausa natural (ditado contínuo)
    constexpr int64_t kMinFalaMs = 250; // silero-vad min_speech_duration_ms
    constexpr int64_t kTetoMs = 10000;  // ID-350: cadência de finalização (dsnote m_timeout=10s)
    // ID-378: kSilencioFimFalaMs=800ms é pausa natural (respiração, fim de frase); 2500ms
    // seria ~3x isso e indicaria que o falante realmente parou, não hesitou. Ganho
    // pretendido: resposta curta ("sim") apareceria em ~2,6s em vez de esperar o teto.
    //
    // GATED ATÉ MEDIÇÃO (review adversarial 2026-07-15): o gate (3) de deveDespacharJanela
    // usa a MESMA condição de entrada do gate (2) (falaMs < minFalaMs), só trocando o
    // limiar de silêncio. O houveFala vem de VAD por ENERGIA (RMS), que não distingue
    // palavra de tosse/cadeira/clique — qualquer ruído acima do limiar já conta como
    // "fala". O gate (2) existe justamente para matar esse fragmento no teto (~10s); com
    // o gate (3) ativo em 2500ms, o mesmo lixo passaria a ser despachado 4-11x mais
    // frequente, alimentando mais alucinação do Whisper em vez de menos. A troca
    // latência-vs-alucinação precisa ser medida no áudio real do líder (mesma sessão de
    // medição do ID-371) antes de valer para produção — precedente: o AGC do ID-358 foi
    // "melhoria" não medida e foi revertido por piorar a transcrição.
    //
    // Valor abaixo (kTetoMs + 1) torna o gate (3) matematicamente inalcançável: o
    // silêncio acumulado nunca ultrapassa o teto, porque o gate (1) já despacha antes.
    // Para ATIVAR o gatilho em produção: trocar por 2500 (o valor pretendido, ~3x
    // kSilencioFimFalaMs) somente após medição.
    constexpr int64_t kSilencioRespostaCurtaMs = kTetoMs + 1; // ID-378 GATED: ver comentário acima

    const int64_t totalAmostras = static_cast<int64_t>(pimpl_->bufferAcumulado.tamanho());
    const int64_t duracaoBufferMs = totalAmostras * 1000 / kSampleRate;
    // Duração do BLOCO recém-chegado (não do buffer): base da contagem incremental.
    const int64_t duracaoBlocoMs =
        static_cast<int64_t>(samplesFloat.vector().size()) * 1000 / kSampleRate;

    // Decisão de fala/silêncio sobre o BLOCO NOVO (O(bloco)) por ENERGIA (RMS). É a
    // ÚNICA chamada de VAD no caminho quente — barata e confiável já em ~70–100 ms.
    //
    // R1.7: o VAD NEURAL (whisper_vad/Silero) não forma segmento sobre ~100 ms (precisa
    // de janela longa p/ min_speech/min_silence); por isso o gate por-bloco usa
    // temEnergiaDeFala (RMS). FIX DE PERFORMANCE: o caminho NEURAL (segmentosFala) sobre
    // o BUFFER INTEIRO foi REMOVIDO daqui — era O(n²) (reprocessava o buffer crescente a
    // cada callback, ~3,3 s para 5 s de áudio), entupia o slot e impedia o despacho ao
    // STT. O fim-de-fala agora é INCREMENTAL: silencioFinalMs acumula a duração dos blocos
    // de silêncio contíguos no fim e zera quando volta a fala (Foundation::atualizarSilencioFinal).
    const bool blocoTemFala =
        pimpl_->vad->temEnergiaDeFala(samplesFloat.vector()); // ONSET (sensível)

    // "houveFala" da política: só faz sentido cortar por fim-de-fala uma janela que
    // CONTÉM fala. Setado uma vez e mantido até o despacho esvaziar o buffer. O gate de
    // ONSET (temEnergiaDeFala/houveFalaNoBuffer) NÃO muda — só o fim-de-fala vira relativo.
    if (blocoTemFala)
        pimpl_->houveFalaNoBuffer = true;

    // FIM-DE-FALA RELATIVO: o limiar ABSOLUTO de temEnergiaDeFala (~0.008) classificava
    // o ambiente entre palavras (RMS ~0.035) como "fala" → silencioFinalMs nunca subia →
    // só despachava no teto/stop. Aqui a PAUSA é relativa ao nível de fala recente (EMA):
    // o bloco é pausa quando sua energia caiu bem abaixo da fala recente (~6x menor).
    const double rmsBloco = calcularRmsBloco(samplesFloat.vector());
    const bool blocoEhPausa = ehPausa(rmsBloco, pimpl_->nivelFalaEma);
    // Atualiza o nível de fala recente SÓ em blocos de fala REAL (não pausa), senão a EMA
    // cairia ao incorporar as pausas e a referência relativa colapsaria.
    if (blocoTemFala && !blocoEhPausa)
        pimpl_->nivelFalaEma = (pimpl_->nivelFalaEma <= 0.0)
                                   ? rmsBloco
                                   : (pimpl_->nivelFalaEma * 0.8 + rmsBloco * 0.2);

    // Silêncio contíguo no FIM do buffer — rastreado INCREMENTALMENTE (O(bloco)). Acumula
    // quando o bloco é PAUSA (energia caiu vs fala recente), zera quando NÃO é pausa.
    pimpl_->silencioFinalMs =
        atualizarSilencioFinal(pimpl_->silencioFinalMs, !blocoEhPausa, duracaoBlocoMs);
    const int64_t silencioFinalMs = pimpl_->silencioFinalMs;

    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] Foundation::processarAudio: recebidas="
                          << amostras.size() << "| bufferAcumulado=" << totalAmostras
                          << "amostras (" << duracaoBufferMs << "ms) | rmsBloco=" << rmsBloco
                          << "| nivelFalaEma=" << pimpl_->nivelFalaEma
                          << "| houveFala=" << pimpl_->houveFalaNoBuffer
                          << "| blocoTemFala=" << blocoTemFala << "| blocoEhPausa=" << blocoEhPausa
                          << "| silencioFinalMs=" << silencioFinalMs << "| teto=" << kTetoMs << "ms"
                          << "| silencioRespostaCurtaMs=" << kSilencioRespostaCurtaMs << "ms";
    }

    if (!deveDespacharJanela(pimpl_->houveFalaNoBuffer, silencioFinalMs, duracaoBufferMs,
                             kSilencioFimFalaMs, kTetoMs, kMinFalaMs, kSilencioRespostaCurtaMs)) {
        // ID-347: a janela final ainda NÃO fechou (frase EM CURSO). Antes de retornar,
        // agenda — best-effort — um re-decode INTERMEDIÁRIO da frase para exibir texto
        // parcial ao vivo. NÃO consome o bufferAcumulado (passa uma CÓPIA da cauda ao
        // worker); o acúmulo segue normal e o despacho final mais adiante usa o conteúdo
        // completo. Se um intermediário já está em voo, agendarIntermediario pula.
        agendarIntermediario(pimpl_->bufferAcumulado.vector(), duracaoBufferMs);
        return; // janela ainda não fechou (fala em curso / silêncio sob o teto): acumula
    }

    // Janela de fala fechada (fim de fala OU teto): vai despachar. Reseta o estado de
    // chunking para a próxima janela (o bufferAcumulado é esvaziado pelo move abaixo).
    pimpl_->houveFalaNoBuffer = false;
    pimpl_->silencioFinalMs = 0;
    // ID-347: nova frase começa após o despacho — zera o relógio do intermediário para que
    // o primeiro parcial da próxima frase respeite o intervalo a partir daqui (não herda o
    // último timestamp da frase recém-finalizada).
    pimpl_->ultimoIntermediarioMs = 0;

    // ID-176: move o PCM acumulado para fora do bufferAcumulado (zero cópia — o
    // std::move transfere o ponteiro de heap e esvazia o buffer, sem PCM residual).
    despacharAoMotor(std::move(pimpl_->bufferAcumulado.vector()));
}

// ── Despacho da janela acumulada ao motor STT (backpressure + worker) ─────────────
//
// Extraído de processarAudio para ser REUTILIZADO pelo flush de pararSessao (a última
// frase residual, que não fechou por fim-de-fala, é despachada no stop). Recebe o PCM
// por move (zero-cópia); aplica o backpressure (ID-115) e dispara o worker QtConcurrent.
// LGPD: no caminho de descarte (backpressure) o PCM cru é zerado manualmente.
void Foundation::despacharAoMotor(std::vector<float>&& audio) {
    std::vector<float> audioParaProcessar(std::move(audio));
    if (audioParaProcessar.empty())
        return; // nada a despachar (flush de buffer vazio)

    std::lock_guard<std::mutex> lock(pimpl_->mutexFuturos);
    // Limpa futuros já concluídos (evita crescimento indefinido do vetor)
    pimpl_->transcricoesEmProcesso.erase(
        std::remove_if(pimpl_->transcricoesEmProcesso.begin(), pimpl_->transcricoesEmProcesso.end(),
                       [](const QFuture<void>& f) { return f.isFinished(); }),
        pimpl_->transcricoesEmProcesso.end());

    // ID-115 backpressure: se já há workers de transcrição suficientes em voo,
    // descarta este bloco em vez de enfileirar ilimitadamente. Invariante: nº de
    // QtConcurrent::run pendentes ≤ 3 — limita uso de RAM (cada worker segura ~3s de
    // PCM + buffers de STT/diarização) e evita o thread pool acumular trabalho mais
    // rápido do que consome.
    if (pimpl_->transcricoesEmProcesso.size() >= 3) {
        qWarning() << "Foundation: backpressure — descartando bloco de áudio"
                   << "(3 workers de transcrição ativos)";
        // LGPD: audioParaProcessar é std::vector<float> CRU (não SecureVec). Neste
        // caminho ele não chega a ser copiado para o IAudioFrame (que faria o cleanse),
        // então zeramos o PCM biométrico manualmente antes do return — senão o bloco
        // de heap seria liberado em claro.
        OPENSSL_cleanse(audioParaProcessar.data(), audioParaProcessar.size() * sizeof(float));
        return;
    }

    // ID-13 (ADR-0004): empacota o PCM acumulado num IAudioFrame (16 kHz mono) —
    // o ctor copia para o SecureVec interno (auto-zerável); o worker o consome por move.
    pimpl_->transcricoesEmProcesso.append(
        QtConcurrent::run([this, frame = IAudioFrame(std::move(audioParaProcessar))]() mutable {
            processarBufferCompleto(std::move(frame));
        }));
}

// ── ID-347: agendamento do decode INTERMEDIÁRIO (texto parcial ao vivo) ────────────
//
// Best-effort: re-decoda periodicamente a frase EM CURSO reusando o recognizer já
// carregado (NÃO recria — OfflineRecognizer::Create leva ~6 s; o MotorSherpaWhisper
// guarda o recognizer e transcrever() o reusa sob seu mutex_ interno). Passa uma CÓPIA
// da CAUDA do buffer — NÃO consome o bufferAcumulado (o acúmulo e o despacho FINAL seguem
// inalterados). O mutex_ do motor serializa o intermediário com o final; o final tem
// prioridade natural (se um intermediário estiver em voo quando o final dispara, o final
// espera no mutex ≤ 1 decode — aceitável). PULA se já há um intermediário em voo (≤1
// concorrente). Lifetime: `this` vive enquanto o pimpl_ (e o motor) existem; os workers
// são drenados no pararSessao()/dtor antes de qualquer destruição (sem UAF, lição ID-161).
void Foundation::agendarIntermediario(const std::vector<float>& buffer, int64_t duracaoBufferMs) {
    // kSampleRate: fonte unica da verdade em audio_constants.hpp (audio::kSampleRate).
    constexpr int64_t kSampleRate = static_cast<int64_t>(audio::kSampleRate);
    constexpr int64_t kIntervaloIntermediarioMs = 1200; // espaçamento entre parciais
    constexpr int64_t kMinBufferIntermediarioMs = 1000; // mínimo p/ um parcial útil
    // ID-345: o whisper sherpa descarta áudio > 30 s SILENCIOSAMENTE. O parcial usa só a
    // CAUDA de até 30 s (= o limite do modelo, NÃO acima dele) — o início mais antigo da
    // frase é coberto pelo decode FINAL (janela inteira até o teto de 28 s) e pela natureza
    // incremental do parcial (o texto cresce). 30 s exatos NÃO disparam o guard do motor
    // (clampAmostras30s corta só > 30 s); ainda assim, na prática o teto de 28 s fecha a
    // frase antes — esta cauda quase nunca chega a 30 s.
    constexpr int64_t kMaxCaudaMs = 30000;

    if (!pimpl_->motor)
        return; // sem motor (caminho degradado): nada a re-decodar

    const int64_t agoraMs = QDateTime::currentMSecsSinceEpoch();
    // msDesdeUltimo: se nunca disparou nesta frase (ultimoIntermediarioMs==0), trata como
    // "intervalo já vencido" (dispara o 1º parcial assim que houver buffer suficiente).
    const int64_t msDesdeUltimo = (pimpl_->ultimoIntermediarioMs == 0)
                                      ? kIntervaloIntermediarioMs
                                      : (agoraMs - pimpl_->ultimoIntermediarioMs);

    if (!deveDispararIntermediario(pimpl_->houveFalaNoBuffer, duracaoBufferMs, msDesdeUltimo,
                                   kIntervaloIntermediarioMs,
                                   pimpl_->intermediarioEmVoo.load(std::memory_order_acquire),
                                   kMinBufferIntermediarioMs)) {
        return;
    }

    // Marca em voo ANTES de copiar/disparar (fecha a janela de corrida: o próximo bloco já
    // verá emVoo=true e pulará). store release pareia com o acquire na leitura acima.
    pimpl_->intermediarioEmVoo.store(true, std::memory_order_release);
    pimpl_->ultimoIntermediarioMs = agoraMs;

    // Scope guard: se algo entre marcar emVoo=true e enfileirar o worker LANÇAR (ex.:
    // std::bad_alloc ao copiar a cauda ou ao agendar o QtConcurrent::run), o flag ficaria
    // travado em true PARA SEMPRE (lição ID-166: lock_guard não reseta flags adjacentes no
    // unwinding) — desabilitaria todos os parciais da sessão silenciosamente. O guard reseta
    // o flag no unwinding e é DESARMADO (disarmed=true) só após o append bem-sucedido.
    struct AgendarGuard {
        std::atomic<bool>& f;
        bool disarmed = false;
        explicit AgendarGuard(std::atomic<bool>& flag) : f(flag) {}
        ~AgendarGuard() {
            if (!disarmed)
                f.store(false, std::memory_order_release);
        }
    } agendarGuard{pimpl_->intermediarioEmVoo};

    // Copia só a CAUDA de até 30 s para um SecureVec auto-zerável (LGPD). O buffer original
    // segue intacto no membro (este é só-leitura): o caminho final não é afetado.
    const int64_t maxAmostras = kMaxCaudaMs * kSampleRate / 1000;
    const size_t total = buffer.size();
    const size_t nCauda =
        (static_cast<int64_t>(total) > maxAmostras) ? static_cast<size_t>(maxAmostras) : total;
    const size_t inicio = total - nCauda;
    SecureVec<float> caudaPcm(buffer.begin() + static_cast<std::ptrdiff_t>(inicio), buffer.end());

    std::lock_guard<std::mutex> lock(pimpl_->mutexFuturos);
    // Limpa futuros já concluídos (evita crescimento indefinido do vetor).
    pimpl_->intermediariosEmProcesso.erase(
        std::remove_if(pimpl_->intermediariosEmProcesso.begin(),
                       pimpl_->intermediariosEmProcesso.end(),
                       [](const QFuture<void>& f) { return f.isFinished(); }),
        pimpl_->intermediariosEmProcesso.end());

    // Worker: re-decoda a cauda reusando o recognizer (sob o mutex_ do motor) e marshala o
    // texto parcial à thread do objeto. O SecureVec é movido ao IAudioFrame (ctor copia ao
    // SecureVec interno, que se auto-zera no fim de transcrever()); zeramos a cópia local
    // explicitamente também (cleanse) — dado biométrico de voz não persiste no heap.
    pimpl_->intermediariosEmProcesso.append(
        QtConcurrent::run([this, pcm = std::move(caudaPcm)]() mutable {
            // RAII: zera intermediarioEmVoo no fim do worker (retorno normal E exceção).
            struct EmVooGuard {
                std::atomic<bool>& f;
                explicit EmVooGuard(std::atomic<bool>& flag) : f(flag) {}
                ~EmVooGuard() { f.store(false, std::memory_order_release); }
            } guard{pimpl_->intermediarioEmVoo};

            IAudioFrame frame(std::vector<float>(pcm.begin(), pcm.end()));
            // LGPD: a cópia `pcm` já foi consumida para o frame (SecureVec interno, auto-
            // zerável). O SecureVec local zera no dtor (ZeroingAllocator); cleanse explícito
            // é redundante mas barato — não deixa janela aberta em caminho de exceção.
            OPENSSL_cleanse(pcm.data(), pcm.size() * sizeof(float));

            auto res = pimpl_->motor->transcrever(std::move(frame));
            if (!res.has_value() || res->texto.isEmpty())
                return; // nada a exibir (parcial vazio): mantém o último parcial na UI

            const QString texto = res->texto;
            // ID-161: emit na thread do objeto (sinais Qt cross-thread + QPointer guard
            // implícito por `this` ser drenado antes da destruição). NÃO persiste (só o
            // final grava) e NÃO toca QSqlDatabase — só emite o sinal.
            // ID-325: sanitiza o parcial na thread do objeto ANTES do emit (mesma instância e
            // mesma transformação do caminho FINAL — SÓ pontuação/capitalização, sem expansão
            // de siglas) — assim a linha provisória ao vivo não "salta" de texto cru para
            // sanitizado quando a frase finaliza (consistência visual). processarPontuacao() é
            // read-only/idempotente; aplicar na thread do objeto evita qualquer dúvida de
            // concorrência com o caminho final (ambos rodam na thread da Foundation,
            // serializados pelo event loop).
            QMetaObject::invokeMethod(
                this,
                [this, texto]() {
                    const QString exibir = pimpl_->sanitizador
                                               ? pimpl_->sanitizador->processarPontuacao(texto)
                                               : texto;
                    emit transcricaoIntermediaria(exibir);
                },
                Qt::QueuedConnection);
        }));

    // Worker enfileirado com sucesso: ele agora é dono de resetar intermediarioEmVoo (via
    // EmVooGuard interno). Desarma o guard local para não resetar o flag aqui (senão o
    // próximo bloco veria emVoo=false e dispararia um concorrente).
    agendarGuard.disarmed = true;
}

// ── Controle de Sessão ────────────────────────────────────────────────────────

bool Foundation::iniciarSessao() {
    // W-M2 BLOCO 3: reload lazy do modelo STT. O caminho sidecar (pararSessao da
    // sessão anterior) pode ter chamado motor->descarregarModelo() para liberar VRAM
    // ANTES do spawn do subprocesso Python — recarrega aqui, sob demanda, em vez de ao
    // fim da análise: mantém a VRAM livre pelo tempo que o médico levar para começar a
    // próxima gravação, custando só o "Iniciar" seguinte (alguns segundos a mais,
    // aceito — design §4, alvo 4 GB). No-op se o modelo já está carregado (caminho
    // legado/sem análise sidecar) ou se nunca houve um caminho resolvido.
    if (pimpl_->motor && !pimpl_->motor->modeloCarregado() &&
        !pimpl_->caminhoModeloCarregado_.isEmpty()) {
        if (!pimpl_->motor->carregarModelo(pimpl_->caminhoModeloCarregado_)) {
            qWarning() << "Foundation::iniciarSessao: falha ao recarregar modelo STT em"
                       << pimpl_->caminhoModeloCarregado_;
        }
    }

    // ID-05: gera seed criptográfico de 256 bits para esta sessão
    if (pimpl_->cripto) {
        unsigned char rawKey[32];
        // ID-236: entropia falha → seed previsível cifraria a sessão. Fail-secure.
        if (RAND_bytes(rawKey, 32) != 1) {
            OPENSSL_cleanse(rawKey, 32);
            qCritical() << "Foundation: RAND_bytes falhou ao gerar seed de sessao — abortando";
            return false;
        }
        // ID-231: a seed de sessão (base64, ASCII) é material de chave. Materializada
        // num QByteArray, convertida para SecureString na borda e passada por move a
        // setChaveMestre (o SecureString auto-zera). Zeramos o QByteArray base64 e o
        // rawKey manualmente (não são auto-zeráveis).
        QByteArray seedB64 = QByteArray(reinterpret_cast<const char*>(rawKey), 32).toBase64();
        pimpl_->cripto->setChaveMestre(
            SecureString(seedB64.constData(), static_cast<size_t>(seedB64.size())));
        OPENSSL_cleanse(rawKey, 32);
        // ID-182: zerar a base64 da seed (QByteArray não auto-zerável) após repassar.
        if (!seedB64.isEmpty())
            OPENSSL_cleanse(seedB64.data(), static_cast<size_t>(seedB64.size()));
    }

    // ID-42: reaplica o initial prompt — capta troca de especialidade no painel de
    // configurações entre o inicializar() e o início desta sessão, sem reinstanciar
    // a Foundation. Barato (lookup em QMap); a especialidade default "geral" mantém
    // o prompt genérico já setado em inicializar().
    aplicarPromptEspecialidade(pimpl_->motor.get(), pimpl_->gerenciadorPrompts.get());

    // BUG 3: aplica o microfone escolhido no Wizard/Painel (SK::kAudioDispositivoPadrao).
    // Sem isso, iniciar() abria sempre o defaultAudioInput(), ignorando a seleção
    // persistida. Vazio => CapturadorAudio cai no dispositivo default (fail-safe).
    const QString dispositivo = QSettings().value(SK::kAudioDispositivoPadrao).toString();
    if (pimpl_->capturador->iniciar(dispositivo)) {
        pimpl_->ativa = true;
        // R2-T3a: âncora temporal da diarização em lote — wall-clock do início da
        // gravação. Os turnos de diarização são relativos a 0=este instante; os ts_ms
        // dos segmentos (QDateTime::currentMSecsSinceEpoch) são absolutos. A diferença
        // converte um no outro no casamento por sobreposição. pcmSessao começa do zero
        // (limpar zera o bloco residual da sessão anterior — LGPD).
        pimpl_->inicioSessaoMs_ = QDateTime::currentMSecsSinceEpoch();
        pimpl_->pcmSessao.limpar();
        pimpl_->pcmSessao.redimensionar(0);
        // Estado do chunking começa limpo (a referência relativa de fala não sobrevive
        // de uma sessão para outra): fim-de-fala parte de zero a cada gravação.
        pimpl_->houveFalaNoBuffer = false;
        pimpl_->silencioFinalMs = 0;
        pimpl_->nivelFalaEma = 0.0;
        // ID-347: estado do decode intermediário também parte limpo a cada sessão.
        pimpl_->intermediarioEmVoo.store(false, std::memory_order_release);
        pimpl_->ultimoIntermediarioMs = 0;
        emit statusAlterado("Gravando...");
        return true;
    }
    return false;
}

// ── W-M2 BLOCO 3: handlers da análise pós-sessão (sidecar Python) ────────────────

void Foundation::onAnaliseConcluida(const ResultadoSidecar& resultado) {
    const int sessaoId = pimpl_->sessaoIdEmAnalise_;
    const int64_t inicioSessaoMs = pimpl_->inicioSessaoMsEmAnalise_;

    // Converte o resultado do sidecar (tempos RELATIVOS ao início do WAV) para
    // SegmentoTranscricao (ts_ms/duracao_ms ABSOLUTOS, mesma convenção do resto do
    // pipeline — cf. atribuirFalantesPorSobreposicao). ts_ms marca o FIM do segmento
    // (mesma convenção do caminho ao vivo/legado).
    QVector<SegmentoTranscricao> finais;
    finais.reserve(resultado.segmentos.size());
    for (const SegmentoFinal& s : resultado.segmentos) {
        SegmentoTranscricao seg;
        seg.ts_ms = s.fim_ms + inicioSessaoMs;
        seg.falante_id = s.falante;
        seg.texto = s.texto;
        seg.duracao_ms = s.fim_ms - s.inicio_ms;
        seg.overlap = s.overlap;
        finais.append(seg);
    }

    if (pimpl_->repositorioSegmentos_ && sessaoId > 0) {
        auto r = pimpl_->repositorioSegmentos_->substituirSegmentosSessao(sessaoId, finais);
        if (!r)
            qWarning() << "Foundation::onAnaliseConcluida: substituirSegmentosSessao falhou"
                       << "(sessao" << sessaoId << ", erro" << static_cast<int>(r.error()) << ")";
    } else {
        qWarning() << "Foundation::onAnaliseConcluida: sem repo/sessao válida — segmentos finais"
                      " NÃO persistidos (apenas refletidos na UI desta execução)";
    }

    // Reflete na UI: reusa sessaoCarregada (mesmo caminho do re-render do fallback
    // legado). Carrega os aliases atuais para não apagar nomes já definidos pelo médico.
    QMap<QString, QString> aliases;
    if (pimpl_->aliasCache_ && sessaoId > 0)
        aliases = pimpl_->aliasCache_->buscarMapa(sessaoId);

    // W-M3 T5: sugestão de alias "MEDICO" → nome do médico configurado. O sidecar já
    // comparou cada cluster contra o embeddingMedico (enviado em pararSessao acima) e
    // devolve rotulo_sugerido == "MEDICO" para o rótulo bruto ("pessoa_N") correspondente
    // — aplicamos essa sugestão como ALIAS default, NUNCA como falante_id (a identidade
    // do cluster não muda, só o nome de EXIBIÇÃO), e SÓ quando o médico ainda não definiu
    // um alias próprio para esse falante nesta sessão (alias existente nunca é
    // sobrescrito — respeita a mesma regra do fallback legado acima).
    if (pimpl_->aliasCache_ && sessaoId > 0) {
        for (auto it = resultado.mapaFalantes.constBegin(); it != resultado.mapaFalantes.constEnd();
             ++it) {
            if (it.value().rotulo_sugerido != QStringLiteral("MEDICO"))
                continue;
            const QString& rotuloBruto = it.key();
            if (aliases.contains(rotuloBruto))
                continue; // alias já definido pelo médico — nunca sobrescrever
            const QString nomeMedico = nomeMedicoDecifrado();
            pimpl_->aliasCache_->escreverAlias(sessaoId, rotuloBruto, nomeMedico);
            aliases[rotuloBruto] = nomeMedico; // reflete já nesta emissão de sessaoCarregada
        }
    }

    emit sessaoCarregada(finais, aliases);
    emit statusAlterado("Pronto");

    finalizarAnalisePosSessao();
}

void Foundation::onAnaliseFalhou(ErroSidecar erro) {
    // Segmentos ao vivo permanecem INTACTOS — nenhum substituirSegmentosSessao/UPDATE
    // é chamado neste caminho. A UI mantém a transcrição ao vivo (sem falantes
    // atribuídos); só o motivo (tipado, sem PII) é sinalizado.
    qWarning() << "Foundation::onAnaliseFalhou: análise pós-sessão falhou —"
               << nomeErroSidecar(erro);
    emit analisePosSessaoFalhou(nomeErroSidecar(erro));
    emit statusAlterado("Pronto");

    finalizarAnalisePosSessao();
}

void Foundation::finalizarAnalisePosSessao() {
    apagarWavComZeroing(pimpl_->wavPathSalvo_); // idempotente — NOOP se já não existe
    pimpl_->wavPathSalvo_.clear();
    emit diarizacaoEmProgresso(false);
}

void Foundation::pararSessao() {
    // (1) Para a captura e desarma o pipeline ao vivo. ativa=false impede que blocos
    // residuais (já enfileirados antes do parar) acumulem mais PCM/despachem novos
    // workers — processarAudio retorna cedo.
    pimpl_->capturador->parar();
    pimpl_->ativa = false;

    // (1b) FLUSH da última frase: o bufferAcumulado pode conter fala que NÃO fechou por
    // fim-de-fala (o usuário parou no meio de uma frase, sem os 300 ms de silêncio que
    // disparariam o despacho). Sem este flush a última frase NUNCA viraria texto
    // (bufferAcumulado.limpar() a descartava). Despacha o residual ao STT ANTES da
    // drenagem (2) para que o worker do flush seja aguardado por waitForFinished e o
    // segmento residual fique persistido (via invokeMethod FIFO na thread do objeto)
    // ANTES da diarização em lote carregar os segmentos (etapa 4). A captura já parou:
    // este é o último acesso ao bufferAcumulado nesta sessão (sem race). Só flusha se
    // houve fala — silêncio puro não tem o que transcrever.
    if (pimpl_->houveFalaNoBuffer && !pimpl_->bufferAcumulado.vector().empty()) {
        despacharAoMotor(std::move(pimpl_->bufferAcumulado.vector()));
    }
    pimpl_->houveFalaNoBuffer = false;
    pimpl_->silencioFinalMs = 0;
    pimpl_->nivelFalaEma = 0.0; // referência relativa de fala não sobrevive à sessão

    // (2) DRENA os workers de transcrição em voo ANTES de tocar o pcmSessao/sessaoId.
    // Invariante de threading (R2-T3a): a diarização em lote lê o pcmSessao acumulado e
    // os segmentos persistidos; isso só é seguro quando NENHUM worker de transcrição
    // ainda escreve no pcmSessao (via processarAudio já não escreve — slot na main; mas
    // um processarBufferCompleto em voo ainda persiste segmentos). waitForFinished
    // garante que todos terminaram (sem race no pcmSessao nem persistência tardia).
    {
        std::lock_guard<std::mutex> lock(pimpl_->mutexFuturos);
        for (auto& fut : pimpl_->transcricoesEmProcesso)
            fut.waitForFinished();
        pimpl_->transcricoesEmProcesso.clear();
        // ID-347: drena os workers de decode intermediário em voo ANTES da diarização em
        // lote — eles tocam o motor/this e postam o emit do parcial. waitForFinished garante
        // que nenhum re-decode intermediário ainda esteja usando o motor quando o snapshot
        // da sessão for congelado. (O guard RAII de cada worker já zerou intermediarioEmVoo.)
        for (auto& fut : pimpl_->intermediariosEmProcesso)
            fut.waitForFinished();
        pimpl_->intermediariosEmProcesso.clear();
    }
    // ID-347: estado do intermediário resetado após drenar (próxima sessão parte limpa).
    pimpl_->intermediarioEmVoo.store(false, std::memory_order_release);
    pimpl_->ultimoIntermediarioMs = 0;

    // (2b) FIX da "última frase some ao parar": drena os emit/save que os workers
    // (incl. o flush da última frase em (1b)) postaram via invokeMethod
    // (Qt::QueuedConnection) DURANTE o waitForFinished acima — o event loop desta
    // thread estava BLOQUEADO e não os processou. Roda-os AGORA, com sessaoAtualId_
    // AINDA > 0, senão o guard 'sessaoAtualId_ > 0' do save (processarBufferCompleto)
    // bloqueia o segmento da última frase → ela é emitida ao vivo mas NUNCA persiste →
    // a diarização em lote (4) carrega os segmentos do banco SEM ela → o re-render
    // (onSessaoCarregada) reconstrói o editor sem a última frase → ela some.
    // OBRIGATÓRIO preceder o reset 'sessaoAtualId_ = -1' do passo (3).
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);

    // (3) SNAPSHOT do estado da sessão encerrada (congelado — sem mais escritas).
    const int sessaoId = pimpl_->sessaoAtualId_;
    const int64_t inicioSessaoMs = pimpl_->inicioSessaoMs_;
    // Move o PCM acumulado para fora do membro (zero-cópia; o membro fica vazio). O
    // SecureVec local é zerado pelo ZeroingAllocator quando o worker termina (LGPD).
    SecureVec<float> pcmSnapshot;
    {
        // SecureBuffer::vector() é std::vector<float, ZeroingAllocator> — assign por
        // iteradores para um SecureVec; em seguida limpar o membro (zera o bloco antigo).
        const auto& origem = pimpl_->pcmSessao.vector();
        pcmSnapshot.assign(origem.begin(), origem.end());
        pimpl_->pcmSessao.limpar();
        pimpl_->pcmSessao.redimensionar(0);
    }

    pimpl_->sessaoAtualId_ = -1; // ID-150: impede persistência após sessão encerrada

    // ID-05: apaga chave de áudio da sessão (pimpl_->cripto — INDEPENDENTE da DEK do
    // banco, que continua ativa para decifrar os segmentos na diarização em lote).
    if (pimpl_->cripto) {
        // ID-231: chave neutra (IKM vazio) — substitui o material de sessão pela derivação
        // de SecureString vazio, descartando o segredo anterior do adapter.
        pimpl_->cripto->setChaveMestre(SecureString{});
    }
    // O flush (1b) já moveu o residual; limpar() garante buffer vazio/zerado mesmo no
    // caminho sem flush (silêncio puro). houveFalaNoBuffer/silencioFinalMs já resetados.
    pimpl_->bufferAcumulado.limpar();
    pimpl_->houveFalaNoBuffer = false; // ID-322: reseta o estado do chunking VAD-driven
    pimpl_->silencioFinalMs = 0;
    pimpl_->nivelFalaEma = 0.0; // referência relativa de fala não sobrevive à sessão

    emit statusAlterado("Pronto");

    // (4) Análise final pós-stop. W-M2 (pivô híbrido): dois caminhos, mesmo gate de
    // "há o que processar" (PCM não-vazio, sessão persistida, repo configurado) —
    // senão não há o que diarizar/atualizar, degrada graciosamente (segmentos ficam
    // com falante pendente).
    //   - NOVO (produção-alvo): sidecar Python (whisperX+pyannote) via
    //     AnalisadorSidecar — re-transcreve com alinhamento + diariza com clustering
    //     pyannote, e SUBSTITUI os segmentos ao vivo pelo conjunto final
    //     (texto+falante+overlap).
    //   - FALLBACK: diarização em LOTE C++ (MotorDiarizacaoSherpa) — só reatribui o
    //     falante dos segmentos já transcritos ao vivo (o texto não muda). Ativo
    //     quando o sidecar não está disponível (não empacotado/instalado — R1
    //     deferido para W-M4).
    // Aguarda um worker anterior (de uma sessão prévia) para não sobrepor.
    if (pimpl_->diarizacaoLoteFuture_.isRunning())
        pimpl_->diarizacaoLoteFuture_.waitForFinished();

    if (pcmSnapshot.empty() || sessaoId <= 0 || !pimpl_->repositorioSegmentos_) {
        // Nada a processar: zera o snapshot (LGPD) e sinaliza "sem processamento".
        if (!pcmSnapshot.empty())
            OPENSSL_cleanse(pcmSnapshot.data(), pcmSnapshot.size() * sizeof(float));
        return;
    }

    if (pimpl_->analisador_ && pimpl_->analisador_->disponivel()) {
        // ── Caminho NOVO: sidecar Python (W-M2) ─────────────────────────────────
        emit diarizacaoEmProgresso(true);
        emit statusAlterado("Analisando falantes e texto final...");

        // Âncora consumida pelos handlers onAnaliseConcluida/onAnaliseFalhou quando o
        // sinal do sidecar chegar (assíncrono) — sessaoAtualId_/inicioSessaoMs_ já
        // foram resetados no passo (3) acima.
        pimpl_->sessaoIdEmAnalise_ = sessaoId;
        pimpl_->inicioSessaoMsEmAnalise_ = inicioSessaoMs;

        pimpl_->diarizacaoLoteFuture_ = QtConcurrent::run([this,
                                                           pcm = std::move(pcmSnapshot)]() mutable {
            // (a) Escreve o WAV temp — a conversão float→int16 é CPU-bound, por
            // isso roda FORA da main thread. Lê direto do SecureVec (nunca copia
            // para um vector comum — perderia a garantia de zeroing do chamador).
            auto wavR = escreverWavTemporario(pcm, audio::kSampleRate);
            // LGPD: zera o PCM local assim que a escrita terminou (sucesso ou
            // falha) — não segura o áudio biométrico além do necessário (o
            // SecureVec também zeraria no dtor; explícito, como em diarizarLote).
            if (!pcm.empty())
                OPENSSL_cleanse(pcm.data(), pcm.size() * sizeof(float));

            // (b) Volta para a thread do objeto: QProcess (dentro do
            // AnalisadorSidecar) e IMotorTranscricao só podem ser tocados na
            // thread que os possui (não thread-safe entre threads).
            QMetaObject::invokeMethod(
                this,
                [this, wavR]() {
                    if (!wavR) {
                        qWarning() << "Foundation::pararSessao: falha ao escrever WAV "
                                      "temporário para o sidecar (erro"
                                   << static_cast<int>(wavR.error()) << ")";
                        emit analisePosSessaoFalhou(nomeErroSidecar(wavR.error()));
                        emit statusAlterado("Pronto");
                        finalizarAnalisePosSessao();
                        return;
                    }
                    pimpl_->wavPathSalvo_ = *wavR;

                    // Libera VRAM ANTES do spawn do sidecar — whisperX+pyannote
                    // pode precisar da GPU inteira, e o modelo STT residente
                    // (ocioso enquanto não há captura ativa) não pode competir.
                    if (pimpl_->motor)
                        pimpl_->motor->descarregarModelo();

                    QSettings settings;
                    ParamsAnalise params;
                    params.wavPath = pimpl_->wavPathSalvo_;
                    params.minFalantes = 2; // 1 médico (fixo) + 1 paciente (fixo)
                    params.maxFalantes =
                        settings.value(SK::kDiarizacaoNFalantes, SK::kDiarizacaoNFalantesDefault)
                            .toInt();
                    params.device = "auto";
                    // W-M3 T5: perfil de voz do médico (se calibrado via DoctorLock e a
                    // retenção LGPD — SK::kEmbeddingRetencaoDias — não venceu). O
                    // sidecar usa o embedding para SUGERIR o rótulo "MEDICO" no cluster
                    // correspondente (contrato.py §diarize, InfoFalante.rotulo_sugerido
                    // — consumido em onAnaliseConcluida). Perfil ausente ou expirado:
                    // campos ficam no default vazio/0 — o sidecar não recebe embedding e
                    // não sugere rótulo (degrada graciosamente, comportamento pré-W-M3).
                    if (auto perfil = pimpl_->perfilRepo_.carregar();
                        perfil.has_value() && !pimpl_->perfilRepo_.expirado()) {
                        params.embeddingMedico.assign(perfil->embedding.begin(),
                                                      perfil->embedding.end());
                        params.embeddingDim = perfil->dim;
                        // LGPD: zera a cópia decifrada (QVector não é auto-zerável como
                        // SecureVec) assim que copiada para params — não segura o
                        // biométrico em RAM além do necessário.
                        if (!perfil->embedding.isEmpty())
                            OPENSSL_cleanse(perfil->embedding.data(),
                                            static_cast<size_t>(perfil->embedding.size()) *
                                                sizeof(float));
                    }
                    params.whisperDir = settings.value(SK::kSidecarWhisperDir).toString();
                    params.alignDir = settings.value(SK::kSidecarAlignDir).toString();
                    params.pyannoteDir = settings.value(SK::kSidecarPyannoteDir).toString();

                    pimpl_->analisador_->analisar(params);
                },
                Qt::QueuedConnection);
        });
        return;
    }

    // ── Caminho LEGADO (fallback): diarização em LOTE C++ ─────────────────────────
    if (!pimpl_->diarizadorLote_)
        return; // nem sidecar nem diarizador em lote disponíveis — degrada graciosamente

    emit diarizacaoEmProgresso(true);
    emit statusAlterado("Processando falantes...");

    // Move o snapshot ao worker (lifetime garantido na tarefa; SecureVec auto-zerável).
    pimpl_->diarizacaoLoteFuture_ =
        QtConcurrent::run([this, pcm = std::move(pcmSnapshot), sessaoId, inicioSessaoMs]() mutable {
            diarizarLote(std::move(pcm), sessaoId, inicioSessaoMs);
        });
}

bool Foundation::estaAtiva() const {
    return pimpl_->ativa;
}

// ── Acessores ────────────────────────────────────────────────────────────────

IMotorTranscricao* Foundation::motor() const {
    return pimpl_->motor.get();
}

IMotorDiarizacao* Foundation::diarizacao() const {
    return pimpl_->diarizacao.get();
}

// ── ID-293c: gestão nominal de falantes (delega ao motor pyannote) ───────────────
//
// fundirFalantes/removerFalante vivem na IFoundation (a UI consome a porta) mas a
// LÓGICA mora no MotorDiarizacaoPyannoteCpp (único motor vivo, que mantém a lista de
// embeddings e a invariante clínica). A Foundation alcança o concreto via dynamic_cast:
// hoje sempre resolve (ID-302 removeu o motor legado), mas o cast é mantido como guarda
// defensiva — isso evita inflar a porta plain IMotorDiarizacao (ISP ≤5 métodos) com
// métodos de gestão nominal que só o orquestrador implementa.

void Foundation::fundirFalantes(const QString& origem, const QString& destino) {
    if (auto* py = dynamic_cast<MotorDiarizacaoPyannoteCpp*>(pimpl_->diarizacao.get())) {
        py->fundirFalantes(origem, destino);
    } else {
        qWarning() << "Foundation::fundirFalantes: motor de diarizacao nao suporta gestao "
                      "nominal (modo legado) — no-op";
    }
}

void Foundation::removerFalante(const QString& id) {
    if (auto* py = dynamic_cast<MotorDiarizacaoPyannoteCpp*>(pimpl_->diarizacao.get())) {
        py->removerFalante(id);
    } else {
        qWarning() << "Foundation::removerFalante: motor de diarizacao nao suporta gestao "
                      "nominal (modo legado) — no-op";
    }
}

IAudioCaptura* Foundation::capturador() const {
    return pimpl_->capturador.get();
}

IAnalisadorPosSessao* Foundation::analisadorPosSessao() const {
    return pimpl_->analisador_;
}

IGerenciadorModelos* Foundation::gerenciadorModelos() const {
    return pimpl_->gerenciadorModelos.get();
}

void Foundation::setEngineFactory(IEngineFactory* factory) {
    pimpl_->engineFactory_ = factory;
}

IProcessadorComandos* Foundation::comandos() const {
    // Upcast do membro concreto para a porta só-sinais (ID-183). O uso interno de
    // processar() na Foundation continua via o membro concreto pimpl_->comandos.
    return pimpl_->comandos.get();
}

QString Foundation::infoHardware() const {
    return pimpl_->detector.getNomeBackend();
}

// ── ID-306: ajuste GPU pré-gravação ──────────────────────────────────────────────

int Foundation::modeloSelecionadoMb() const {
    QSettings settings;
    const QString nome = settings.value(SK::kAiModeloPadrao, "base").toString();
    const QString engine = settings.value(SK::kAiEngine, SeletorEngine::kEngineWhisper).toString();

    // Fonte de verdade preferida: tamanho REAL do arquivo em disco — é exatamente o
    // que vai para a VRAM. Mais fiel do que o sizeMB do catálogo (estimativa).
    if (pimpl_->gerenciadorModelos) {
        const QString path = resolverCaminhoModelo(engine, nome, pimpl_->gerenciadorModelos.get());
        if (!path.isEmpty()) {
            const QFileInfo fi(path);
            // Para whisper.cpp o path ja e o arquivo ggml-*.bin.
            // Para whisper-sherpa (diretorio ONNX) retorna o tamanho do diretorio como
            // aproximacao; o recomendador usa o sizeMB do catalogo quando disponivel.
            if (fi.isDir()) {
                const QFileInfo modelBin(path + QStringLiteral("/model.bin"));
                if (modelBin.exists() && modelBin.size() > 0)
                    return static_cast<int>(modelBin.size() / (1024 * 1024));
            } else if (fi.exists() && fi.size() > 0) {
                return static_cast<int>(fi.size() / (1024 * 1024));
            }
        }
    }

    // Fallback: sizeMB do catálogo (modelo ainda não baixado). Varre todos os
    // engines procurando um modelo com este id.
    const QJsonDocument cat = GerenciadorModelos::carregarCatalogo();
    if (!cat.isNull()) {
        const QJsonArray engines = cat.object().value(QStringLiteral("engines")).toArray();
        for (const QJsonValue& ev : engines) {
            const QJsonArray modelos = ev.toObject().value(QStringLiteral("models")).toArray();
            for (const QJsonValue& mv : modelos) {
                const QJsonObject mod = mv.toObject();
                if (mod.value(QStringLiteral("id")).toString() == nome)
                    return static_cast<int>(mod.value(QStringLiteral("sizeMB")).toInteger());
            }
        }
    }
    return 0; // indeterminável → o gate trata 0 como "não dá para garantir GPU"
}

int Foundation::vramTotalMb() const {
    // ID-318: capacidade física da placa (heap device-local total). O DetectorGPU já
    // a mede (ID-312, getVramTotalMb). É o valor contra o qual o gate decide se o
    // modelo cabe na GPU — não a livre (a livre já está baixa porque o próprio modelo
    // residente a consome → reprovaria modelos que cabem; bug de dupla-contagem).
    return static_cast<int>(pimpl_->detector.getVramTotalMb());
}

int Foundation::vramDisponivelMb() const {
    return static_cast<int>(pimpl_->detector.getVramDisponivel());
}

void Foundation::forcarCpuNaProximaCarga(bool ativo) {
    // ID-361: chamada polimórfica via porta IMotorTranscricao::definirPreferenciaDispositivo.
    // Antes usava dynamic_cast<MotorWhisper*> que falhava silenciosamente com
    // MotorSherpaWhisper (engine de producao), tornando o botao "Usar CPU" inerte.
    // Todos os engines (MotorSherpaWhisper, MotorWhisper) implementam o metodo;
    // engines que nao distinguem dispositivo herdam o no-op padrao da interface.
    if (pimpl_->motor)
        pimpl_->motor->definirPreferenciaDispositivo(ativo);
}

// ── Setters de ports opcionais (ID-29) ───────────────────────────────────────

void Foundation::setRepositorioSegmentos(IRepositorioSegmentos* repo) {
    pimpl_->repositorioSegmentos_ = repo;
}

void Foundation::setAliasCache(IAliasMapCache* cache) {
    pimpl_->aliasCache_ = cache;
}

void Foundation::setDiarizadorLote(IDiarizadorLote* diarizador) {
    // R2-T3a: injeção da porta de diarização em lote (raw não-owning). nullptr não
    // limpa o owned — apenas não injeta; chamar com um concreto ANTES de inicializar()
    // suprime a criação do MotorDiarizacaoSherpa de produção.
    if (diarizador)
        pimpl_->diarizadorLote_ = diarizador;
}

void Foundation::setAnalisadorPosSessao(IAnalisadorPosSessao* analisador) {
    // W-M2 BLOCO 3: injeção da porta de análise pós-sessão (raw não-owning). Mesmo
    // contrato de setDiarizadorLote — nullptr não limpa o owned, apenas não injeta.
    if (analisador)
        pimpl_->analisador_ = analisador;
}

void Foundation::definirSessaoAtual(int sessaoId) {
    pimpl_->sessaoAtualId_ = sessaoId;
}

// ── carregarSessao (ID-29) ────────────────────────────────────────────────────

void Foundation::carregarSessao(int sessaoId) {
    pimpl_->sessaoAtualId_ = sessaoId; // ID-150: persistência de novos segmentos nesta sessão

    QVector<SegmentoTranscricao> segs;
    QMap<QString, QString> aliases;

    // Notifica IRepositorioSessao (para ativar DEK, se disponível)
    // ID-118: carregarSessao é [[nodiscard]] — consumir o resultado e logar a causa
    // tipada se a ativação da DEK falhar (segmentos virão ilegíveis nesse caso).
    if (pimpl_->repositorio) {
        if (auto r = pimpl_->repositorio->carregarSessao(sessaoId); !r)
            qWarning() << "Foundation::carregarSessao: falha ao ativar sessao" << sessaoId
                       << "(erro" << static_cast<int>(r.error()) << ")";
    }

    // Carrega segmentos via port segregado
    // ID-118: leitura falhou → segs fica vazio (degradação graciosa: UI mostra sessão
    // sem segmentos e loga), em vez de derrubar o carregamento.
    if (pimpl_->repositorioSegmentos_) {
        if (auto r = pimpl_->repositorioSegmentos_->carregarSegmentos(sessaoId))
            segs = std::move(*r);
        else
            qWarning() << "Foundation::carregarSessao: falha ao carregar segmentos da sessao"
                       << sessaoId << "(erro" << static_cast<int>(r.error()) << ")";
    } else {
        qWarning() << "Foundation::carregarSessao: repositorioSegmentos_ não configurado";
    }

    // Carrega aliases (sem logging do conteúdo — LGPD)
    if (pimpl_->aliasCache_)
        aliases = pimpl_->aliasCache_->buscarMapa(sessaoId);

    emit sessaoCarregada(segs, aliases);
}

// ── Slot Público: registrarMedico (ID-18+19) ──────────────────────────────────

void Foundation::registrarMedico(float threshold, const std::vector<float>& embedding) {
    /**
     * ID-18+19: Registrar embedding do médico após calibração no DoctorLock.
     *
     * Chamado por: DoctorLock::calibracaoConcluida → janela_principal
     * → Foundation::registrarMedico
     *
     * Efeito: diarizacao_->registrarMedico(embedding) armazena o embedding
     * médico internamente, permitindo identificação posterior em processarAudio().
     */
    if (pimpl_->diarizacao) {
        qDebug() << "Foundation::registrarMedico: Registrando embedding médico"
                 << "com threshold" << threshold << "e embedding dim" << embedding.size();
        pimpl_->diarizacao->registrarMedico(embedding);
    } else {
        qWarning() << "Foundation::registrarMedico: diarizacao não inicializada";
    }
}
