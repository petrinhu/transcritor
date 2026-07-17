#include "backend/analisador_sidecar.hpp"

#include "backend/parser_saida_sidecar.hpp"
#include "utils/settings_keys.hpp"

#include <QDebug>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#include <openssl/crypto.h> // OPENSSL_cleanse do JSON de params (embedding_medico é biometria, LGPD art. 11)

#include <algorithm>
#include <limits>

namespace {

// Piso do timeout de guarda (ms) — protege áudios curtos/vazios de um timeout
// ridiculamente baixo (duração estimada ~0).
constexpr int kTimeoutPisoMs = 120000;

// Fator multiplicativo GENEROSO sobre a duração estimada do áudio: o RTF (real-time
// factor) do sidecar na GPU ainda não foi medido (pendente do W-M1 pesado) — é
// preferível esperar demais a matar uma análise legítima de sessão longa. Apertar
// este fator quando o RTF real for medido (documentar a medição junto da mudança).
constexpr qint64 kFatorTimeoutSidecar = 20;

// Estima a duração do áudio (ms) a partir do TAMANHO do arquivo, sem decodificar —
// suficiente para dimensionar um timeout, não para uso clínico. Assume o formato do
// WAV produzido pelo pipeline (PCM s16 mono 16kHz, cabeçalho RIFF de 44 bytes).
// Arquivo ausente/menor que o cabeçalho -> 0 (cai no piso kTimeoutPisoMs).
qint64 estimarDuracaoAudioMs(const QString& wavPath) {
    constexpr qint64 kCabecalhoWavBytes = 44;
    constexpr qint64 kBytesPorAmostra = 2;      // s16
    constexpr qint64 kTaxaAmostragemHz = 16000; // mono 16kHz — contrato do WAV do pipeline
    const qint64 tamanhoBytes = QFileInfo(wavPath).size(); // 0 se inexistente/inacessível
    if (tamanhoBytes <= kCabecalhoWavBytes)
        return 0;
    const qint64 amostras = (tamanhoBytes - kCabecalhoWavBytes) / kBytesPorAmostra;
    return (amostras * 1000) / kTaxaAmostragemHz;
}

} // namespace

AnalisadorSidecar::AnalisadorSidecar(QObject* parent) : IAnalisadorPosSessao(parent) {
    timerGuarda_ = new QTimer(this);
    timerGuarda_->setSingleShot(true);
    connect(timerGuarda_, &QTimer::timeout, this, &AnalisadorSidecar::aoTimeoutExpirado);
}

AnalisadorSidecar::~AnalisadorSidecar() {
    // Não deixar processo órfão rodando (zumbi) se a análise ainda estiver em
    // curso quando o adapter for destruído (ex.: Foundation encerrando cedo).
    if (processo_ && processo_->state() != QProcess::NotRunning) {
        processo_->kill();
        processo_->waitForFinished(1000);
    }
}

void AnalisadorSidecar::setTimeoutParaTeste(int ms) {
    timeoutMsForcadoTeste_ = (ms > 0) ? ms : 0;
}

int AnalisadorSidecar::calcularTimeoutMs(const QString& wavPath) const {
    if (timeoutMsForcadoTeste_ > 0)
        return timeoutMsForcadoTeste_;
    const qint64 duracaoMs = estimarDuracaoAudioMs(wavPath);
    const qint64 timeout = std::max<qint64>(kTimeoutPisoMs, duracaoMs * kFatorTimeoutSidecar);
    // Clamp defensivo — irreal em áudio médico (precisaria de ~3 anos de gravação
    // contínua pra estourar int32), mas evita overflow silencioso na conversão.
    return static_cast<int>(std::min<qint64>(timeout, std::numeric_limits<int>::max()));
}

QStringList AnalisadorSidecar::comandoResolvido() const {
    QString cmd = qEnvironmentVariable("TRANSCRITOR_SIDECAR_CMD");
    if (cmd.isEmpty()) {
        QSettings settings;
        cmd = settings.value(SK::kSidecarComando).toString();
    }
    if (cmd.isEmpty())
        return {};
    return QProcess::splitCommand(cmd);
}

bool AnalisadorSidecar::disponivel() const {
    const QStringList partes = comandoResolvido();
    if (partes.isEmpty())
        return false;
    const QString& programa = partes.first();
    // Caminho absoluto/relativo (contém '/') -> existência+permissão direto;
    // nome nu (ex.: "python3") -> resolve via PATH, mesmo critério do QProcess.
    if (programa.contains('/'))
        return QFileInfo(programa).isExecutable();
    return !QStandardPaths::findExecutable(programa).isEmpty();
}

void AnalisadorSidecar::analisar(const ParamsAnalise& params) {
    if (emAnalise_) {
        qWarning() << "AnalisadorSidecar::analisar: análise já em andamento — chamada ignorada";
        return;
    }

    const QStringList partes = comandoResolvido();
    if (partes.isEmpty() || !disponivel()) {
        emit analiseFalhou(ErroSidecar::SidecarAusente);
        return;
    }

    // Monta o JSON de params (contrato v1, modo "diarize" — sidecar/transcritor_
    // sidecar/contrato.py::validar). "modelos" é OBRIGATÓRIO nesse modo
    // (MODELOS_OBRIGATORIOS_POR_MODO["diarize"] = whisper_dir/align_dir/pyannote_dir);
    // serializado mesmo com paths vazios — quem os popula é o composition root
    // (Foundation, BLOCO 3), não este adapter. "idioma" fixo "pt": mesmo default de
    // produto do MotorWhisper::resolverIdioma (transcrição médica PT-BR). Já embutido
    // no contrato do lado Python (idioma="pt" default) — explicitamos aqui por clareza.
    // embedding_medico[_dim] só entram quando há perfil de médico cadastrado
    // (embeddingDim>0 E tamanho bate — mesma checagem que o contrato.py faz do
    // lado Python; evita mandar um payload já inconsistente).
    QJsonObject json;
    json["versao_contrato"] = 1;
    json["modo"] = "diarize";
    json["wav"] = params.wavPath;
    json["min_speakers"] = params.minFalantes;
    json["max_speakers"] = params.maxFalantes;
    json["device"] = params.device;
    json["idioma"] = "pt";
    QJsonObject modelos;
    modelos["whisper_dir"] = params.whisperDir;
    modelos["align_dir"] = params.alignDir;
    modelos["pyannote_dir"] = params.pyannoteDir;
    json["modelos"] = modelos;
    if (params.embeddingDim > 0 &&
        static_cast<int>(params.embeddingMedico.size()) == params.embeddingDim) {
        QJsonArray emb;
        for (const float v : params.embeddingMedico)
            emb.append(static_cast<double>(v));
        json["embedding_medico"] = emb;
        json["embedding_medico_dim"] = params.embeddingDim;
    }
    const QByteArray paramsJson = QJsonDocument(json).toJson(QJsonDocument::Compact);

    dispararProcesso(partes, paramsJson, params.wavPath, ModoOperacao::Diarize);
}

void AnalisadorSidecar::extrairPerfilVoz(const ParamsEnroll& params) {
    if (emAnalise_) {
        qWarning()
            << "AnalisadorSidecar::extrairPerfilVoz: análise já em andamento — chamada ignorada";
        return;
    }

    const QStringList partes = comandoResolvido();
    if (partes.isEmpty() || !disponivel()) {
        emit perfilVozFalhou(ErroSidecar::SidecarAusente);
        return;
    }

    // Monta o JSON de params (contrato v1, modo "enroll" — sidecar/transcritor_
    // sidecar/contrato.py::validar). "modelos" só exige pyannote_dir nesse modo
    // (MODELOS_OBRIGATORIOS_POR_MODO["enroll"] = (pyannote_dir,)) — sem whisper_dir/
    // align_dir, o enroll não roda ASR nem alinhamento.
    QJsonObject json;
    json["versao_contrato"] = 1;
    json["modo"] = "enroll";
    json["wav"] = params.wavPath;
    json["device"] = params.device;
    QJsonObject modelos;
    modelos["pyannote_dir"] = params.pyannoteDir;
    json["modelos"] = modelos;
    const QByteArray paramsJson = QJsonDocument(json).toJson(QJsonDocument::Compact);

    dispararProcesso(partes, paramsJson, params.wavPath, ModoOperacao::Enroll);
}

void AnalisadorSidecar::dispararProcesso(const QStringList& partes, const QByteArray& paramsJson,
                                         const QString& wavPath, ModoOperacao modo) {
    modoAtual_ = modo;
    paramsJsonPendente_ = paramsJson;

    emAnalise_ = true;
    resultadoJaEmitido_ = false;
    stderrBuffer_.clear();

    processo_ = std::make_unique<QProcess>();
    connect(processo_.get(), &QProcess::started, this, &AnalisadorSidecar::aoProcessoIniciado);
    connect(processo_.get(), qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            &AnalisadorSidecar::aoProcessoFinalizado);
    connect(processo_.get(), &QProcess::errorOccurred, this, &AnalisadorSidecar::aoErroProcesso);
    connect(processo_.get(), &QProcess::readyReadStandardError, this,
            &AnalisadorSidecar::aoStderrDisponivel);

    const QString programa = partes.first();
    const QStringList args = partes.mid(1);
    processo_->start(programa, args);

    // Enroll usa piso fixo (áudio de calibração ~10s não precisa da fórmula
    // duração×fator do diarize — ver kFatorTimeoutSidecar/calcularTimeoutMs); o
    // override de teste (setTimeoutParaTeste) continua valendo pros dois modos.
    const int timeoutMs =
        (modo == ModoOperacao::Enroll)
            ? ((timeoutMsForcadoTeste_ > 0) ? timeoutMsForcadoTeste_ : kTimeoutPisoMs)
            : calcularTimeoutMs(wavPath);
    timerGuarda_->start(timeoutMs);
}

void AnalisadorSidecar::aoProcessoIniciado() {
    // Escreve os params SÓ após `started` confirmado — write() antes disso não é
    // garantido (QProcess ainda em transição Starting -> Running).
    if (!processo_)
        return;
    processo_->write(paramsJsonPendente_);
    processo_->closeWriteChannel();
    // paramsJsonPendente_ pode carregar embedding_medico (biometria de voz, modo
    // diarize) — zera o buffer em memória assim que o payload já foi entregue ao
    // processo filho (mesmo padrão de OPENSSL_cleanse dos embeddings em
    // motor_diarizacao_pyannote.cpp; LGPD art. 11).
    if (!paramsJsonPendente_.isEmpty())
        OPENSSL_cleanse(paramsJsonPendente_.data(),
                        static_cast<size_t>(paramsJsonPendente_.size()));
    paramsJsonPendente_.clear();
}

void AnalisadorSidecar::aoStderrDisponivel() {
    if (!processo_)
        return;
    stderrBuffer_ += processo_->readAllStandardError();
    int idx;
    while ((idx = stderrBuffer_.indexOf('\n')) != -1) {
        const QByteArray linha = stderrBuffer_.left(idx).trimmed();
        stderrBuffer_.remove(0, idx + 1);
        if (!linha.startsWith("PROGRESSO "))
            continue; // resto da linha é DESCARTADO (PII/traceback) — nunca ao Logger
        const QList<QByteArray> campos = linha.split(' ');
        if (campos.size() < 3)
            continue;
        bool ok = false;
        const int pct = campos.at(2).toInt(&ok);
        if (ok)
            emit progressoAnalise(QString::fromUtf8(campos.at(1)), pct);
    }
}

void AnalisadorSidecar::aoErroProcesso(QProcess::ProcessError erro) {
    if (resultadoJaEmitido_)
        return;
    // Demais QProcess::ProcessError (Crashed/Timedout/WriteError/ReadError/
    // UnknownError) são tratados em aoProcessoFinalizado — o Qt também emite
    // finished() com CrashExit nesses casos; tratar aqui duplicaria a emissão.
    if (erro == QProcess::FailedToStart)
        finalizarComErro(ErroSidecar::SidecarAusente);
}

void AnalisadorSidecar::aoProcessoFinalizado(int exitCode, QProcess::ExitStatus exitStatus) {
    Q_UNUSED(exitCode);
    if (resultadoJaEmitido_) {
        // Timeout já matou o processo e emitiu; este finished() é o eco do kill().
        resetarEstado();
        return;
    }
    timerGuarda_->stop();

    const QByteArray stdoutBytes = processo_ ? processo_->readAllStandardOutput() : QByteArray();

    // Processo terminou por sinal (crash real) OU terminou sem NENHUM JSON no
    // stdout (ex.: exit code != 0 antes de escrever qualquer coisa) -> Crash.
    // parsearSaidaSidecar não distingue "stdout vazio" de "JSON malformado"
    // (ambos viram SaidaInvalida) mas aqui a causa é o PROCESSO, não o payload.
    if (exitStatus == QProcess::CrashExit || stdoutBytes.trimmed().isEmpty()) {
        finalizarComErro(ErroSidecar::Crash);
        return;
    }

    if (modoAtual_ == ModoOperacao::Enroll) {
        const auto perfil = parsearSaidaEnroll(stdoutBytes);
        if (perfil.has_value()) {
            resultadoJaEmitido_ = true;
            emit perfilVozExtraido(*perfil);
            resetarEstado();
        } else {
            finalizarComErro(perfil.error());
        }
        return;
    }

    const auto resultado = parsearSaidaSidecar(stdoutBytes);
    if (resultado.has_value()) {
        resultadoJaEmitido_ = true;
        emit analiseConcluida(*resultado);
        resetarEstado();
    } else {
        finalizarComErro(resultado.error());
    }
}

void AnalisadorSidecar::aoTimeoutExpirado() {
    if (!processo_ || resultadoJaEmitido_)
        return;
    resultadoJaEmitido_ = true;
    emAnalise_ = false;
    processo_->kill();
    // Libera já (deleteLater, não destruição síncrona) em vez de esperar o
    // finished()/errorOccurred() do kill() chegar: fecha a janela em que uma
    // chamada a analisar() imediatamente após este sinal encontraria processo_
    // ainda "vivo" e o sobrescreveria em pleno desligamento. Os handlers em
    // aoProcessoFinalizado/aoErroProcesso continuam seguros — checam
    // resultadoJaEmitido_ e retornam cedo (processo_ já estará nullptr lá).
    processo_.release()->deleteLater();
    if (modoAtual_ == ModoOperacao::Enroll)
        emit perfilVozFalhou(ErroSidecar::Timeout);
    else
        emit analiseFalhou(ErroSidecar::Timeout);
}

void AnalisadorSidecar::finalizarComErro(ErroSidecar erro) {
    resultadoJaEmitido_ = true;
    if (modoAtual_ == ModoOperacao::Enroll)
        emit perfilVozFalhou(erro);
    else
        emit analiseFalhou(erro);
    resetarEstado();
}

void AnalisadorSidecar::resetarEstado() {
    emAnalise_ = false;
    timerGuarda_->stop();
    if (processo_)
        processo_.release()->deleteLater(); // nunca destruir sincronamente dentro
                                            // do próprio signal handler do QProcess
}
