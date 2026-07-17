#pragma once

#include "foundation/IAnalisadorPosSessao.hpp"
#include <QByteArray>
#include <QProcess>
#include <QStringList>
#include <memory>

class QTimer;

/**
 * @class AnalisadorSidecar
 * @brief Adapter: análise pós-sessão via subprocesso Python (whisperX+pyannote).
 *
 * Camada: Backend
 * Responsabilidade única: ciclo de vida do processo sidecar (start/stdin/stdout/
 * stderr/timeout) e tradução do resultado para o contrato tipado da porta
 * (IAnalisadorPosSessao). Depende de: IAnalisadorPosSessao (porta em Foundation).
 *
 * Transporte do contrato JSON v1 (sidecar/transcritor_sidecar/contrato.py):
 * params por STDIN (1 payload), resultado por STDOUT (1 payload, parseado via
 * parsearSaidaSidecar), progresso por linhas "PROGRESSO <fase> <pct>" em STDERR
 * — o RESTO do STDERR é DESCARTADO (pode carregar texto de paciente/traceback,
 * nunca vai para o Logger). 1 análise por vez (reentrada → qWarning + ignora).
 */
class AnalisadorSidecar : public IAnalisadorPosSessao {
    Q_OBJECT
public:
    explicit AnalisadorSidecar(QObject* parent = nullptr);
    ~AnalisadorSidecar() override;

    void analisar(const ParamsAnalise& params) override;
    void extrairPerfilVoz(const ParamsEnroll& params) override;
    [[nodiscard]] bool disponivel() const override;

    /// Override do timeout de guarda para teste (padrão MotorWhisper::
    /// configDecodificacao / GerenciadorEmbeddings::computarFbankParaTeste: getter/
    /// setter de diagnóstico documentado, não fura encapsulamento). Sem isso, o
    /// teste do fake `trava.sh` precisaria esperar o timeout dinâmico calculado a
    /// partir do WAV (ver calcularTimeoutMs). `ms <= 0` restaura o cálculo
    /// automático (dependente da duração do áudio, não mais um valor fixo).
    void setTimeoutParaTeste(int ms);

private:
    /// Qual dos dois modos do contrato está em curso — determina, nos pontos de
    /// finalização (aoProcessoFinalizado/aoTimeoutExpirado/finalizarComErro), qual
    /// parser aplicar ao stdout e qual par de sinais da porta emitir (analise* vs
    /// perfilVoz*). Só tem sentido enquanto emAnalise_==true.
    enum class ModoOperacao { Diarize, Enroll };

    void aoProcessoIniciado();
    void aoProcessoFinalizado(int exitCode, QProcess::ExitStatus exitStatus);
    void aoErroProcesso(QProcess::ProcessError erro);
    void aoStderrDisponivel();
    void aoTimeoutExpirado();

    /// Núcleo comum a analisar()/extrairPerfilVoz(): entra em estado "em análise",
    /// cria o QProcess, conecta os handlers (compartilhados — despacham por
    /// modoAtual_), escreve o JSON de params (via aoProcessoIniciado) e arma o
    /// timer de guarda. Pré-condição: `partes` já resolvido e não-vazio (o
    /// chamador decide o sinal de "ausente" específico do seu modo antes de
    /// chegar aqui). `wavPath` só é usado para o cálculo de timeout do modo
    /// Diarize (Enroll usa piso fixo — ver kTimeoutPisoMs no .cpp).
    void dispararProcesso(const QStringList& partes, const QByteArray& paramsJson,
                          const QString& wavPath, ModoOperacao modo);

    /// Resolve o comando configurado, já dividido em programa+args
    /// (QProcess::splitCommand): env TRANSCRITOR_SIDECAR_CMD (override de
    /// teste/dev) > QSettings SK::kSidecarComando > vazio (indisponível).
    /// Caminho canônico de produção (venv/binário empacotado) é deferido para a
    /// fase de empacotamento — fora do escopo W-M2.
    [[nodiscard]] QStringList comandoResolvido() const;

    /// Timeout de guarda EFETIVO para uma análise deste `wavPath` (ms): piso fixo de
    /// produção OU proporcional à duração estimada do áudio (o que for maior) — uma
    /// consulta de 45min não pode ser morta pelo piso pensado para áudios curtos.
    /// Duração estimada a partir do TAMANHO do arquivo (WAV PCM s16 mono 16kHz, sem
    /// decodificar) — ver estimarDuracaoAudioMs no .cpp. Ignorado quando
    /// setTimeoutParaTeste() forçou um valor fixo.
    [[nodiscard]] int calcularTimeoutMs(const QString& wavPath) const;

    /// Emite analiseFalhou(erro) ou perfilVozFalhou(erro) (conforme modoAtual_),
    /// marca o resultado como resolvido e libera o processo (via deleteLater —
    /// nunca destruir sincronamente dentro do próprio signal handler do QProcess,
    /// cf. aoProcessoFinalizado).
    void finalizarComErro(ErroSidecar erro);
    void resetarEstado();

    std::unique_ptr<QProcess> processo_;
    QByteArray paramsJsonPendente_;
    QByteArray stderrBuffer_; ///< linhas incompletas de stderr entre chamadas de aoStderrDisponivel
    QTimer* timerGuarda_ = nullptr;
    int timeoutMsForcadoTeste_ = 0; ///< 0 = sem override; usa calcularTimeoutMs() dinâmico
    ModoOperacao modoAtual_ = ModoOperacao::Diarize; ///< válido só enquanto emAnalise_==true
    bool emAnalise_ = false;
    bool resultadoJaEmitido_ = false; ///< guarda contra timeout+finished/errorOccurred duplicados
};
