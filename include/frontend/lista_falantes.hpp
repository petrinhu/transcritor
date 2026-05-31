// include/frontend/lista_falantes.hpp
#pragma once
#include <QListWidget>
#include <QColor>
#include <QBrush>
#include <QMap>

class QTimer;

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
    void   setFalanteAtivo(const QString& falanteId);
    QColor corDoFalante(const QString& falanteId) const;
    /// Quantidade de slots de paciente ocupados (exclui o médico).
    [[nodiscard]] int  totalPacientes() const;
    /// True quando o teto de pacientes foi atingido (ID-30).
    [[nodiscard]] bool limiteAtingido() const;
    void   limpar();

signals:
    void falanteRenomeado(const QString& falanteId, const QString& novoNome);
    /// ID-30: emitido quando o teto de pacientes é atingido/estourado.
    void limiteFalantesAtingido(const QString& aviso);

private slots:
    void onItemDoubleClicked(QListWidgetItem* item);
    void onItemChanged(QListWidgetItem* item);

private:
    void aplicarPulse(int row);

    QMap<QString, QColor> cores_;
    QString               editOriginal_;
    bool                  editando_      = false;
    int                   pacientes_     = 0;
    bool                  avisoEmitido_  = false;
    int                   pulseRow_      = -1;
    QBrush                pulseFundoOrig_;
    QTimer*               pulseTimer_    = nullptr;
};
