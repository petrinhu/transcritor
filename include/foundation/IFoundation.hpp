#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>
#include <vector>

// Forward declares das portas de subsistema (sem arrastar headers pesados).
class IMotorDiarizacao;
class IAudioCaptura;
class IGerenciadorModelos;
class IProcessadorComandos; // ID-183: porta só-sinais (ADR-0001)

/**
 * @brief Porta de runtime da Foundation (ID-158).
 *
 * QObject abstrato porque o contrato inclui SINAIS de pipeline/sessão (Observer) —
 * ver ADR-0001. O concreto Foundation herda DESTA porta (Qt proíbe 2x QObject) e
 * exige o .cpp âncora (dtor out-of-line = key function) para vtable/moc linkarem.
 *
 * NÃO expõe wiring de composição (setEngineFactory/setRepositorioSegmentos/
 * setAliasCache) nem o construtor de teste DI: isso é responsabilidade do
 * composition root e vive só no concreto. `motor()` também fica fora — a UI não o
 * consome (ISP).
 */
class IFoundation : public QObject {
    Q_OBJECT
public:
    explicit IFoundation(QObject* parent = nullptr) : QObject(parent) {}
    ~IFoundation() override; // key function — definida em IFoundation.cpp

    // --- Controle de fluxo ---
    [[nodiscard]] virtual bool inicializar() = 0;
    [[nodiscard]] virtual bool iniciarSessao() = 0;
    virtual void pararSessao() = 0;
    [[nodiscard]] virtual bool estaAtiva() const = 0;

    // --- Sessão ---
    virtual void carregarSessao(int sessaoId) = 0;
    virtual void definirSessaoAtual(int sessaoId) = 0;

    // --- Telemetria ---
    [[nodiscard]] virtual QString infoHardware() const = 0;

    // --- Ajuste GPU pré-gravação (ID-306) ---
    // A UI (JanelaPrincipal) consulta estes dois valores ANTES de gravar e os passa
    // a MotorWhisper::avaliarModeloNaGpu (consulta pura, Backend) para decidir se
    // pergunta ao médico. Mantemos AjusteModelo FORA desta porta (não arrastar o
    // header de Backend para a Foundation): a porta entrega só os números crus.

    /// Tamanho (MB) do modelo STT atualmente selecionado (arquivo em disco se
    /// presente; senão estimativa do catálogo). 0 se indeterminável.
    [[nodiscard]] virtual int modeloSelecionadoMb() const = 0;
    /// VRAM TOTAL (MB) da GPU detectada — capacidade física da placa (ID-318). 0 se
    /// sem GPU. É contra ESTE valor que se decide "o modelo cabe na GPU?": o modelo
    /// carrega no boot e OCUPA a VRAM, logo a pergunta é se a PLACA comporta, não o
    /// que sobra depois de já tê-lo residente. Usar a livre aqui dupla-conta o modelo.
    [[nodiscard]] virtual int vramTotalMb() const = 0;
    /// VRAM LIVRE (MB) na GPU detectada AGORA. 0 se sem GPU. NÃO decide se o modelo
    /// cabe (ID-318) — serve só para o AVISO "outros apps consomem VRAM, feche-os"
    /// (cabe-no-total mas a livre está baixa). Reprovar o modelo pela livre é o bug
    /// de dupla-contagem que esta separação corrige.
    [[nodiscard]] virtual int vramDisponivelMb() const = 0;
    /// Força a próxima carga de modelo a usar CPU (UI "Usar na CPU", ID-306).
    /// Delega ao MotorWhisper::forcarCpu — só tem efeito antes de (re)carregar.
    virtual void forcarCpuNaProximaCarga(bool ativo) = 0;

    // --- Acessores de subsistema (ponteiros de interface, DIP) ---
    [[nodiscard]] virtual IMotorDiarizacao* diarizacao() const = 0;
    [[nodiscard]] virtual IAudioCaptura* capturador() const = 0;
    [[nodiscard]] virtual IGerenciadorModelos* gerenciadorModelos() const = 0;
    [[nodiscard]] virtual IProcessadorComandos* comandos() const = 0;

    // --- Gestão nominal de falantes em runtime (ID-293c) ---
    // A UI (ListaFalantes) consome estas operações pela porta. O concreto delega ao
    // motor de diarização pyannote (que mantém a lista de embeddings) via dynamic_cast
    // (guarda defensiva; ID-302 removeu o motor legado, então hoje sempre resolve). NÃO
    // entram em IMotorDiarizacao (porta plain ≤5 métodos): só o orquestrador pyannote
    // sustenta a invariante clínica e o multi-embedding.

    /// Funde o falante `origem` no `destino` (funde embeddings; origem não ressuscita).
    virtual void fundirFalantes(const QString& origem, const QString& destino) = 0;
    /// Remove o falante `id` da sessão (ex.: descarte de ruído; zera o template biométrico).
    virtual void removerFalante(const QString& id) = 0;

public slots:
    // DoctorLock → Foundation (connect com QOverload no concreto)
    virtual void registrarMedico(float threshold, const std::vector<float>& embedding) = 0;

signals:
    void novaTranscricao(const SegmentoTranscricao& segmento);

    /// ID-347: TEXTO PARCIAL AO VIVO (decode intermediário). Provisório — re-decode
    /// periódico do bufferAcumulado da frase EM CURSO (best-effort, reusa o recognizer),
    /// emitido enquanto o usuário ainda fala. SUBSTITUI o parcial anterior (a UI mantém só
    /// o último por frase). Quando a frase finaliza (fim-de-fala/teto/stop), o
    /// `novaTranscricao` (FINAL) chega e troca este parcial pelo texto definitivo. Emitido
    /// na thread do objeto (o worker QtConcurrent marshala via QueuedConnection). NÃO
    /// persiste no banco (só o final é gravado) e NÃO carrega falante (provisório).
    void transcricaoIntermediaria(const QString& textoParcial);

    void falanteAtivoAlterado(const QString& nome);
    void ajudaSolicitada();
    void sessaoCarregada(QVector<SegmentoTranscricao> segmentos, QMap<QString, QString> aliases);

    /// ID-293a→293c: o teto de falantes (ID-292) foi excedido. AVISO, não corte: o
    /// (teto+1)-ésimo falante já foi criado rastreável. (totalAtual, teto). Emitido na
    /// thread do objeto (o callback do motor marshala via QueuedConnection). A UI usa para
    /// um aviso visual forte não-bloqueante.
    void tetoFalantesExcedido(int totalAtual, int teto);

    /// W-M2: análise pós-sessão (sidecar whisperX+pyannote) falhou. `motivoCurto` é
    /// o NOME do enum ErroSidecar (ex.: "SemGpu"), NUNCA texto livre do processo —
    /// o stdout/stderr do sidecar carrega texto de paciente (PII).
    void analisePosSessaoFalhou(const QString& motivoCurto);
};
