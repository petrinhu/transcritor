// include/frontend/lista_falantes.hpp
#pragma once
#include <QListWidget>
#include <QColor>
#include <QBrush>
#include <QMap>

class QTimer;
class QContextMenuEvent;

/**
 * @class ListaFalantes
 * @brief Lista de falantes com falanteId (Qt::UserRole) separado do displayName.
 *
 * Camada: Frontend
 * Inline rename via double-click; emite falanteRenomeado(falanteId, novoNome).
 *
 * ID-30: ao atingir o teto de pacientes (LIMITE_PACIENTES, espelha
 * MotorDiarizacao::LIMITE_FALANTES) emite limiteFalantesAtingido() para a UI
 * exibir o aviso visual. O backend retorna "Desconhecido" quando estoura o teto
 * (ver motor_diarizacao.cpp) — isso também dispara o aviso aqui.
 * ID-67: setFalanteAtivo aplica um pulse (highlight de fundo por ~500ms).
 */
class ListaFalantes : public QListWidget {
    Q_OBJECT
public:
    /// Teto de pacientes simultâneos (espelha MotorDiarizacao::LIMITE_FALANTES).
    static constexpr int LIMITE_PACIENTES = 9;
    /// Duração do realce de pulse do falante ativo, em milissegundos (ID-67).
    static constexpr int PULSE_MS = 500;

    explicit ListaFalantes(QWidget* parent = nullptr);

    void   adicionarFalante(const QString& falanteId,
                            const QString& displayName,
                            const QColor&  cor);
    void   renomearFalante(const QString& falanteId, const QString& novoDisplayName);

    /// ID-293c: cria um falante manual (id sintético MANUAL_N) com cor da paleta.
    /// Emite falanteAdicionadoManual(id, displayName). Retorna o id gerado.
    QString adicionarFalanteManual(const QString& displayName);
    /// ID-293c: remove o item do falante e emite falanteRemovido(falanteId).
    void   removerFalante(const QString& falanteId);
    /// ID-293c: funde origem→destino. Remove o item origem da lista (reversível
    /// no nível da janela via redirect) e emite falantesFundidos(origem, destino).
    void   fundirFalantes(const QString& idOrigem, const QString& idDestino);

    void   setFalanteAtivo(const QString& falanteId);
    QColor corDoFalante(const QString& falanteId) const;
    /// Quantidade de slots de paciente ocupados (exclui o médico).
    [[nodiscard]] int  totalPacientes() const;
    /// True quando o teto de pacientes foi atingido (ID-30).
    [[nodiscard]] bool limiteAtingido() const;
    /// ID-293c: realce visual forte e não-bloqueante de aviso de teto (spec #5).
    void   aplicarRealceAvisoTeto();
    void   limpar();

signals:
    void falanteRenomeado(const QString& falanteId, const QString& novoNome);
    /// ID-30: emitido quando o teto de pacientes é atingido/estourado.
    void limiteFalantesAtingido(const QString& aviso);
    /// ID-293c: novo falante criado manualmente pelo médico.
    void falanteAdicionadoManual(const QString& falanteId, const QString& displayName);
    /// ID-293c: falante removido (descarte de ruído / gestão nominal).
    void falanteRemovido(const QString& falanteId);
    /// ID-293c: fusão origem→destino solicitada pelo médico.
    void falantesFundidos(const QString& idOrigem, const QString& idDestino);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onItemDoubleClicked(QListWidgetItem* item);
    void onItemChanged(QListWidgetItem* item);

private:
    void aplicarPulse(int row);

    QMap<QString, QColor> cores_;
    int                   contadorManual_ = 0;  // ID-293c: sequência de MANUAL_N
    QString               editOriginal_;
    bool                  editando_      = false;
    int                   pacientes_     = 0;
    bool                  avisoEmitido_  = false;
    int                   pulseRow_      = -1;
    QBrush                pulseFundoOrig_;
    QTimer*               pulseTimer_    = nullptr;
};
